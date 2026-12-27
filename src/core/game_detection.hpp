#pragma once

#include <string_view>

namespace hw {

// Process names and paths come from Windows; window_title is a fallback when a protected game
// does not allow querying its executable. A game may be recognized while it is in windowed mode.
bool is_game(std::wstring_view executable_path, std::wstring_view executable_name,
             std::wstring_view window_title, bool registered_game, bool fills_monitor);

} // namespace hw
