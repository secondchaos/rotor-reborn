#pragma once
#include <memory>

#include "core/app.hpp"

namespace rcsc {

/// First screen after start-up: the "game data missing" help screen, a
/// directly requested level (--level) or the title screen.
std::unique_ptr<Screen> makeStartScreen(App& app);

} // namespace rcsc
