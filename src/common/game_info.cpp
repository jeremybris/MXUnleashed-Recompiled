#include "app/app.h"
#include "app/panel.h"

void MxPadInput(int port, input::Pad& pad);  // pad_input.cpp

extern bool g_skip_intros;                      // src/game/hooks.cpp

// src/game/recomp_menu.cpp
extern uint32_t g_widescreen;
extern uint32_t g_cheats;
bool MxWidescreen(bool output);
void MxAddPanelRows();

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"MX Unleashed",               // window and splash
    .short_title = L"MX Unleashed",       // message boxes
    .name = L"MXUnleashed",                      // window classes, crash dumps, handover event
    .log = "mxunleashed",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "MXUnleashed"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"skip_intros", &g_skip_intros, nullptr},  // game settings kept in the settings file
                {"widescreen", nullptr, &g_widescreen},
                {"cheats", nullptr, &g_cheats}},
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = MxAddPanelRows,                     // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = nullptr,                    // the game window is up
    .message = app::panel::Message,       // window messages first; true takes one
    .ui = app::panel::Draw,               // ImGui drawing each frame, the settings panel on F10
    .pad = MxPadInput,                    // keyboard as port 0, scripted pad (pad_input.cpp)
    .rumble = nullptr,                    // changes a rumble before it is set
    .widescreen = MxWidescreen,           // the shape the game draws, 4:3 or 16:9
};
