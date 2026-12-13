#include "core/Log.h"

#include <cstdarg>
#include <cstdio>

#include "core/Profile.h"

namespace skald {

namespace {
std::FILE* gLogFile = nullptr;

void vlog(const char* prefix, const char* fmt, va_list args) {
    prof::Scope profile(prof::LogWrite);
    va_list copy;
    va_copy(copy, args);
    std::fprintf(stderr, "%s", prefix);
    std::vfprintf(stderr, fmt, args);
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
    if (gLogFile) {
        std::fprintf(gLogFile, "%s", prefix);
        std::vfprintf(gLogFile, fmt, copy);
        std::fprintf(gLogFile, "\n");
        std::fflush(gLogFile);
    }
    va_end(copy);
}
}  // namespace

void setLogFile(const char* path) {
    if (gLogFile) std::fclose(gLogFile);
    gLogFile = path ? std::fopen(path, "w") : nullptr;
}

void logInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vlog("[skald] ", fmt, args);
    va_end(args);
}

void logError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vlog("[skald] ERROR: ", fmt, args);
    va_end(args);
}

}  // namespace skald
