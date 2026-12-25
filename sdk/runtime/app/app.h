#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "app/game_info.h"

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

// what draws the frame
enum class Renderer : uint32_t { D3D11, D3D12, Vulkan };
inline const char* RendererName(Renderer r) {
    if (r == Renderer::D3D11) return "Direct3D 11";
    return r == Renderer::Vulkan ? "Vulkan" : "Direct3D 12";
}
Renderer DefaultRenderer();  // Vulkan on Wine and Proton, Direct3D 12 where it runs, else Direct3D 11

struct Settings {
    std::string monitor;  // a Monitor::device, empty for the primary
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    uint32_t colour_blind = 0;       // 0 off, 1 protanopia, 2 deuteranopia, 3 tritanopia
    bool vsync = true;
    bool hdr_output = true;          // HDR10 on a display with Windows HDR on
    uint32_t hdr_paper_white = 0;    // nits of the frame's white before highlights, 0 Windows' SDR brightness
    uint32_t hdr_peak = 0;           // nits of the brightest highlights, 0 what the display reports
    uint32_t msaa = 0;               // samples a pixel, 0 off
    uint32_t aniso = 0;              // 0 off
    Renderer renderer = DefaultRenderer();  // one that fails to start, or loses the GPU, gives way to the others
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    bool async_shaders = true;         // draws wait for new shaders off the render thread, settings file only
    bool pause_on_focus_loss = true;   // the game and its sound stop while the window is in the background
    uint32_t audio_output = 0;         // audio::kOutputAuto, Stereo, Surround or Mono
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
};

// the HDR settings' ranges in nits
struct NitsRange {
    uint32_t lo, hi, inc;
};
inline constexpr NitsRange kPaperWhiteRange{80, 500, 10};
inline constexpr NitsRange kPeakRange{200, 4000, 50};

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void ApplyDisplay();  // any thread
void RefreshCursor();  // any thread: shows or hides the mouse cursor anew, without waiting for it to move
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
Mode CachedOutput();  // Output, cheap enough to ask every frame
struct Monitor {
    std::string device;  // \\.\DISPLAY1
    int number;          // Windows' own number for it
    Mode desktop;
    bool primary;
};
std::vector<Monitor> Monitors();               // the connected ones in number order, never empty
void* FindMonitor(const std::string& device);  // HMONITOR, the primary for empty or an unplugged one
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
// any thread: the shape the frame is shown at, GameInfo::frame_aspect, else the console's 16:9 or 4:3
float FrameAspect();

std::filesystem::path ExeDir();
// where the game writes: settings, saves (hdd), logs, crash dumps, textures. The folder RECOMPLAUNCHER_DATA names when a
// launcher set it, else beside the exe
std::filesystem::path DataDir();
// --game <path> or --game=<path>: the player's copy, a disc image or the folder with the xbe, in place of the assets
// folder; empty without it
std::filesystem::path GameArg();
// --prepare: builds the game code without a window, printing "progress <0-1> <text>" lines, and exits
bool PrepareMode();
void Say(const std::string& line);  // a line on standard output, UTF-8, for the launcher that started a --prepare run
std::string Utf8(const std::wstring& text);
void Tell(const wchar_t* text);  // an error the player must see, in a box
bool Ask(const wchar_t* text);   // a warning the player answers Yes or No to; No is the default
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
// --prepare: the same build without a window; the exit code, 0 when the code is built or already was
int PrepareGameCodeOnly(const GameFiles& game);
#ifndef _WIN32
// Linux: the window is SDL's, which the Vulkan renderer reaches through these
std::vector<const char*> VulkanInstanceExtensions();
bool CreateVulkanSurface(void* instance, void* surface_out);  // VkInstance, VkSurfaceKHR*
Mode WindowPixels();  // the window's drawable size, 0 x 0 while minimized
void UiNewFrame();    // ImGui's platform frame
std::vector<std::string> Arguments();  // the command line after the program
std::string ExeStem();                 // the executable's file name
std::vector<Mode> DisplayModes(const std::string& device);  // a Monitor's, smallest first
bool InBackground();   // the window lost the keyboard focus or is minimized
bool KeyHeld(int vk);  // any thread: a key by its Windows code, none while the window has no focus
#endif
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND; SDL_Window* on Linux
void Quit();     // any thread: closes the game window, which ends the game
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// sleeps out the rest of the frame for the fps cap
// local change (MX Unleashed port): blanks, the vertical blanks at 60 Hz the title asks each swap to last; two or more
// hold whatever the cap is
void Pace(uint32_t blanks = 1);
void WaitForFocus();  // the title's thread, before a present: pause_on_focus_loss

}  // namespace app
