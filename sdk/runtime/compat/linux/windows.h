#pragma once
// Linux: the Windows types the shared renderer code names, from the adapter header DXC ships for Linux
#include <dxc/WinAdapter.h>

#include <cstdint>
#include <cstdlib>
#include <cwchar>

#ifndef MAX_PATH
#define MAX_PATH 4096
#endif
using HWND = void*;
using HMONITOR = void*;
using UINT64 = uint64_t;
using INT = int;
using FLOAT = float;
struct tagRECT {
    LONG left, top, right, bottom;
};
using RECT = tagRECT;

#include <strings.h>
#include <time.h>

#include <cstdio>
#include <string>

// the messages and keys a GameInfo::message is given (app/linux.cpp makes them from SDL's)
enum : uint32_t { WM_KEYDOWN = 0x100, WM_KEYUP = 0x101, WM_SYSKEYDOWN = 0x104, WM_SYSKEYUP = 0x105 };
enum { VK_ESCAPE = 0x1B, VK_F3 = 0x72, VK_F4 = 0x73, VK_F10 = 0x79 };

inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
inline uint64_t GetTickCount64() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint64_t(t.tv_sec) * 1000 + uint64_t(t.tv_nsec) / 1000000;
}
// a file by its path, the mode in wide characters as Windows' has it
inline FILE* _wfopen(const char* path, const wchar_t* mode) {
    std::string narrow;
    for (; *mode; mode++) narrow += char(*mode);
    return std::fopen(path, narrow.c_str());
}
