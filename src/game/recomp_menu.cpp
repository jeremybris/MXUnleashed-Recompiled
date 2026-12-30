// The port's settings in the game's own Options menu: a "Recomp" page beside Game Settings.
//
// The Options menu is a row of eleven pages, moved through with the triggers. The game skips the seventh, a screen
// adjustment page it does not use. That slot is taken out and Game Settings put in the row twice: the first time it is
// itself, the second time its five rows show the settings of the F10 panel (app::panel::SettingsRows), scrolling
// through them. The text on the page comes from the game's string table, whose entries are pointed at buffers here.
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#define NOMINMAX
#include <windows.h>

#include "app/app.h"
#include "app/panel.h"
#include "core/log.h"
#include "xdk/hle.h"

using namespace kernel;

uint32_t g_widescreen = 0;  // widescreen in the settings file: 0 follows the output, 1 on, 2 off
uint32_t g_cheats = 0;      // cheats in the settings file: one bit for each cheat that is on, see Cheat below
extern bool g_skip_intros;  // hooks.cpp
void MxApplyCheats();       // below

// Widescreen

namespace {

constexpr uint32_t kVideoMode = 0x30562C;  // 2 is 720x480 for a 4:3 TV, 3 the same for a 16:9 one
constexpr uint32_t kAspect = 0x305630;     // 2 for 4:3, 3 for 16:9
constexpr uint32_t kNormal = 2, kWide = 3;

std::atomic<int> g_drawn{-1};  // what the game draws for: 0 4:3, 1 16:9, -1 before it has set its video mode
std::atomic<bool> g_output_wide{true};

bool WantWide(bool output) { return g_widescreen ? g_widescreen == 1 : output; }

}  // namespace

// GameInfo::widescreen, any thread. The frame is shown in the shape the game draws, which follows the setting a poll
// of the pad later
bool MxWidescreen(bool output) {
    g_output_wide = output;
    int drawn = g_drawn;
    return drawn < 0 ? WantWide(output) : drawn == 1;
}

// The game's thread, each frame. Both modes have the same frame buffer, and the game asks for the shape as it draws
void MxApplyWidescreen() {
    int drawn = g_drawn;
    if (drawn < 0) return;
    app::Widescreen();  // the output may have changed shape
    bool want = WantWide(g_output_wide);
    if (want == (drawn == 1)) return;
    W32(kVideoMode, want ? kWide : kNormal);
    W32(kAspect, want ? kWide : kNormal);
    g_drawn = want ? 1 : 0;
}

X86_EXTERN_FUNC(__imp__sub_0017B960);

// (video settings): sets the video mode
X86_FUNC(sub_0017B960) {
    uint32_t settings = R32(ctx.esp + 4);
    // 640x480 for a 4:3 TV: the 720 wide mode in its place, so that it can change to 16:9 later
    if (R32(settings) == 1) W32(settings, kNormal);
    __imp__sub_0017B960(ctx, base);
    uint32_t mode = R32(kVideoMode);
    LOGI("video mode %u, aspect %u", mode, R32(kAspect));
    if (mode == kNormal || mode == kWide) g_drawn = mode == kWide ? 1 : 0;
}

// The F10 panel's rows, which the page shows too

static void DrawWidescreen() {
    static const char* const kNames[] = {"AUTOMATIC", "ON", "OFF"};
    if (int step = app::panel::OptionRow("WIDESCREEN", kNames[std::min(g_widescreen, 2u)])) {
        g_widescreen = uint32_t(app::panel::Wrap(int(std::min(g_widescreen, 2u)), step, 3));
        app::Save();
    }
}

static void DrawSkipIntros() {
    if (app::panel::OptionRow("SKIP INTROS", g_skip_intros ? "ON" : "OFF")) {
        g_skip_intros = !g_skip_intros;
        app::Save();
    }
}

void MxAddPanelRows() {
    app::panel::AddRows({"RESOLUTION", DrawWidescreen, [] { g_widescreen = 0; }});
    app::panel::AddRows({"PAUSE ON FOCUS LOSS", DrawSkipIntros, [] { g_skip_intros = true; }});
}

// The page

namespace {

// Screens and their elements
constexpr uint32_t kSlots = 11;
constexpr uint32_t kNavPages = 0xBC, kNavDots = 0xE8, kNavDotsLit = 0x120, kNavIndex = 0x11C, kNavStep = 0x14C;
constexpr uint32_t kNavBusy = 0x150;  // a page change is running
constexpr uint32_t kRecompSlot = 1, kUnusedSlot = 6;
constexpr uint32_t kPageCaptions = 0xB8, kPageOptions = 0xBC, kPageShown = 0x0C, kPageChanged = 0x118;
constexpr uint32_t kPageHide = 0x54;  // virtual
constexpr uint32_t kListIndex = 0xA8;
// element virtuals
constexpr uint32_t kGetPos = 0x20, kSetPos = 0x24, kEnable = 0x48, kShow = 0x4C, kActive = 0x58, kHighlight = 0x5C;
constexpr uint32_t kSelect = 0x84;  // lists

constexpr int kRows = 5;
// a row of Game Settings from the top, by its place in the lists: caption, value and the colon between them
struct RowParts {
    uint32_t parts[3];
    const char* caption;  // string table keys
    const char* value;
};
constexpr RowParts kParts[kRows] = {
    {{0xC8, 0xDC, 0xF0}, "STR_SPLIT_SCREEN", "STR_DYN_SPLIT_SCREEN"},
    {{0xCC, 0xE0, 0xF4}, "STR_ECOSYSTEM_COLLISION", "STR_DYN_ECOSYSTEM_COLLISION"},
    {{0xD0, 0xE4, 0xF8}, "STR_MEASUREMENT_SYSTEM", "STR_DYN_MEASUREMENT_SYSTEM"},
    {{0xD4, 0xE8, 0xFC}, "STR_DISPLAY_MODE", "STR_DYN_DISPLAY_MODE"},  // the game keeps this one hidden
    {{0xD8, 0xEC, 0x100}, "STR_HAYBALE_REPLACEMENT", "STR_DYN_HAYBALE_REPLACEMENT"},
};
constexpr int kHiddenRow = 3, kLastRow = 4;

struct Item {
    const char* row;    // the F10 panel's label
    const char* title;  // on the page
};
// left out: the frame rate cap (the game runs at 30) and what is only for making texture packs
constexpr Item kItems[] = {
    {"RESOLUTION", "Resolution"},
    {"WIDESCREEN", "Widescreen"},
    {"DISPLAY MODE", "Display Mode"},
    {"RENDER RESOLUTION", "Render Resolution"},
    {"MSAA", "Antialiasing"},
    {"ANISOTROPIC FILTERING", "Anisotropic Filtering"},
    {"VERTICAL SYNC", "Vertical Sync"},
    {"HDR OUTPUT", "HDR Output"},
    {"PAPER WHITE", "Paper White"},
    {"PEAK BRIGHTNESS", "Peak Brightness"},
    {"COLOUR BLIND MODE", "Colour Blind Mode"},
    {"MONITOR", "Monitor"},
    {"RENDERER", "Renderer"},
    {"AUDIO MODE", "Audio Mode"},
    {"PAUSE ON FOCUS LOSS", "Pause In Background"},
    {"SKIP INTROS", "Skip Intros"},
};
constexpr int kItemCount = int(std::size(kItems));

// the game's front end thread only
uint32_t s_nav = 0;
uint32_t s_unused = 0;  // the screen adjustment page
bool s_recomp = false;  // the page shows the port's settings
int s_first = 0;        // the item in the top row

uint32_t Bits(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

const char* Text(uint32_t va) { return va ? reinterpret_cast<const char*>(HostPtr(va)) : ""; }

// a member function; CallGuest keeps the registers, but takes ecx as it is
uint32_t Call(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    uint32_t ecx = ctx.ecx;
    ctx.ecx = self;
    uint32_t result = CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return result;
}
uint32_t Virtual(X86Context& ctx, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args) {
    return Call(ctx, R32(R32(self) + slot), self, args);
}

// guest memory from the game's operator new, kept for good
uint32_t Allocate(X86Context& ctx, uint32_t size) { return CallGuest(ctx, 0x234BB2, {size}); }

// The string table

// A text on a page has buffers, for the text and for the letters' corners, that are made for the length of its string
// in the game's table, and the game copies into them without looking: 13 for Game Settings' captions, too few for
// these. They are made for at least kTextBytes (sub_00064680), and no text put on the page is longer
constexpr uint32_t kTextBytes = 41;
constexpr uint32_t kSmallest = 13;  // counters and the like, shorter still, are left as they are, see PortWrites

uint32_t Table(X86Context& ctx) { return Call(ctx, 0x1DFA30, R32(0x33D43C), {0x2CC604}); }

int FindString(uint32_t table, const char* key) {
    uint32_t hash = R32(table + 0x18), buckets = R32(hash), count = R32(hash + 4);
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t node = R32(buckets + i * 4); node; node = R32(node + 12))
            if (!_stricmp(Text(R32(node + 8)), key)) return int(R32(node));
    return -1;
}
uint32_t Entry(uint32_t table, int index) { return R32(table + 0x1C) + uint32_t(index) * 24; }

std::string GetString(X86Context& ctx, const char* key) {
    uint32_t table = Table(ctx);
    int index = table ? FindString(table, key) : -1;
    return index < 0 ? "" : Text(R32(Entry(table, index) + 4));
}

void SetString(X86Context& ctx, uint32_t table, int index, const std::string& text) {
    static uint32_t scratch = 0;
    if (!scratch) scratch = Allocate(ctx, kTextBytes);
    if (!scratch || index < 0) return;
    std::string cut = text.substr(0, kTextBytes - 1);
    std::memcpy(HostPtr(scratch), cut.c_str(), cut.size() + 1);
    Call(ctx, 0x6AE00, table, {uint32_t(index), scratch});  // copies it and marks the texts that show it
}

// a string of the page, in a buffer long enough for the port's texts. The table's own are parts of one block, which
// is freed as a whole
struct PageString {
    uint32_t buffer = 0;
    std::string original;
};
PageString s_captions[kRows], s_values[kRows];

void SetPageString(X86Context& ctx, uint32_t table, PageString& s, const char* key, const std::string* text) {
    int index = FindString(table, key);
    if (index < 0) return;
    uint32_t entry = Entry(table, index);
    if (!s.buffer) s.buffer = Allocate(ctx, kTextBytes);
    if (!s.buffer) return;
    if (R32(entry + 4) != s.buffer) {  // the first time, or the table was loaded again
        s.original = std::string(Text(R32(entry + 4))).substr(0, kTextBytes - 1);
        std::memcpy(HostPtr(s.buffer), s.original.c_str(), s.original.size() + 1);
        W32(entry + 4, s.buffer);
    }
    SetString(ctx, table, index, text ? *text : s.original);
}

// the names above the page: the one before it, its own and the one after it; null leaves one as it is
void SetTitles(X86Context& ctx, const std::string* before, const std::string* own, const std::string* after) {
    uint32_t table = Table(ctx);
    if (!table) return;
    if (before) SetString(ctx, table, FindString(table, "STR_DYN_OPTIONS_MENU_3"), *before);
    if (own) SetString(ctx, table, FindString(table, "STR_DYN_OPTIONS_MENU_1"), *own);
    if (after) SetString(ctx, table, FindString(table, "STR_DYN_OPTIONS_MENU_2"), *after);
}
const std::string kTitle = "Recomp";

// The panel's texts are capitals: "REFRESH RATE" to "Refresh Rate"
std::string Readable(const std::string& text) {
    if (text.rfind("DIRECTX", 0) == 0) return "DirectX" + text.substr(7);
    if (text == "HDR OFF") return "HDR Off";
    std::string out = text;
    bool start = true;
    for (char& c : out) {
        if (std::isalpha(uint8_t(c))) {
            if (!start) c = char(std::tolower(uint8_t(c)));
            start = false;
        } else {
            start = !std::isdigit(uint8_t(c));  // 2x, 1920x1080
            if (!start) continue;
        }
    }
    return out;
}

// a slider in the page's own letters
std::string Bar(float level) {
    constexpr int kLength = 13;
    int filled = int(level * float(kLength) + 0.5f);
    return std::string(size_t(filled), '|') + std::string(size_t(kLength - filled), '.') + " ";
}

void ShowItems(X86Context& ctx) {
    uint32_t table = Table(ctx);
    if (!table) return;
    std::vector<app::panel::MenuRow> rows = app::panel::SettingsRows();
    for (int i = 0; i < kRows; i++) {
        const Item& item = kItems[s_first + i];
        std::string title = item.title, value;
        for (const app::panel::MenuRow& r : rows)
            if (r.label == item.row) value = (r.level >= 0 ? Bar(r.level) : "") + Readable(r.value);
        SetPageString(ctx, table, s_captions[i], kParts[i].caption, &title);
        SetPageString(ctx, table, s_values[i], kParts[i].value, &value);
    }
}

void HideItems(X86Context& ctx) {
    uint32_t table = Table(ctx);
    if (!table) return;
    for (int i = 0; i < kRows; i++) {
        SetPageString(ctx, table, s_captions[i], kParts[i].caption, nullptr);
        SetPageString(ctx, table, s_values[i], kParts[i].value, nullptr);
    }
}

// whether a string of the table is one that the port puts its own texts in: the settings page's values are made for as
// little as "Off", and must hold a monitor's name
bool PortWrites(X86Context& ctx, int index) {
    uint32_t table = Table(ctx);
    if (!table) return false;
    for (const RowParts& row : kParts)
        if (index == FindString(table, row.caption) || index == FindString(table, row.value)) return true;
    for (const char* key : {"STR_DYN_OPTIONS_MENU_1", "STR_DYN_OPTIONS_MENU_2", "STR_DYN_OPTIONS_MENU_3",
                            "STR_DYN_CHEAT_CODE_01", "STR_DYN_CHEAT_CODE_02", "STR_DYN_CHEAT_CODE_03",
                            "STR_NAVIGATION_BUTTON2_TEXT"})
        if (index == FindString(table, key)) return true;
    return false;
}

// the hidden fourth row shown and the last moved below it, or back; the row the game may have greyed out ready again
void LayOut(X86Context& ctx, uint32_t page, bool recomp) {
    static uint32_t pos = 0;
    if (!pos) pos = Allocate(ctx, 8);
    if (!pos) return;
    for (int part = 0; part < 3; part++) {
        auto element = [&](int row) { return R32(page + kParts[row].parts[part]); };
        auto place = [&](int row) {
            Virtual(ctx, element(row), kGetPos, {pos, pos + 4});
            return GF(pos + 4);
        };
        float top = place(0), step = place(1) - top;
        auto move = [&](int row, int line) {
            place(row);
            Virtual(ctx, element(row), kSetPos, {R32(pos), Bits(top + step * float(line))});
        };
        move(kHiddenRow, 3);
        move(kLastRow, recomp ? 4 : 3);
        Virtual(ctx, element(kHiddenRow), kShow, {recomp});
        Virtual(ctx, element(kHiddenRow), kEnable, {recomp});
        Virtual(ctx, element(0), kEnable, {1});
        Virtual(ctx, element(0), kActive, {1});
    }
}

void Select(X86Context& ctx, uint32_t page, int row) {
    Virtual(ctx, R32(page + kPageCaptions), kSelect, {uint32_t(row)});
    Virtual(ctx, R32(page + kPageOptions), kSelect, {uint32_t(row)});
}

// the front end's sounds: 1 for a move, 2 for a change, 4 for back and defaults
void Sound(X86Context& ctx, uint32_t which) { Call(ctx, 0x129D00, R32(R32(0x3050B0) + 0x3E0), {which, 1, 0}); }

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00064680);
X86_EXTERN_FUNC(__imp__sub_0011C9E0);
X86_EXTERN_FUNC(__imp__sub_00117CE0);
X86_EXTERN_FUNC(__imp__sub_00124A70);
X86_EXTERN_FUNC(__imp__sub_00125050);
X86_EXTERN_FUNC(__imp__sub_00118950);
X86_EXTERN_FUNC(__imp__sub_00126F60);

// (string, look, characters, index buffer): makes a text's buffers. 1E9A5C is where the texts of the string table do,
// with their element in esi, which knows its string
X86_FUNC(sub_00064680) {
    constexpr uint32_t kElementString = 0x98;
    uint32_t characters = R32(ctx.esp + 12);
    if (R32(ctx.esp) == 0x1E9A5C && characters < kTextBytes &&
        (characters >= kSmallest || PortWrites(ctx, int(R32(ctx.esi + kElementString)))))
        W32(ctx.esp + 12, kTextBytes);
    __imp__sub_00064680(ctx, base);
}

static void RenameCheatCodes(X86Context& ctx);  // below

// Options opens
X86_FUNC(sub_0011C9E0) {
    RenameCheatCodes(ctx);
    uint32_t nav = ctx.ecx, pages = nav + kNavPages;
    s_nav = nav;
    if (R32(pages) != R32(pages + kRecompSlot * 4)) {
        s_unused = R32(pages + kUnusedSlot * 4);
        for (uint32_t i = kUnusedSlot; i > 0; i--) W32(pages + i * 4, R32(pages + (i - 1) * 4));
    }
    __imp__sub_0011C9E0(ctx, base);
    if (s_unused) Virtual(ctx, s_unused, kPageHide, {});  // the game hides every page in the row, this one no more
    // the dots under the title, which the game spaces out for ten
    constexpr float kLeft = 236.0f, kStep = 15.0f, kTop = 58.0f;
    for (uint32_t i = 0; i < kSlots; i++) {
        uint32_t x = Bits(kLeft + kStep * (float(i) - 0.5f)), y = Bits(kTop);
        for (uint32_t dot : {R32(nav + kNavDots + i * 4), R32(nav + kNavDotsLit + i * 4)}) {
            Virtual(ctx, dot, kSetPos, {x, y});
            if (i != kUnusedSlot) continue;
            Virtual(ctx, dot, kEnable, {1});
            Virtual(ctx, dot, kShow, {1});
        }
    }
}

// the triggers: the game steps by two over the page that was unused
X86_FUNC(sub_00117CE0) {
    uint32_t nav = ctx.ecx;
    __imp__sub_00117CE0(ctx, base);
    int32_t step = int32_t(R32(nav + kNavStep));
    if (step == 2 || step == -2) W32(nav + kNavStep, uint32_t(step / 2));
}

// Game Settings comes up
X86_FUNC(sub_00124A70) {
    uint32_t page = ctx.ecx;
    s_recomp = s_nav && R32(s_nav + kNavIndex) == kRecompSlot;
    LayOut(ctx, page, s_recomp);
    if (!s_recomp) {
        HideItems(ctx);
        __imp__sub_00124A70(ctx, base);
        SetTitles(ctx, nullptr, nullptr, &kTitle);
        return;
    }
    s_first = 0;
    Select(ctx, page, 0);
    // in 16:9 the game takes the first row, its split screen, out of the page
    uint32_t aspect = R32(kAspect);
    W32(kAspect, kNormal);
    __imp__sub_00124A70(ctx, base);
    W32(kAspect, aspect);
    ShowItems(ctx);
    std::string before = GetString(ctx, "STR_GAME_SETTINGS"), after = GetString(ctx, "STR_AUDIO_OPTIONS");
    SetTitles(ctx, &before, &kTitle, &after);
}

// the audio page, now after this one, comes up
X86_FUNC(sub_00125050) {
    __imp__sub_00125050(ctx, base);
    SetTitles(ctx, &kTitle, nullptr, nullptr);
}

// Game Settings goes away
X86_FUNC(sub_00118950) {
    if (s_recomp) {
        s_recomp = false;
        HideItems(ctx);
    }
    __imp__sub_00118950(ctx, base);
}

// (event): a button on Game Settings
X86_FUNC(sub_00126F60) {
    enum : uint32_t { kLeft = 0x32, kRight = 0x33, kUp = 0x34, kDown = 0x35, kAccept = 0x36, kDefault = 0x37 };
    uint32_t page = ctx.ecx, event = R32(R32(ctx.esp + 4) + 4);
    bool ready = R32(R32(page + kPageShown) + 0x68) && s_nav && !R32(s_nav + kNavBusy);
    if (!s_recomp || !ready) {
        __imp__sub_00126F60(ctx, base);
        return;
    }
    int row = int(R32(R32(page + kPageCaptions) + kListIndex));
    switch (event) {
        case kLeft:
        case kRight:
            if (row < 0 || row >= kRows) break;
            app::panel::StepSettingsRow(kItems[s_first + row].row, event == kRight ? 1 : -1);
            ShowItems(ctx);
            Sound(ctx, 2);
            break;
        case kDefault:
            app::panel::RestoreSettings();
            ShowItems(ctx);
            Sound(ctx, 4);
            break;
        case kAccept:  // every change is made at once
            break;
        case kUp:
        case kDown: {
            bool down = event == kDown;
            int last = kItemCount - kRows;
            if (row == (down ? kRows - 1 : 0)) {  // past the edge: scroll, or go round with the lists
                bool round = down ? s_first == last : s_first == 0;
                s_first = round ? (down ? 0 : last) : s_first + (down ? 1 : -1);
                ShowItems(ctx);
                if (!round) {
                    Sound(ctx, 1);
                    break;
                }
            }
            __imp__sub_00126F60(ctx, base);
            return;
        }
        default:
            __imp__sub_00126F60(ctx, base);
            return;
    }
    Return(ctx, 0, 1);
}
// Quit, under Training in the main menu. The game builds its screens from text files, what is on them (.lyr) and where
// (.lyt), so the entry is written into those, and it asks with the game's own yes and no window

namespace {

constexpr uint32_t kFiles = 0x315770, kReadBinary = 0x2C9610;
constexpr uint32_t kScreens = 0x33D448, kPopupName = 0x2D97A0;     // "MXFrontEndPopup"
constexpr uint32_t kWarning = 0x2D4DC0, kSureToQuit = 0x2D4D94;    // "Warning", "Are you sure you want to quit?"
constexpr uint32_t kPopupListeners = 0x264, kPopupAnswer = 0x24C;  // 1 yes, 0 no
constexpr uint32_t kListenerTable = 0x2D9AE8;                      // the profile page's, answers go to sub_00107D60
constexpr uint32_t kMenuList = 0xB8;
constexpr uint32_t kQuitIndex = 8;  // the game's own entries are 0 to 7

uint32_t s_listener = 0;
bool s_asking = false;  // the window is up

std::string ReadGameFile(X86Context& ctx, uint32_t name) {
    uint32_t files = R32(kFiles), file = Call(ctx, 0x4C670, files, {name, kReadBinary});
    if (file == 0xFFFFFFFF) return {};
    uint32_t size = Call(ctx, 0x49BF0, files, {file}), buffer = Allocate(ctx, size + 1);
    Call(ctx, 0x4CF90, files, {file, buffer, size, 1});
    Call(ctx, 0x4B290, files, {file});
    std::string text(Text(buffer), size);
    CallGuest(ctx, 0x234BAD, {buffer});
    return text;
}

// false when the file is not as expected, and the menu stays as it is
bool AddQuit(std::string& text, bool places) {
    if (places) {
        text +=
            "\r\n[Quit Game]\r\nType=UITextComponent\r\nHorizontal_Justification=Center\r\nX=185\r\nY=340\r\n";
        return true;
    }
    const std::string last = "Component=\"Training\"";
    size_t at = text.find(last);
    if (at == text.npos) return false;
    text.insert(at + last.size(), "\r\nComponent=\"Quit Game\"");
    text +=
        "\r\n[Quit Game]\r\nType=UIMultiStateTextComponent\r\nGameText=UI\r\nTextID=STR_QUIT\r\n"
        "Font=\"style:MenuItem Font\"\r\nSelectedFont=\"style:MenuItem Selected Font\"\r\n"
        "Color=\"style:MenuItem Color\"\r\nSelectedColor=\"style:MenuItem Selected Color\"\r\n"
        "UnselectableColor=\"style:Unselectable Color\"\r\n";
    return true;
}

void AskToQuit(X86Context& ctx) {
    uint32_t screens = R32(kScreens), index = Call(ctx, 0x1BC100, screens, {kPopupName, 1});
    uint32_t popup = R32(R32(R32(R32(screens + 0x28) + index * 12 + 4)) + 4);
    if (!s_listener) {
        s_listener = Allocate(ctx, 16);
        std::memset(HostPtr(s_listener), 0, 16);
        W32(s_listener, kListenerTable);
    }
    Call(ctx, 0x171ED0, popup + kPopupListeners, {s_listener});  // once only, however often it is asked
    s_asking = true;
    uint32_t pad = R32(R32(R32(0x3050B0) + 0x3E0) + 0xD8);  // the one that is asked
    Call(ctx, 0x108E80, popup, {1, kWarning, kSureToQuit, pad});
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00166390);
X86_EXTERN_FUNC(__imp__sub_000F2FC0);
X86_EXTERN_FUNC(__imp__sub_000F3400);
X86_EXTERN_FUNC(__imp__sub_00107D60);

// (name, how, file, text in memory with its size before it): reads a settings text
X86_FUNC(sub_00166390) {
    uint32_t name = R32(ctx.esp + 4), buffer = 0;
    const char* path = Text(name);
    bool places = !_stricmp(path, "UI\\mainmenu.lyt");
    if ((places || !_stricmp(path, "UI\\mainmenu.lyr")) && !R32(ctx.esp + 8) && R32(ctx.esp + 12) == 0xFFFFFFFF &&
        !R32(ctx.esp + 16)) {
        std::string text = ReadGameFile(ctx, name);
        if (!text.empty() && AddQuit(text, places)) {
            buffer = Allocate(ctx, uint32_t(text.size()) + 4);
            W32(buffer, uint32_t(text.size()));
            std::memcpy(HostPtr(buffer + 4), text.data(), text.size());
            W32(ctx.esp + 16, buffer);
        }
    }
    __imp__sub_00166390(ctx, base);
    if (buffer) CallGuest(ctx, 0x234BAD, {buffer});
}

// the main menu comes up
X86_FUNC(sub_000F3400) {
    s_asking = false;
    __imp__sub_000F3400(ctx, base);
}

// (event): a button on the main menu
X86_FUNC(sub_000F2FC0) {
    uint32_t page = ctx.ecx, event = R32(R32(ctx.esp + 4) + 4);
    if (s_asking) {
        Return(ctx, 0, 1);
        return;
    }
    __imp__sub_000F2FC0(ctx, base);
    constexpr uint32_t kAccept = 0x36;
    if (event == kAccept && R32(R32(page + kMenuList) + kListIndex) == kQuitIndex) AskToQuit(ctx);
}

// (event): a window was answered
X86_FUNC(sub_00107D60) {
    if (!s_listener || ctx.ecx != s_listener) {
        __imp__sub_00107D60(ctx, base);
        return;
    }
    if (s_asking && R32(R32(R32(ctx.esp + 4)) + kPopupAnswer))
        app::Quit();  // as the window's own close button
    s_asking = false;
    Return(ctx, 0, 1);
}

// Cheats: the Options menu's Cheat Codes page, with each cheat turned on and off in place of its code entered.
//
// The game has a flag for each of its ten cheats with every career, which its race menus read and its save leaves
// out. Its codes for tracks, classes and machines also mark them as earned in the career, and the one for everything
// marks every race as won, for good. Here the switches are kept in the settings file, for all careers, and a cheat
// only opens the locks while it is on: what the career has earned is left alone, and is what stays open when the
// cheat is turned off

namespace {

enum Cheat { kSupercross, kNationals, kFreestyle, kProPhysics, kExpertAI, kMachines, k50cc, k500cc, kEverything,
             kAIBowling, kCheats };

constexpr uint32_t kGame = 0x3050B0, kGameSettings = 0x3EC, kGameStore = 0x3F4, kGameCareer = 0x40C;
constexpr uint32_t kGameBowling = 0x5A4;
constexpr uint32_t kSettingsCheats = 0x0C, kFirstCheat = 0x58, kCareerSlot = 0xD0, kCareerEarned = 0xC8;

// the flags of the career in use, set as the switches are; 0 before the game has made them
uint32_t CheatFlags() {
    uint32_t game = R32(kGame);
    uint32_t settings = game ? R32(game + kGameSettings) : 0, career = game ? R32(game + kGameCareer) : 0;
    uint32_t cheats = settings ? R32(settings + kSettingsCheats) : 0;
    if (!cheats || !career) return 0;
    uint32_t flags = cheats + kFirstCheat + R32(career + kCareerSlot) * kCheats * 4;
    for (uint32_t c = 0; c < kCheats; c++) W32(flags + c * 4, g_cheats >> c & 1);
    return flags;
}
bool CheatOn(uint32_t flags, int cheat) { return R32(flags + uint32_t(cheat) * 4) != 0; }

// What can be earned or bought is in the store: ten categories of items, each with its own lock
constexpr uint32_t kStoreCount = 0x04, kStoreCategories = 0x08, kCategoryCount = 0x0C, kCategoryItems = 0x10;
constexpr uint32_t kItemTrack = 0x0C, kItemLocked = 0x18, kItemIndex = 0x1C, kItemCategory = 0x20;
constexpr uint32_t kTrackLocked = 0x0C;               // a track or class has a lock of its own, kept the same
constexpr uint32_t kEarned = 0x58, kEarnedRow = 50;  // in the career, by category and item

std::vector<uint32_t> s_opened;  // items that are open for a cheat alone
int s_closed = 0;                // held shut, see TrueLocks

int CheatFor(uint32_t category, uint32_t index) {
    switch (category) {
        case 0: return kMachines;
        case 1: return index ? k500cc : k50cc;
        case 2: return kSupercross;
        case 3: return kNationals;
        case 4: return kFreestyle;
        default: return kEverything;  // the activities of the freestyle tracks
    }
}

void SetLock(uint32_t item, uint32_t locked) {
    W32(item + kItemLocked, locked);
    if (uint32_t track = R32(item + kItemTrack)) W32(track + kTrackLocked, locked);
}

// closes what is open for a cheat that is off, or with all for any cheat
void CloseLocks(uint32_t flags, bool all) {
    uint32_t earned = R32(R32(R32(kGame) + kGameCareer) + kCareerEarned);
    size_t kept = 0;
    for (uint32_t item : s_opened) {
        uint32_t category = R32(item + kItemCategory), index = R32(item + kItemIndex);
        if (!all && CheatOn(flags, CheatFor(category, index)))
            s_opened[kept++] = item;
        else
            SetLock(item, !R32(earned + kEarned + (category * kEarnedRow + index) * 4));
    }
    s_opened.resize(kept);
}

void OpenLocks(uint32_t flags) {
    uint32_t store = R32(R32(kGame) + kGameStore);
    for (uint32_t c = 0; store && c < R32(store + kStoreCount); c++) {
        uint32_t category = R32(store + kStoreCategories + c * 4);
        for (uint32_t i = 0; i < R32(category + kCategoryCount); i++) {
            uint32_t item = R32(category + kCategoryItems + i * 4);
            if (!item || !R32(item + kItemLocked)) continue;
            if (!CheatOn(flags, CheatFor(R32(item + kItemCategory), R32(item + kItemIndex)))) continue;
            SetLock(item, 0);
            if (std::find(s_opened.begin(), s_opened.end(), item) == s_opened.end()) s_opened.push_back(item);
        }
    }
}

// The locks as the career has them, for the game's code that hands out what was earned: it passes over what is open
struct TrueLocks {
    TrueLocks() {
        uint32_t flags = CheatFlags();
        if (!s_closed++ && flags) CloseLocks(flags, true);
    }
    ~TrueLocks() {
        uint32_t flags = CheatFlags();
        if (!--s_closed && flags) OpenLocks(flags);
    }
};

void SetCheat(int cheat, bool on) {
    uint32_t bits = 1u << cheat;
    if (cheat == kEverything) bits |= bits - 1;  // and all the others that unlock something
    if (cheat < kEverything && !on) bits |= 1u << kEverything;
    g_cheats = on ? g_cheats | bits : g_cheats & ~bits;
    MxApplyCheats();
    app::Save();
}

// The page: three rows, each with a cheat's name and, where its code was, its state
constexpr uint32_t kCheatRow = 0xDC, kCheatIndex = 0xE0, kCheatCopies = 0xE4;  // selected; the page's own flags
constexpr int kCheatRows = 3;

void ShowCheats(X86Context& ctx, uint32_t page) {
    uint32_t table = Table(ctx), flags = CheatFlags();
    if (!table || !flags) return;
    int first = int(R32(page + kCheatIndex)) - int(R32(page + kCheatRow));
    for (int i = 0; i < kCheatRows; i++) {
        std::string key = "STR_DYN_CHEAT_CODE_0" + std::to_string(i + 1);
        SetString(ctx, table, FindString(table, key.c_str()), CheatOn(flags, first + i) ? "On" : "Off");
    }
    // the prompts: B Back is there, and A Toggle takes the place of X Enter
    constexpr uint32_t kPrompts = 2, kPlace = 1, kButtonA = 0, kEnterCheat = 0x2DBA2C, kAccept = 0x36;
    Call(ctx, 0xF2490, page, {kPrompts});
    Call(ctx, 0xF94B0, page, {kPlace, kButtonA, kEnterCheat, kAccept});
    SetString(ctx, table, FindString(table, "STR_NAVIGATION_BUTTON2_TEXT"), "Toggle");
}

// a string of the table that is only read, by one that is no longer
void Reword(uint32_t table, const char* key, const char* text) {
    int index = FindString(table, key);
    if (index < 0) return;
    char* old = reinterpret_cast<char*>(HostPtr(R32(Entry(table, index) + 4)));
    if (std::strlen(text) <= std::strlen(old)) std::strcpy(old, text);
}

}  // namespace

// the page's name, the line about it in the Options menu, and two of its cheats
static void RenameCheatCodes(X86Context& ctx) {
    uint32_t table = Table(ctx);
    if (!table) return;
    Reword(table, "STR_CHEAT_CODES", "Cheats");
    Reword(table, "STR_OPTIONS_CHEAT_CODES", "Cheats");
    Reword(table, "STR_OPTIONS_TICKERTEXT_CHEAT_CODES", "Need a little help?  Turn on cheats here");
    Reword(table, "STR_UNLOCK_CAREER_COMPLETION", "Unlock All Bonuses");  // careers are not completed by it
    Reword(table, "STR_UNLOCK_AI_BOWLING", "AI Bowling");
}

// The game's thread, each frame: a career that was loaded or started has its own cheats and locks
void MxApplyCheats() {
    uint32_t flags = CheatFlags();
    if (!flags || s_closed) return;
    CloseLocks(flags, false);
    OpenLocks(flags);
}

X86_EXTERN_FUNC(__imp__sub_001234D0);
X86_EXTERN_FUNC(__imp__sub_00123E80);
X86_EXTERN_FUNC(__imp__sub_0009E370);
X86_EXTERN_FUNC(__imp__sub_0013A0A0);

// its rows are filled in
X86_FUNC(sub_001234D0) {
    uint32_t page = ctx.ecx;
    if (uint32_t flags = CheatFlags())
        for (uint32_t c = 0; c < kCheats; c++) W32(page + kCheatCopies + c * 4, R32(flags + c * 4));
    __imp__sub_001234D0(ctx, base);
    ShowCheats(ctx, page);
}

// (event): a button on it
X86_FUNC(sub_00123E80) {
    enum : uint32_t { kLeft = 0x32, kRight = 0x33, kUp = 0x34, kDown = 0x35, kAccept = 0x36, kEnter = 0x37 };
    uint32_t page = ctx.ecx, event = R32(R32(ctx.esp + 4) + 4);
    if (event == kLeft || event == kRight || event == kAccept || event == kEnter) {
        uint32_t flags = CheatFlags();
        if (flags && R32(R32(page + kPageShown) + 0x68) && s_nav && !R32(s_nav + kNavBusy)) {
            int cheat = int(R32(page + kCheatIndex));
            if (cheat >= 0 && cheat < kCheats) {
                SetCheat(cheat, !CheatOn(flags, cheat));
                Call(ctx, 0x1234D0, page, {});
                Sound(ctx, 2);
            }
        }
        Return(ctx, 0, 1);
        return;
    }
    __imp__sub_00123E80(ctx, base);
    if (event == kUp || event == kDown) ShowCheats(ctx, page);  // the game has put its own prompt back
}

// (career's earned items): sets every lock, for a career that was chosen or started
X86_FUNC(sub_0009E370) {
    s_opened.clear();
    __imp__sub_0009E370(ctx, base);
    MxApplyCheats();
}

// a race's physics are made. The game takes A.I. Bowling from the first career, whichever is in use
X86_FUNC(sub_0013A0A0) {
    __imp__sub_0013A0A0(ctx, base);
    if (uint32_t flags = CheatFlags()) W32(R32(kGame) + kGameBowling, CheatOn(flags, kAIBowling));
}

// What hands out rewards: the screen after a career race, race leagues, machines, freestyle runs, hits and stunts,
// freestyle careers and the last national
#define MX_TRUE_LOCKS(name)              \
    X86_EXTERN_FUNC(__imp__##name);      \
    X86_FUNC(name) {                     \
        TrueLocks locks;                 \
        __imp__##name(ctx, base);        \
    }
MX_TRUE_LOCKS(sub_00106F90)
MX_TRUE_LOCKS(sub_000BF680)
MX_TRUE_LOCKS(sub_000BF840)
MX_TRUE_LOCKS(sub_000BF900)
MX_TRUE_LOCKS(sub_000BFA10)
MX_TRUE_LOCKS(sub_000BFB30)
MX_TRUE_LOCKS(sub_000BFF10)
MX_TRUE_LOCKS(sub_000C05B0)
#undef MX_TRUE_LOCKS
