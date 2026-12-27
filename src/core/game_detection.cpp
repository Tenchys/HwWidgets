#include "core/game_detection.hpp"

#include <algorithm>
#include <array>
#include <cwctype>
#include <string>

namespace hw {
namespace {

std::wstring normalized(std::wstring_view value) {
    std::wstring result(value);
    std::transform(result.begin(), result.end(), result.begin(), [](wchar_t ch) {
        return ch == L'/' ? L'\\' : static_cast<wchar_t>(towlower(ch));
    });
    return result;
}

std::wstring stem(std::wstring_view value) {
    auto result = normalized(value);
    const auto separator = result.find_last_of(L'\\');
    if (separator != std::wstring::npos) result.erase(0, separator + 1);
    if (result.ends_with(L".exe")) result.resize(result.size() - 4);
    return result;
}

} // namespace

bool is_game(std::wstring_view executable_path, std::wstring_view executable_name,
             std::wstring_view window_title, bool registered_game, bool fills_monitor) {
    const auto path = normalized(executable_path);
    const auto executable = stem(executable_name.empty() ? executable_path : executable_name);

    // Specifically exclude game launchers and renderer helpers, even when installed in a game library.
    constexpr std::array excluded = {
        L"chrome", L"msedge", L"firefox", L"opera", L"brave", L"vivaldi", L"discord", L"slack", L"teams", L"ms-teams",
        L"whatsapp", L"telegram", L"zoom", L"spotify", L"vlc", L"mpv", L"mpc-hc", L"mpc-hc64", L"mpc-be", L"mpc-be64",
        L"steam", L"steamwebhelper", L"gameoverlayui", L"gameoverlayui64", L"epicgameslauncher", L"epicwebhelper",
        L"battle.net", L"agent", L"riotclientservices", L"riotclientux", L"riotclientuxrender", L"riotclientcrashhandler",
        L"leagueclient", L"leagueclientux", L"leagueclientuxrender", L"galaxyclient", L"upc", L"ubisoftconnect", L"eadesktop",
        L"ealauncher", L"xboxpcapp", L"gamebar", L"explorer", L"dwm", L"hwwidgets", L"wallpaper32", L"wallpaper64", L"lively",
        L"obs32", L"obs64", L"rtss", L"msiafterburner", L"radeonsoftware", L"nvidia app", L"nvidia overlay",
        L"code", L"devenv", L"rider64", L"idea64", L"windowsterminal", L"blender", L"photoshop", L"resolve", L"unity", L"godot"
    };
    if (std::find(excluded.begin(), excluded.end(), executable) != excluded.end()) return false;
    if (path.find(L"\\windows\\system32\\") != std::wstring::npos || path.find(L"\\windows\\systemapps\\") != std::wstring::npos) return false;

    // Riot's match renderer is distinct from LeagueClient and its Chromium-based UI.
    if (executable == L"league of legends") return true;
    if (executable.empty() && normalized(window_title) == L"league of legends (tm) client") return true;
    if (registered_game && !path.empty()) return true;

    constexpr std::array libraries = {
        L"\\steamapps\\common\\", L"\\epic games\\", L"\\xboxgames\\", L"\\gog games\\", L"\\gog galaxy\\games\\",
        L"\\riot games\\", L"\\ubisoft game launcher\\games\\", L"\\ea games\\", L"\\origin games\\", L"\\rockstar games\\"
    };
    if (!path.empty() && std::any_of(libraries.begin(), libraries.end(), [&path](const wchar_t* library) { return path.find(library) != std::wstring::npos; })) return true;
    return fills_monitor && !executable.empty();
}

} // namespace hw
