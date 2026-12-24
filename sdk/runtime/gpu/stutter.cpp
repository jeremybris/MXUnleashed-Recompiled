// local change (MX Unleashed port): the stutter log. A frame that stays on screen much longer than the ones before it
// gets a line in the log: how long, and what took more time than usual meanwhile.
#include "gpu/stutter.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

#include "core/diag.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/backend_common.h"

namespace gpu {

namespace {

constexpr double kTimesUsual = 1.5;  // with vsync the first missed refresh is 2 times the usual at least
constexpr double kOverUsual = 6;     // milliseconds, for high frame rates
constexpr size_t kHistory = 60;      // frames the usual time is the median of
constexpr size_t kMinHistory = 30;
constexpr int kLinesInARow = 4;    // of slow frames; the rest of a slow stretch shares one line
constexpr int kMostLines = 2000;  // a run

enum Part { Shaders, Textures, ReadBack, Gpu, Display, Drawing, Game, Rest, kParts };
constexpr const char* kPartNames[kParts] = {
    "building shaders",         "loading textures", "reading a picture back from the graphics card",
    "the graphics card",        "the display",      "drawing",
    "waiting for the game",     "other work",
};

using Parts = std::array<double, kParts>;

// summed since the last frame shown; a frame held back for shaders adds to the next one
struct Totals {
    double compile = 0, texup = 0, sync = 0, wait = 0, swap = 0, draw = 0;
    uint64_t psos = 0, newtex = 0, texup_bytes = 0;
};

Totals Read(const Perf& p) {
    return {p.compile, p.texup, p.sync, p.wait, p.swap, p.draw + p.clear + p.copy, p.psos, p.newtex, p.texup_bytes};
}

void AddSince(Totals& sum, const Totals& now, const Totals& then) {
    sum.compile += now.compile - then.compile;
    sum.texup += now.texup - then.texup;
    sum.sync += now.sync - then.sync;
    sum.wait += now.wait - then.wait;
    sum.swap += now.swap - then.swap;
    sum.draw += now.draw - then.draw;
    sum.psos += now.psos - then.psos;
    sum.newtex += now.newtex - then.newtex;
    sum.texup_bytes += now.texup_bytes - then.texup_bytes;
}

// all but the last three: the render thread's, or whichever thread presents
Totals g_then, g_sum;
PerfClock::time_point g_shown, g_held_from;
int g_held = 0;
std::array<double, kHistory> g_history;
size_t g_frames = 0;
Parts g_usual{};
int g_in_a_row = 0;
double g_row_rest = 0;
int g_lines = 0;
std::atomic<uint32_t> g_count{0};
std::atomic<double> g_worst{0}, g_played{0};  // milliseconds

double Median() {
    std::array<double, kHistory> h = g_history;
    auto end = h.begin() + ptrdiff_t(std::min(g_frames, kHistory));
    auto mid = h.begin() + (end - h.begin()) / 2;
    std::nth_element(h.begin(), mid, end);
    return *mid;
}

double TakeMs(std::atomic<uint64_t>& ns) { return double(ns.exchange(0)) / 1e6; }

void Report(double ms, double usual, const Parts& parts, double held_ms, double file_ms, double file_mb) {
    // frames held back did their usual work too
    auto over = [&](size_t i) { return parts[i] - g_usual[i] * (g_held + 1); };
    size_t lead = 0;
    for (size_t i = 1; i < kParts; i++)
        if (over(i) > over(lead)) lead = i;
    const char* why = kPartNames[lead];
    if (lead == Game && file_ms > over(Game) / 2) why = "reading the game's files";
    std::string more;
    char s[128];
    auto add = [&](const char* fmt, auto... v) {
        std::snprintf(s, sizeof(s), fmt, v...);
        more += s;
    };
    for (size_t i = 0; i < kParts; i++)
        if (parts[i] >= 1) add("%s%s %.1f", more.empty() ? "" : ", ", kPartNames[i], parts[i]);
    if (g_held) add("; %d frames held back %.1f ms for new shaders", g_held, held_ms);
    if (g_sum.psos) add("; %llu shader sets built", (unsigned long long)g_sum.psos);
    if (g_sum.newtex) add("; %llu new textures", (unsigned long long)g_sum.newtex);
    if (g_sum.texup_bytes >= 1 << 16) add("; %.1f MB of textures loaded", double(g_sum.texup_bytes) / 1048576);
    if (file_mb >= 0.01) add("; %.2f MB of files read in %.1f ms", file_mb, file_ms);
    LOGR("stutter: %.1f ms, usually %.1f, mostly %s | ms: %s", ms, usual, why, more.c_str());
}

}  // namespace

void PerfWasReset() { g_then = {}; }

void NoteFrame(bool shown) {
    auto now = PerfClock::now();
    Totals t = Read(g_perf);
    AddSince(g_sum, t, g_then);
    g_then = t;
    if (!shown) {
        if (!g_held++) g_held_from = now;
        return;
    }
    double ms = std::chrono::duration<double, std::milli>(now - g_shown).count();
    double idle = TakeMs(g_perf_idle_ns), title_gpu = std::min(TakeMs(g_perf_title_gpu_ns), idle);
    double file_ms = TakeMs(diag::g_file_ns), file_mb = double(diag::g_file_bytes.exchange(0)) / 1048576;
    double held_ms = g_held ? std::chrono::duration<double, std::milli>(now - g_held_from).count() : 0;
    bool first = g_shown == PerfClock::time_point{};
    g_shown = now;
    // a pause is not the game's: the next frame starts afresh
    if (!diag::g_paused.exchange(false) && !first) {
        Parts p{};
        p[Shaders] = std::max(g_sum.compile, held_ms);
        p[Textures] = g_sum.texup;
        p[ReadBack] = g_sum.sync;
        p[Gpu] = g_sum.wait + title_gpu;
        p[Display] = g_sum.swap;
        p[Drawing] = std::max(0.0, g_sum.draw - g_sum.compile - g_sum.texup);
        p[Game] = idle - title_gpu;
        double known = g_sum.compile;  // what was held back is time the other parts are in as well
        for (size_t i = Textures; i < Rest; i++) known += p[i];
        p[Rest] = std::max(0.0, ms - known);

        double usual = g_frames >= kMinHistory ? Median() : 0;
        g_played.store(g_played.load() + ms);
        if (usual && ms > usual * kTimesUsual && ms > usual + kOverUsual) {
            g_count++;
            if (ms > g_worst) g_worst = ms;
            if (g_in_a_row++ < kLinesInARow) {
                if (g_lines++ < kMostLines) Report(ms, usual, p, held_ms, file_ms, file_mb);
            } else {
                g_row_rest += ms;
            }
        } else {
            if (g_in_a_row > kLinesInARow && g_lines++ < kMostLines)
                LOGR("stutter: %d more slow frames followed, %.0f ms", g_in_a_row - kLinesInARow, g_row_rest);
            g_in_a_row = 0;
            g_row_rest = 0;
            double k = g_frames ? 0.05 : 1;
            for (size_t i = 0; i < kParts; i++) g_usual[i] += (p[i] - g_usual[i]) * k;
        }
        g_history[g_frames++ % kHistory] = ms;
    }
    g_sum = {};
    g_held = 0;
}

void LogStutters() {
    if (g_played <= 0) return;
    LOGR("Stutters: %u in %.1f minutes, the longest %.1f ms", g_count.load(), g_played / 60000, g_worst.load());
}

}  // namespace gpu
