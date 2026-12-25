// Hooks for default.xbe. A strong definition replaces the recompiled function at that address; [[hook]] entries of
// config/game.toml call functions defined here from the middle of one.
#include <cstring>

#include "gpu/state.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"
#ifndef _WIN32
#include <windows.h>  // compat/linux: _stricmp
#endif

using namespace kernel;

// 0x17B960 copies the game's video settings into globals and works out its screen copies' sizes from them. On the
// console it draws at twice the width with multisampling. The renderer here has its own render scale and MSAA, and its
// frame buffers have the size asked for, so the game is given its own setting for no multisampling at full scale.
void MxNoSupersampling(X86Context& ctx, uint8_t* base) {
    constexpr uint32_t kMultisample = 0x305638;                           // D3DMULTISAMPLE_TYPE, also in ebx here
    constexpr uint32_t kBackBufferScaleX = 0x30563C, kBackBufferScaleY = 0x305640;
    constexpr uint32_t kNone = 0x11, kOne = 0x3F800000;
    ctx.ebx = kNone;
    W32(kMultisample, kNone);
    W32(kBackBufferScaleX, kOne);
    W32(kBackBufferScaleY, kOne);
}

// D3DDevice_GetVertexShaderConstant(register, data, count), which the runtime does not provide. The library's own reads
// the copy its setters keep; the runtime's setters keep theirs elsewhere, so the original returns zeros. The game reads
// its overall tint (c-63) and scales with this, and without it draws everything black.
X86_FUNC(sub_0024EF10) {
    (void)base;
    kernel::Args a{ctx};
    int32_t reg = int32_t(a[0]) + 96;
    uint32_t out = a[1], count = a[2];
    const auto& constants = d3d::State().vsc;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t from = uint32_t(reg) + i;
        if (from < constants.size()) std::memcpy(HostPtr(out + i * 16), constants[from].data(), 16);
    }
    kernel::Return(ctx, 0, 3);
}

// The startup movies. The front end's "CompanyVideo" screen plays THQ and Rainbow and its "IntroVideo" screen plays
// Intro, each through 0x101800, which starts the first movie of the screen's list with 0xF29C0. The screen's update
// goes to the next movie, or past the last one to the next screen, whenever none is playing. So to skip a screen its
// movie is not started and the list is put at its end. Only the first showing is skipped, a later one plays.
bool g_skip_intros = true;  // skip_intros in the settings file (game_info.cpp)

static bool s_hold_movie = false;  // the game's front end thread only

X86_EXTERN_FUNC(__imp__sub_00101800);
X86_EXTERN_FUNC(__imp__sub_000F29C0);

X86_FUNC(sub_00101800) {
    constexpr uint32_t kCount = 0xBC, kIndex = 0xC0;
    static bool shown[3] = {};  // by the length of the list: 1 is IntroVideo, 2 is CompanyVideo
    uint32_t screen = ctx.ecx, count = R32(screen + kCount);
    bool skip = g_skip_intros && (count == 1 || count == 2) && !shown[count];
    if (count == 1 || count == 2) shown[count] = true;
    s_hold_movie = skip;
    __imp__sub_00101800(ctx, base);
    s_hold_movie = false;
    if (skip) W32(screen + kIndex, count - 1);
}

X86_FUNC(sub_000F29C0) {
    if (s_hold_movie) {
        kernel::Return(ctx, 0, 10);
        return;
    }
    __imp__sub_000F29C0(ctx, base);
}

// The safety warning between those movies, a still picture shown for ten seconds: its time is set to none, so the
// screen's first update goes on to the next screen, and the picture is not drawn while it does.
static uint32_t s_skipped_screen = 0;

X86_EXTERN_FUNC(__imp__sub_001018F0);
X86_EXTERN_FUNC(__imp__sub_000F2C40);

X86_FUNC(sub_001018F0) {
    constexpr uint32_t kName = 0x04, kDuration = 0xC0;
    uint32_t screen = ctx.ecx;
    __imp__sub_001018F0(ctx, base);
    // the same class shows another picture under another name; the game compares names without case
    const char* name = reinterpret_cast<const char*>(HostPtr(R32(screen + kName)));
    bool skip = g_skip_intros && _stricmp(name, "SafetyScreen") == 0;
    if (skip) W32(screen + kDuration, 0);
    s_skipped_screen = skip ? screen : 0;
}

X86_FUNC(sub_000F2C40) {
    if (s_skipped_screen && ctx.ecx == s_skipped_screen) {
        kernel::Return(ctx, 0, 0);
        return;
    }
    __imp__sub_000F2C40(ctx, base);
}
