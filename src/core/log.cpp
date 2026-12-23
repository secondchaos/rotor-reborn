#include "core/log.hpp"

#include <cstdio>

namespace rcsc::log {
namespace {
Level gMinimum = Level::Info;
}

void setMinimumLevel(Level level) { gMinimum = level; }

void write(Level level, std::string_view message) {
    if (level < gMinimum) return;
    const char* prefix = "";
    switch (level) {
    case Level::Debug: prefix = "[debug] "; break;
    case Level::Info: prefix = ""; break;
    case Level::Warning: prefix = "[warning] "; break;
    case Level::Error: prefix = "[error] "; break;
    }
    std::fprintf(stderr, "%s%.*s\n", prefix, static_cast<int>(message.size()), message.data());
}

} // namespace rcsc::log
