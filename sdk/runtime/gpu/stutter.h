#pragma once

// local change (MX Unleashed port): the stutter log
namespace gpu {

// after each present, on the thread that made it; not shown: the frame was held back for shaders still being built
void NoteFrame(bool shown);
void PerfWasReset();  // g_perf starts from nothing again
void LogStutters();   // the run's count, at exit

}  // namespace gpu
