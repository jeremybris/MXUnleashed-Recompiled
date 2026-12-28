// The game in its folder, assets unless the config's [xbe] path names another: its files, or a disc image (.iso) with
// this executable's xbe on it. The xbe must be the one this executable was recompiled from; another release's would run
// its own data under this code.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <string_view>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/crypto.h"
#include "kernel/disc.h"

extern const char kImageSha1[];  // the xbe recompiled into this executable, written by CMake

namespace app {

namespace {

namespace fs = std::filesystem;

// the game folder beside the exe or in any folder above it (the build output)
fs::path FindAssets() {
    auto dir = ExeDir();
    std::error_code ec;
    for (int i = 0; i < 6; i++) {
        if (fs::is_directory(dir / IMAGE_ASSETS, ec)) return dir / IMAGE_ASSETS;
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}

// the xbe this executable was recompiled from, or another release of it with its own config
bool Runs(const std::string& sha) {
    if (sha == kImageSha1) return true;
    for (auto& [xbe, release] : kGame.releases)
        if (std::string_view(xbe) == IMAGE_XBE && sha == release) return true;
    return false;
}

// extract-xiso turns one jump of the XDK's disc check (7D, jge) into EB, jmp, in each xbe it writes to an image or a
// folder, unless told not to. The game is otherwise the same: with the jump put back the xbe is the one on the disc,
// which this port is built from. False when the xbe has no such jump.
bool UndoDiscPatch(std::vector<uint8_t>& xbe) {
    static constexpr uint8_t kJump[] = {0xE8, 0xCA, 0xFD, 0xFF, 0xFF, 0x85, 0xC0, 0xEB};
    bool found = false;
    for (auto at = xbe.begin();; at += std::size(kJump)) {
        at = std::search(at, xbe.end(), std::begin(kJump), std::end(kJump));
        if (at == xbe.end()) return found;
        at[std::size(kJump) - 1] = 0x7D;
        found = true;
    }
}

bool ReadHostFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

}  // namespace

std::string Sha1(const std::vector<uint8_t>& data) {
    alignas(8) uint8_t ctx[128];
    uint8_t digest[20];
    crypto::ShaInit(ctx);
    crypto::ShaUpdate(ctx, data.data(), data.size());
    crypto::ShaFinal(ctx, digest);
    std::string hex;
    for (uint8_t b : digest) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

bool FindGame(GameFiles& game) {
    // --game: that copy alone, a disc image or the folder with the xbe; else the assets folder
    fs::path assets = FindAssets(), given = GameArg();
    std::vector<fs::path> isos;
    std::error_code ec;
    if (!given.empty()) {
        bool folder = fs::is_directory(given, ec);
        assets = folder ? given : given.parent_path();
        if (!folder) isos.push_back(given);
    } else if (!assets.empty())
        for (auto& e : fs::directory_iterator(assets, ec)) {
            std::wstring ext = e.path().extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (ext == L".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
        }
    std::sort(isos.begin(), isos.end());

    // the first copy with this xbe wins, the extracted files before any image; another release is kept to offer
    GameFiles other;
    std::unique_ptr<kernel::Disc> other_disc;
    fs::path other_name;
    auto consider = [&](const fs::path& name, std::vector<uint8_t> xbe, std::unique_ptr<kernel::Disc> disc) {
        std::string sha = Sha1(xbe);
        bool match = Runs(sha), converted = false;
        if (!match)
            if (std::vector<uint8_t> built = xbe; UndoDiscPatch(built) && Runs(Sha1(built))) {
                xbe = std::move(built);
                match = converted = true;
            }
        LOGR("Game: %s in %s, sha1 %s%s", IMAGE_XBE, name.string().c_str(), sha.c_str(),
             converted ? ", patched by an image tool, used as on the disc" : match ? "" : ", another release");
        if (match) {
            game = {assets, std::move(xbe)};
            kernel::MountDisc(std::move(disc));
            return true;
        }
        if (other_name.empty()) {
            other = {assets, std::move(xbe)};
            other_disc = std::move(disc);
            other_name = name;
        }
        return false;
    };

    std::vector<uint8_t> xbe;
    if (!assets.empty() && (given.empty() || isos.empty()) && ReadHostFile(assets / IMAGE_XBE, xbe) &&
        consider(assets, std::move(xbe), nullptr))
        return true;
    for (const fs::path& iso : isos) {
        auto disc = std::make_unique<kernel::Disc>();
        std::string error;
        if (!disc->Open(iso, error)) {
            LOGR("Game: %s: %s", iso.string().c_str(), error.c_str());
            continue;
        }
        if (!disc->Load(IMAGE_XBE, xbe)) {
            LOGR("Game: %s has no %s", iso.string().c_str(), IMAGE_XBE);
            continue;
        }
        if (consider(iso, std::move(xbe), std::move(disc))) return true;
    }

    // the reason in the log too, which is all a player can send later
    if (other_name.empty()) {
        std::u8string place = (given.empty() ? assets : given).u8string();
        if (place.empty()) LOGR("Game: not started: there is no %s folder", IMAGE_ASSETS);
        else LOGR("Game: not started: no %s in %s", IMAGE_XBE, reinterpret_cast<const char*>(place.c_str()));
    }
    if (PrepareMode()) {  // nobody to ask: the launcher shows the reason beside the player's pick
        Say(other_name.empty() ? "wrong-input game That is not a copy of the game: it has no " IMAGE_XBE "."
                               : "wrong-input game That is a different release of the game than this port was made for.");
        if (!other_name.empty()) LOGR("Game: not started: another release");
        return false;
    }
    if (other_name.empty()) {
        std::wstring text = kGame.missing;
        if (!given.empty())
            text = given.wstring() + L" is not a copy of the game: it has no " + fs::path(IMAGE_XBE).wstring() + L".";
        Tell(text.c_str());
        return false;
    }
    std::wstring text = other_name.filename().wstring() +
                        L" is a different release of the game than this build was made from, and will most likely "
                        L"crash.\n\nStart it anyway?";
    if (!Ask(text.c_str())) {
        LOGR("Game: not started: another release");
        return false;
    }
    game = std::move(other);
    kernel::MountDisc(std::move(other_disc));
    return true;
}

}  // namespace app
