// A small log file next to the DLL, so a problem can be traced afterwards.
#pragma once

#include <windows.h>

#include <share.h>

#include <cstdarg>
#include <cstdio>
#include <string>

namespace logfile {

inline FILE* g_file = nullptr;
#ifdef BGCUI_SELF_TEST
inline int g_linesLeft = 200000;
#else
inline int g_linesLeft = 5000;
#endif

inline void open(const std::wstring& path) { g_file = _wfsopen(path.c_str(), L"w", _SH_DENYWR); }

inline void write(const char* format, ...) {
    if (!g_file || g_linesLeft-- <= 0) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_file, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    vfprintf(g_file, format, args);
    va_end(args);
    fputc('\n', g_file);
    fflush(g_file);
}

}  // namespace logfile
