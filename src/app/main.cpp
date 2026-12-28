#include "app/canvas.hpp"
#include "app/icons.hpp"
#include "core/monitor.hpp"
#include "core/file_log.hpp"

#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace hw::ui {
namespace {

constexpr UINT update_message = WM_APP + 1;
constexpr UINT tray_message = WM_APP + 2;
constexpr wchar_t class_name[] = L"HwWidgets.Cplus.Window";
constexpr wchar_t app_title[] = L"HwWidgets 1.0.0";
constexpr wchar_t demo_title[] = L"HwWidgets 1.0.0 · DEMO";

constexpr const wchar_t* window_title(bool demo) { return demo ? demo_title : app_title; }
constexpr float title_height = 46.0f;
constexpr float sidebar_width = 208.0f;
constexpr float secondary_page_offset = 56.0f;

enum class Page { summary, widgets, sensors, settings };
enum class Command : UINT { open = 101, toggle_widgets, compact, separate, lock, click_through, exit, install, reset, elevate, autostart };

struct Palette {
    D2D1_COLOR_F background, background_bottom, sidebar, sidebar_bottom, card, card_bottom, border, divider, text, muted, accent;
    bool dark = true;
};

bool system_dark() {
    DWORD light = 0;
    DWORD size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

Palette colors(const Settings& settings) {
    const bool dark = settings.theme == Theme::dark || (settings.theme == Theme::system && system_dark());
    const auto accent = D2D1::ColorF(static_cast<UINT32>(std::stoul(settings.accent.substr(1), nullptr, 16)));
    if (dark) return {D2D1::ColorF(0x151516), D2D1::ColorF(0x101112), D2D1::ColorF(0x19191A), D2D1::ColorF(0x131415),
        D2D1::ColorF(0x222223), D2D1::ColorF(0x191A1C), D2D1::ColorF(0x555557), D2D1::ColorF(0x333335),
        D2D1::ColorF(0xF4F4F5), D2D1::ColorF(0xA6A8AD), accent, true};
    return {D2D1::ColorF(0xF5F5F6), D2D1::ColorF(0xEDEEF0), D2D1::ColorF(0xE8E9EB), D2D1::ColorF(0xDFE0E2),
        D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0xF7F7F8), D2D1::ColorF(0xCACBCD), D2D1::ColorF(0xD4D5D7),
        D2D1::ColorF(0x222326), D2D1::ColorF(0x60646A), accent, false};
}

D2D1_COLOR_F shade(D2D1_COLOR_F color, float factor) { return D2D1::ColorF(color.r * factor, color.g * factor, color.b * factor, color.a); }

struct Hit {
    D2D1_RECT_F rect;
    std::function<void()> action;
};

class Application;

struct Surface {
    Application* owner;
    Canvas canvas;
    HWND window = nullptr;
    int metric = -2; // -2 is the management window, -1 is the compact widget.
    std::vector<Hit> hits;
    float hit_offset_y = 0;
    Surface(Application* app, ID2D1Factory* factory, IDWriteFactory* text, int kind)
        : owner(app), canvas(factory, text), metric(kind) {}
};

std::filesystem::path executable_path() {
    std::wstring value(32768, L'\0');
    const auto size = GetModuleFileNameW(nullptr, value.data(), static_cast<DWORD>(value.size()));
    value.resize(size);
    return value;
}

bool is_elevated() {
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    const bool result = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) && elevation.TokenIsElevated != 0;
    CloseHandle(token);
    return result;
}

std::wstring number(double value) {
    wchar_t text[32]{};
    swprintf_s(text, L"%.1f", value);
    return text;
}

bool startup_enabled() {
    DWORD type = 0;
    DWORD bytes = 0;
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"HwWidgets-Cplus", RRF_RT_REG_SZ, &type, nullptr, &bytes) == ERROR_SUCCESS;
}

bool set_startup(bool enabled) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return false;
    LSTATUS result = ERROR_SUCCESS;
    if (enabled) {
        const auto command = L"\"" + executable_path().wstring() + L"\" --autostart";
        result = RegSetValueExW(key, L"HwWidgets-Cplus", 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteValueW(key, L"HwWidgets-Cplus");
        if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

class Application {
public:
    Application(HINSTANCE instance, bool demo, bool smoke, bool autostart, int benchmark_seconds)
        : instance_(instance), demo_(demo), smoke_(smoke), autostart_(autostart), benchmark_seconds_(benchmark_seconds), settings_path_(settings_directory(demo) / L"settings.json"), settings_((smoke || benchmark_seconds) ? Settings{} : load_or_import_settings(settings_path_, demo)), log_(!demo && !smoke && !benchmark_seconds) {
        if (smoke_ || benchmark_seconds_) { settings_ = {}; settings_.first_run_complete = true; }
    }

    int run(int show) {
        if (!initialize_rendering()) return 1;
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = &window_proc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(101));
        wc.lpszClassName = class_name;
        if (!RegisterClassExW(&wc)) return 1;
        main_ = std::make_unique<Surface>(this, factory_.Get(), text_factory_.Get(), -2);
        const HWND window = CreateWindowExW(0, class_name, window_title(demo_), WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1150, GetDpiForSystem(), 96), MulDiv(760, GetDpiForSystem(), 96), nullptr, nullptr, instance_, main_.get());
        if (!window) return 1;
        log_.write(L"Inicio de HwWidgets C++.");
        apply_title_theme();
        add_tray();
        refresh_widgets();
        monitor_ = std::make_unique<Monitor>(demo_, settings_, [window] { PostMessageW(window, update_message, 0, 0); });
        ShowWindow(window, (autostart_ && tray_added_) || benchmark_seconds_ ? SW_HIDE : show);
        if (smoke_) SetTimer(window, 1, 2500, nullptr);
        if (benchmark_seconds_) SetTimer(window, 1, static_cast<UINT>(benchmark_seconds_ * 1000), nullptr);
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
        return static_cast<int>(message.wParam);
    }

    int render_preview(const std::filesystem::path& directory) {
        if (!initialize_rendering()) return 1;
        settings_ = Settings{};
        SensorReader reader(true);
        sample_ = reader.read();
        constexpr std::array<double, metric_count> values{12, 48, 32, 8, 46, 144};
        const auto now = std::chrono::steady_clock::now();
        for (std::size_t index = 0; index < metric_count; ++index) {
            sample_.readings[index] = measured(static_cast<Metric>(index), values[index], L"DEMO");
            for (int i = 0; i <= 120; ++i) {
                const double wave = std::sin(i * 0.27 + index * 0.8) * 1.4 + std::sin(i * 1.63 + index) * 0.9;
                history_[index].append({now - std::chrono::milliseconds((120 - i) * 500), std::max(0.0, values[index] + wave)});
            }
        }
        ComPtr<IWICImagingFactory> wic;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return 1;
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) return 1;
        if (!write_preview(wic.Get(), directory / L"gui-native-preview.png", -2, 1150, 760)) return 1;
        if (!write_preview(wic.Get(), directory / L"widget-native-preview.png", -1, 310, 440)) return 1;
        return 0;
    }

private:
    HINSTANCE instance_;
    bool demo_, smoke_, autostart_;
    int benchmark_seconds_;
    std::filesystem::path settings_path_;
    Settings settings_;
    FileLog log_;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> text_factory_;
    std::unique_ptr<Surface> main_;
    std::vector<std::unique_ptr<Surface>> widgets_;
    std::unique_ptr<Monitor> monitor_;
    Snapshot sample_;
    std::array<History, metric_count> history_;
    std::array<std::chrono::steady_clock::time_point, metric_count> last_time_{};
    std::array<Alert, metric_count> alerts_{};
    std::array<std::optional<Unavailable>, metric_count> last_reason_{};
    Page page_ = Page::summary;
    bool alerts_page_ = false;
    bool quitting_ = false;
    bool tray_added_ = false;
    UINT taskbar_created_ = RegisterWindowMessageW(L"TaskbarCreated");

    bool initialize_rendering() {
        return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) &&
            SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(text_factory_.GetAddressOf())));
    }

    bool write_preview(IWICImagingFactory* wic, const std::filesystem::path& destination, int metric, UINT width, UINT height) {
        ComPtr<IWICBitmap> bitmap;
        if (FAILED(wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
        Surface surface(this, factory_.Get(), text_factory_.Get(), metric);
        if (!surface.canvas.begin_bitmap(bitmap.Get())) return false;
        if (metric == -2) main_page(surface); else widget_page(surface);
        surface.canvas.end();
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(destination.c_str(), GENERIC_WRITE)) ||
            FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
            FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(width, height))) return false;
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        if (FAILED(frame->SetPixelFormat(&format)) || FAILED(frame->WriteSource(bitmap.Get(), nullptr)) || FAILED(frame->Commit())) return false;
        return SUCCEEDED(encoder->Commit());
    }

    void add_tray() {
        NOTIFYICONDATAW icon{sizeof(icon)};
        icon.hWnd = main_->window;
        icon.uID = 1;
        icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        icon.uCallbackMessage = tray_message;
        icon.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(101));
        wcscpy_s(icon.szTip, window_title(demo_));
        tray_added_ = Shell_NotifyIconW(NIM_ADD, &icon) != FALSE;
    }

    void apply_title_theme() {
        const BOOL dark = settings_.theme == Theme::dark || (settings_.theme == Theme::system && system_dark());
        DwmSetWindowAttribute(main_->window, 20, &dark, sizeof(dark));
        const DWORD corner = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(main_->window, 33, &corner, sizeof(corner));
        const COLORREF border = dark ? RGB(79, 79, 81) : RGB(200, 200, 202);
        DwmSetWindowAttribute(main_->window, 34, &border, sizeof(border));
    }

    void persist() { if (!smoke_ && !benchmark_seconds_) save_settings(settings_path_, settings_); }

    void change(bool rebuild = false) {
        settings_.normalize();
        persist();
        if (monitor_) monitor_->update(settings_);
        apply_title_theme();
        if (rebuild) refresh_widgets();
        else apply_widget_styles();
        invalidate();
    }

    void invalidate() {
        if (main_ && IsWindowVisible(main_->window)) InvalidateRect(main_->window, nullptr, FALSE);
        for (const auto& widget : widgets_) InvalidateRect(widget->window, nullptr, FALSE);
    }

    void on_reading() {
        if (!monitor_) return;
        sample_ = monitor_->snapshot();
        for (std::size_t index = 0; index < metric_count; ++index) {
            const auto& reading = sample_.readings[index];
            if (last_reason_[index] != reading.reason) {
                last_reason_[index] = reading.reason;
                log_.write(std::wstring(name(static_cast<Metric>(index))) + L": " + std::wstring(reason_text(reading.reason)) + L" [" + reading.source + L"]");
            }
            const auto time = index == static_cast<std::size_t>(Metric::fps) ? sample_.frame_time : sample_.time;
            if (time == last_time_[index]) continue;
            last_time_[index] = time;
            history_[index].append({time, reading.value});
            alerts_[index] = evaluate(reading.value, settings_.thresholds[index], alerts_[index]);
        }
        invalidate();
        if (!demo_ && !settings_.first_run_complete && !sample_.cpu_name.empty()) {
            settings_.first_run_complete = true;
            persist();
            if (sample_[Metric::cpu_temperature].reason == Unavailable::pawnio_missing && !settings_.pawnio_declined) offer_pawnio();
        }
    }

    void offer_pawnio() {
        if (demo_) return;
        const auto answer = MessageBoxW(main_->window,
            L"Para obtener la temperatura de CPU, HwWidgets puede necesitar el controlador PawnIO.\n\n¿Deseas descargarlo e instalarlo desde su distribución oficial?", L"HwWidgets · Sensores", MB_YESNO | MB_ICONQUESTION);
        if (answer != IDYES) { settings_.pawnio_declined = true; persist(); return; }
        const auto script = executable_path().parent_path() / L"install-pawnio.ps1";
        if (!std::filesystem::exists(script)) { MessageBoxW(main_->window, L"El script de instalación no se encuentra en la distribución.", L"HwWidgets", MB_OK); return; }
        const auto arguments = L"-NoProfile -ExecutionPolicy RemoteSigned -File \"" + script.wstring() + L"\" -Confirmed";
        const HINSTANCE result = ShellExecuteW(main_->window, L"open", L"powershell.exe", arguments.c_str(), nullptr, SW_HIDE);
        if (reinterpret_cast<INT_PTR>(result) <= 32) MessageBoxW(main_->window, L"No se pudo iniciar el instalador de PawnIO.", L"HwWidgets", MB_OK | MB_ICONERROR);
        else MessageBoxW(main_->window, L"Completa el aviso de administrador y pulsa Reiniciar sensores al finalizar la instalación.", L"HwWidgets", MB_OK);
    }

    void reset_sensors() { if (monitor_) monitor_->reset(); }

    void show_main() { ShowWindow(main_->window, SW_RESTORE); SetForegroundWindow(main_->window); }

    void command(Command action) {
        switch (action) {
        case Command::open: show_main(); break;
        case Command::toggle_widgets: settings_.widgets_visible = !settings_.widgets_visible; change(true); break;
        case Command::compact: settings_.mode = DisplayMode::compact; settings_.widgets_visible = true; change(true); break;
        case Command::separate: settings_.mode = DisplayMode::separate; settings_.widgets_visible = true; change(true); break;
        case Command::lock: settings_.locked = !settings_.locked; change(); break;
        case Command::click_through: settings_.click_through = !settings_.click_through; change(); break;
        case Command::exit: quit(); break;
        case Command::install: offer_pawnio(); break;
        case Command::reset: reset_sensors(); break;
        case Command::autostart:
            if (!demo_ && !benchmark_seconds_ && !set_startup(!startup_enabled())) MessageBoxW(main_->window, L"No se pudo cambiar el inicio automático.", L"HwWidgets", MB_OK | MB_ICONERROR);
            invalidate(); break;
        case Command::elevate: {
            if (demo_ || is_elevated()) break;
            const auto path = executable_path();
            persist();
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(main_->window, L"runas", path.c_str(), L"--replace", nullptr, SW_SHOWNORMAL)) > 32) quit();
            break;
        }
        }
    }

    void popup() {
        HMENU menu = CreatePopupMenu();
        const auto add = [menu](Command command, const wchar_t* label, UINT state = 0) { AppendMenuW(menu, MF_STRING | state, static_cast<UINT_PTR>(command), label); };
        add(Command::open, L"Abrir HwWidgets");
        add(Command::toggle_widgets, settings_.widgets_visible ? L"Ocultar widgets" : L"Mostrar widgets");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        add(Command::compact, L"Panel compacto", settings_.mode == DisplayMode::compact ? MF_CHECKED : 0);
        add(Command::separate, L"Widgets separados", settings_.mode == DisplayMode::separate ? MF_CHECKED : 0);
        add(Command::lock, L"Bloquear posición", settings_.locked ? MF_CHECKED : 0);
        add(Command::click_through, L"Dejar pasar clics", settings_.click_through ? MF_CHECKED : 0);
        if (!demo_) add(Command::autostart, L"Iniciar con Windows", startup_enabled() ? MF_CHECKED : 0);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (!is_elevated() && !demo_) add(Command::elevate, L"Reiniciar como administrador");
        add(Command::exit, L"Salir");
        POINT point{};
        GetCursorPos(&point);
        SetForegroundWindow(main_->window);
        const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y, 0, main_->window, nullptr);
        DestroyMenu(menu);
        PostMessageW(main_->window, WM_NULL, 0, 0);
        if (choice) command(static_cast<Command>(choice));
    }

    std::string widget_key(const Surface& surface) const {
        return surface.metric < 0 ? "Panel" : std::string(identifier(static_cast<Metric>(surface.metric)));
    }

    void keep_visible(HWND window, bool snap) {
        RECT rect{};
        GetWindowRect(window, &rect);
        MONITORINFO monitor{sizeof(monitor)};
        if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        const auto& area = monitor.rcWork;
        const LONG width = rect.right - rect.left;
        const LONG height = rect.bottom - rect.top;
        LONG x = std::clamp(rect.left, area.left, std::max(area.left, area.right - width));
        LONG y = std::clamp(rect.top, area.top, std::max(area.top, area.bottom - height));
        if (snap) {
            const int distance = MulDiv(12, GetDpiForWindow(window), 96);
            if (std::abs(x - area.left) < distance) x = area.left;
            else if (std::abs(x + width - area.right) < distance) x = area.right - width;
            if (std::abs(y - area.top) < distance) y = area.top;
            else if (std::abs(y + height - area.bottom) < distance) y = area.bottom - height;
        }
        SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void create_widget(int metric, int ordinal) {
        auto widget = std::make_unique<Surface>(this, factory_.Get(), text_factory_.Get(), metric);
        const int visible = static_cast<int>(std::count(settings_.visible.begin(), settings_.visible.end(), true));
        const float dpi = GetDpiForWindow(main_->window) / 96.0f;
        const int width = static_cast<int>((metric < 0 ? 310 : 220) * settings_.scale * dpi);
        const int height = static_cast<int>((metric < 0 ? 50 + visible * 65 : 146) * settings_.scale * dpi);
        const auto position = settings_.positions.find(widget_key(*widget));
        RECT area{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
        const int x = position == settings_.positions.end() ? area.right - width - 16 - (ordinal / 3) * (width + 10) : position->second.x;
        const int y = position == settings_.positions.end() ? area.top + 16 + (ordinal % 3) * (height + 8) : position->second.y;
        const auto window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, class_name, L"HwWidgets", WS_POPUP,
            x, y, width, height, nullptr, nullptr, instance_, widget.get());
        if (!window) return;
        round_widget(window);
        keep_visible(window, false);
        widgets_.push_back(std::move(widget));
    }

    void refresh_widgets() {
        for (auto& widget : widgets_) if (widget->window) DestroyWindow(widget->window);
        widgets_.clear();
        if (!settings_.widgets_visible) return;
        if (settings_.mode == DisplayMode::compact) create_widget(-1, 0);
        else {
            int ordinal = 0;
            for (std::size_t index = 0; index < metric_count; ++index) if (settings_.visible[index]) create_widget(static_cast<int>(index), ordinal++);
        }
        apply_widget_styles();
    }

    void apply_widget_styles() {
        for (const auto& widget : widgets_) {
            const HWND window = widget->window;
            auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
            if (settings_.click_through) style |= WS_EX_TRANSPARENT;
            else style &= ~WS_EX_TRANSPARENT;
            SetWindowLongPtrW(window, GWL_EXSTYLE, style);
            SetLayeredWindowAttributes(window, 0, static_cast<BYTE>(settings_.opacity * 255), LWA_ALPHA);
            SetWindowPos(window, settings_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }

    void round_widget(HWND window) {
        RECT rect{};
        if (!GetClientRect(window, &rect) || rect.right <= 0 || rect.bottom <= 0) return;
        const auto radius = std::max(2, MulDiv(static_cast<int>(18 * settings_.scale), GetDpiForWindow(window), 96));
        HRGN region = CreateRoundRectRgn(0, 0, rect.right + 1, rect.bottom + 1, radius, radius);
        if (region && !SetWindowRgn(window, region, TRUE)) DeleteObject(region);
    }

    void save_position(Surface& surface) {
        if (settings_.locked) return;
        keep_visible(surface.window, true);
        RECT rect{};
        GetWindowRect(surface.window, &rect);
        settings_.positions[widget_key(surface)] = {rect.left, rect.top};
        persist();
    }

    D2D1_COLOR_F metric_color(std::size_t index, const Palette& palette) const {
        if (alerts_[index] == Alert::critical) return D2D1::ColorF(0xFF5252);
        if (alerts_[index] == Alert::warning) return D2D1::ColorF(0xEFA945);
        return palette.text;
    }

    void chart(Canvas& canvas, std::size_t index, D2D1_RECT_F rect, const Palette& palette) {
        const auto& points = history_[index].points();
        if (points.size() < 2) return;
        const auto metric = static_cast<Metric>(index);
        // The chart represents trend, with a stable minimum scale and rounded bounds, so normal
        // thermal fluctuations and idle GPU activity remain legible even in the small widget.
        double minimum = 0, maximum = 0;
        bool has_value = false;
        for (const auto& point : points) {
            if (!point.value) continue;
            if (!has_value) { minimum = maximum = *point.value; has_value = true; }
            else { minimum = std::min(minimum, *point.value); maximum = std::max(maximum, *point.value); }
        }
        if (!has_value) return;
        const double minimum_span = metric == Metric::fps ? 60 : metric == Metric::memory ? 12 : 24;
        const double padding = std::max(3.0, (minimum_span - (maximum - minimum)) * 0.5);
        const double step = metric == Metric::fps ? 10 : 4;
        const double lower = std::max(0.0, std::floor((minimum - padding) / step) * step);
        const double upper = std::max(lower + minimum_span, std::ceil((maximum + padding) / step) * step);
        const auto latest = points.back().time;
        std::optional<D2D1_POINT_2F> previous;
        for (const auto& point : points) {
            if (!point.value) { previous.reset(); continue; }
            const auto seconds = std::chrono::duration<double>(latest - point.time).count();
            const float x = rect.right - static_cast<float>(std::clamp(seconds / 60.0, 0.0, 1.0)) * (rect.right - rect.left);
            const float y = rect.bottom - static_cast<float>(std::clamp((*point.value - lower) / (upper - lower), 0.0, 1.0)) * (rect.bottom - rect.top);
            const auto current = D2D1::Point2F(x, y);
            if (previous) canvas.line(*previous, current, palette.accent, 2.0f);
            previous = current;
        }
    }

    void add_hit(Surface& surface, D2D1_RECT_F rect, std::function<void()> action) {
        rect.top += surface.hit_offset_y;
        rect.bottom += surface.hit_offset_y;
        surface.hits.push_back({rect, std::move(action)});
    }

    void button(Surface& surface, D2D1_RECT_F rect, std::wstring_view label, std::function<void()> action, bool active = false) {
        const auto palette = colors(settings_);
        surface.canvas.gradient(rect, active ? shade(palette.accent, .82f) : palette.card, active ? shade(palette.accent, .67f) : palette.card_bottom, 6);
        if (!active) surface.canvas.stroke(rect, palette.border, 1, 5);
        surface.canvas.text(label, rect, 16, active ? D2D1::ColorF(0xFFFFFF) : palette.text, active, DWRITE_TEXT_ALIGNMENT_CENTER);
        add_hit(surface, rect, std::move(action));
    }

    void main_title(Surface& surface, const Palette& p, D2D1_SIZE_F size) {
        auto& canvas = surface.canvas;
        canvas.gradient(D2D1::RectF(0, 0, size.width, title_height), p.sidebar, p.card_bottom);
        canvas.fill(D2D1::RectF(0, 0, size.width, 2.5f), p.accent);
        canvas.line(D2D1::Point2F(0, title_height), D2D1::Point2F(size.width, title_height), p.divider);
        draw_mark(canvas, D2D1::RectF(24, 10, 50, 36), p.accent);
        canvas.text(L"HwWidgets", D2D1::RectF(65, 5, 235, title_height - 4), 22, p.text, true);
        const auto controls = [this, &surface, &canvas, &p, size](int position, Icon icon, std::function<void()> action) {
            const float right = size.width - position * 46.0f;
            draw_icon(canvas, icon, D2D1::RectF(right - 31, 13, right - 11, 33), p.text);
            add_hit(surface, D2D1::RectF(right - 46, 3, right, title_height), std::move(action));
        };
        controls(2, Icon::minimize, [this] { ShowWindow(main_->window, SW_MINIMIZE); });
        controls(1, surface.window && IsZoomed(surface.window) ? Icon::restore : Icon::maximize,
                 [this] { ShowWindow(main_->window, IsZoomed(main_->window) ? SW_RESTORE : SW_MAXIMIZE); });
        controls(0, Icon::close, [this] { SendMessageW(main_->window, WM_CLOSE, 0, 0); });
    }

    void hardware_identity(Canvas& canvas, D2D1_RECT_F rect, std::wstring model, bool cpu, const Palette& p) {
        if (model.empty()) model = cpu ? L"Detectando CPU…" : L"Detectando GPU…";
        const bool ryzen = cpu && model.find(L"Ryzen") != std::wstring::npos;
        const bool radeon = !cpu && model.find(L"Radeon") != std::wstring::npos;
        if (ryzen || radeon) {
            if (ryzen) {
                // The orange accent identifies the detected Ryzen family, with a compact typographic badge.
                const float cx = rect.left + 22, cy = (rect.top + rect.bottom) / 2;
                constexpr float pi = 3.14159265358979323846f;
                for (int step = 0; step < 25; ++step) {
                    const float a = (0.60f + 1.02f * step / 25) * pi;
                    const float b = (0.60f + 1.02f * (step + 1) / 25) * pi;
                    const float tone = static_cast<float>(step) / 24;
                    const auto orange = D2D1::ColorF(0.91f + 0.08f * tone, 0.22f + 0.42f * tone, 0.10f);
                    canvas.line(D2D1::Point2F(cx + std::cos(a) * 17, cy + std::sin(a) * 17),
                                D2D1::Point2F(cx + std::cos(b) * 17, cy + std::sin(b) * 17), orange, 4.0f);
                }
                canvas.text(L"AMD", D2D1::RectF(rect.left + 42, rect.top + 3, rect.left + 108, rect.top + 23), 13, p.text, true);
                canvas.text(L"RYZEN", D2D1::RectF(rect.left + 33, rect.top + 17, rect.left + 110, rect.bottom), 19, p.text, true);
                const auto suffix = model.find(L"-Core Processor");
                if (suffix != std::wstring::npos) {
                    const auto space = model.rfind(L' ', suffix);
                    if (space != std::wstring::npos) model.resize(space);
                }
            } else {
                canvas.text(L"AMD", D2D1::RectF(rect.left + 3, rect.top + 2, rect.left + 105, rect.top + 23), 16, p.text, true);
                canvas.text(L"RADEON", D2D1::RectF(rect.left + 3, rect.top + 17, rect.left + 105, rect.bottom), 19, p.text, true);
            }
            canvas.text(model, D2D1::RectF(rect.left + 120, rect.top, rect.right, rect.bottom), rect.right - rect.left < 365 ? 18.0f : 21.0f, p.text, true);
        } else {
            draw_icon(canvas, cpu ? Icon::cpu : Icon::graphics, D2D1::RectF(rect.left + 5, rect.top + 7, rect.left + 36, rect.top + 38), p.muted);
            canvas.text(model, D2D1::RectF(rect.left + 48, rect.top, rect.right, rect.bottom), 19, p.text, true);
        }
    }

    void main_page(Surface& surface) {
        auto& canvas = surface.canvas;
        const auto size = canvas.size();
        const auto p = colors(settings_);
        canvas.translate(0, 0);
        canvas.clear(p.background_bottom);
        canvas.gradient(D2D1::RectF(0, 0, size.width, size.height), p.background, p.background_bottom);
        surface.hits.clear();
        surface.hit_offset_y = 0;
        canvas.gradient(D2D1::RectF(0, title_height, sidebar_width, size.height), p.sidebar, p.sidebar_bottom);
        canvas.line(D2D1::Point2F(sidebar_width, title_height), D2D1::Point2F(sidebar_width, size.height), p.divider);
        main_title(surface, p, size);
        constexpr std::array<std::wstring_view, 4> titles = {L"Resumen", L"Widgets", L"Sensores", L"Ajustes"};
        constexpr std::array<Icon, 4> icons = {Icon::home, Icon::grid, Icon::pulse, Icon::settings};
        for (std::size_t index = 0; index < titles.size(); ++index) {
            const float y = 99 + 54 * static_cast<float>(index);
            const auto rect = D2D1::RectF(7, y, sidebar_width - 7, y + 46);
            const bool selected = static_cast<std::size_t>(page_) == index;
            if (selected) canvas.gradient(rect, shade(p.accent, 0.76f), shade(p.accent, 0.62f), 5);
            const auto color = selected ? D2D1::ColorF(0xFFFFFF) : p.text;
            draw_icon(canvas, icons[index], D2D1::RectF(27, y + 11, 52, y + 36), color);
            canvas.text(titles[index], D2D1::RectF(70, y + 1, rect.right - 8, y + 45), 19, color, selected);
            add_hit(surface, rect, [this, index] { page_ = static_cast<Page>(index); invalidate(); });
        }
        const float left = sidebar_width + 35;
        const float right = size.width - 24;
        canvas.text(titles[static_cast<std::size_t>(page_)], D2D1::RectF(left, 65, right, 132), 43, p.text, true);
        canvas.line(D2D1::Point2F(left, 145), D2D1::Point2F(right, 145), p.divider);

        if (page_ != Page::summary) {
            surface.hit_offset_y = secondary_page_offset;
            canvas.translate(0, secondary_page_offset);
        }

        if (page_ == Page::summary) {
            const auto mid = (left + right) / 2;
            hardware_identity(canvas, D2D1::RectF(left + 6, 163, mid - 12, 209), sample_.cpu_name, true, p);
            hardware_identity(canvas, D2D1::RectF(mid + 32, 163, right, 209), sample_.gpu_name, false, p);
            canvas.line(D2D1::Point2F(mid, 165), D2D1::Point2F(mid, 205), p.divider, 1.3f);
            const float gap = 16;
            const float width = (right - left - gap * 2) / 3;
            const float button_top = size.height - 80;
            const float top = 237;
            const float height = std::max(122.0f, (button_top - 27 - top - gap) / 2);
            for (std::size_t index = 0; index < metric_count; ++index) {
                const float x = left + static_cast<float>(index % 3) * (width + gap);
                const float y = top + static_cast<float>(index / 3) * (height + gap);
                const auto rect = D2D1::RectF(x, y, x + width, y + height);
                canvas.gradient(rect, p.card, p.card_bottom, 10);
                canvas.stroke(rect, p.border, 1.15f, 10);
                const auto metric = static_cast<Metric>(index);
                draw_icon(canvas, metric_icon(metric), D2D1::RectF(x + 22, y + 20, x + 54, y + 52), p.text);
                canvas.text(name(metric), D2D1::RectF(x + 74, y + 15, x + width - 12, y + 54), 22, p.text);
                const float chart_top = y + std::min(122.0f, height - 55.0f);
                canvas.text(format(metric, sample_.readings[index], settings_.fahrenheit), D2D1::RectF(x + 24, y + 54, x + width - 12, chart_top - 4), height < 180 ? 43.0f : 50.0f, metric_color(index, p), true);
                if (sample_.readings[index].value) {
                    chart(canvas, index, D2D1::RectF(x + 20, chart_top, x + width - 20, y + height - 33), p);
                    canvas.text(L"60 s", D2D1::RectF(x + 16, y + height - 32, x + width - 18, y + height - 7), 15, p.muted, false, DWRITE_TEXT_ALIGNMENT_TRAILING);
                } else {
                    canvas.text(reason_text(sample_.readings[index].reason), D2D1::RectF(x + 22, chart_top, x + width - 12, y + height - 9), 14, p.muted);
                }
            }
            const auto configure = D2D1::RectF(right - 250, button_top, right, button_top + 46);
            canvas.gradient(configure, p.card, p.card_bottom, 7);
            canvas.stroke(configure, p.border, 1, 7);
            draw_icon(canvas, Icon::grid, D2D1::RectF(configure.left + 23, button_top + 13, configure.left + 44, button_top + 34), p.text);
            canvas.text(L"Configurar widgets", D2D1::RectF(configure.left + 64, button_top, right - 13, button_top + 46), 19, p.text, true);
            add_hit(surface, configure, [this] { page_ = Page::widgets; invalidate(); });
            if (demo_) canvas.text(L"DEMO · datos simulados", D2D1::RectF(left, button_top, right - 265, button_top + 46), 14, p.muted);
        } else if (page_ == Page::widgets) {
            button(surface, D2D1::RectF(left, 100, left + 190, 143), L"Panel compacto", [this] { command(Command::compact); }, settings_.mode == DisplayMode::compact);
            button(surface, D2D1::RectF(left + 205, 100, left + 415, 143), L"Widgets separados", [this] { command(Command::separate); }, settings_.mode == DisplayMode::separate);
            const float width = (right - left - 12) / 2;
            for (std::size_t index = 0; index < metric_count; ++index) {
                const float x = left + static_cast<float>(index % 2) * (width + 12);
                const float y = 163 + static_cast<float>(index / 2) * 63;
                const auto label = std::wstring(name(static_cast<Metric>(index))) + (settings_.visible[index] ? L"  ·  Visible" : L"  ·  Oculto");
                button(surface, D2D1::RectF(x, y, x + width, y + 49), label, [this, index] { settings_.visible[index] = !settings_.visible[index]; change(true); }, settings_.visible[index]);
            }
            button(surface, D2D1::RectF(left, 365, left + 250, 408), settings_.widgets_visible ? L"Ocultar widgets" : L"Mostrar widgets", [this] { command(Command::toggle_widgets); });
            button(surface, D2D1::RectF(left + 264, 365, left + 480, 408), settings_.locked ? L"Posición bloqueada" : L"Posición libre", [this] { command(Command::lock); }, settings_.locked);
            button(surface, D2D1::RectF(left, 424, left + 250, 467), settings_.click_through ? L"Clics transparentes" : L"Clics interactivos", [this] { command(Command::click_through); }, settings_.click_through);
            button(surface, D2D1::RectF(left + 264, 424, left + 480, 467), settings_.always_on_top ? L"Siempre visible" : L"Orden normal", [this] { settings_.always_on_top = !settings_.always_on_top; change(); }, settings_.always_on_top);
        } else if (page_ == Page::sensors) {
            for (std::size_t index = 0; index < metric_count; ++index) {
                const float y = 102 + 44 * static_cast<float>(index);
                canvas.fill(D2D1::RectF(left, y, right, y + 38), p.card, 4);
                const auto& reading = sample_.readings[index];
                canvas.text(name(static_cast<Metric>(index)), D2D1::RectF(left + 10, y, left + 125, y + 38), 16, p.text, true);
                canvas.text(reading.source, D2D1::RectF(left + 135, y, left + 310, y + 38), 15, p.muted);
                canvas.text(reading.value ? format(static_cast<Metric>(index), reading, settings_.fahrenheit) : std::wstring(reason_text(reading.reason)), D2D1::RectF(left + 300, y, right - 12, y + 38), 15, p.text, false, DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            button(surface, D2D1::RectF(left, 384, left + 198, 426), L"Reiniciar sensores", [this] { reset_sensors(); });
            if (sample_[Metric::cpu_temperature].reason == Unavailable::pawnio_missing) button(surface, D2D1::RectF(left + 214, 384, left + 414, 426), L"Instalar PawnIO", [this] { offer_pawnio(); });
            if (!is_elevated() && !demo_) button(surface, D2D1::RectF(left, 440, left + 300, 482), L"Reiniciar como administrador", [this] { command(Command::elevate); });
            if (monitor_) {
                const auto devices = monitor_->gpus();
                float y = 495;
                for (const auto& device : devices) {
                    if (y + 34 + secondary_page_offset > size.height) break;
                    button(surface, D2D1::RectF(left, y, right, y + 34), device.name, [this, id = device.id] { settings_.gpu_id = id; change(); }, sample_.gpu_id == device.id);
                    y += 40;
                }
            }
        } else if (alerts_page_) {
            button(surface, D2D1::RectF(left, 96, left + 165, 136), L"← Ajustes", [this] { alerts_page_ = false; invalidate(); });
            canvas.text(L"Umbrales de aviso y crítico", D2D1::RectF(left + 180, 96, right, 136), 20, p.text, true);
            for (std::size_t index = 0; index < metric_count - 1; ++index) {
                const float y = 150 + static_cast<float>(index) * 69;
                const auto& threshold = settings_.thresholds[index];
                canvas.fill(D2D1::RectF(left, y, right, y + 58), p.card, 5);
                canvas.text(name(static_cast<Metric>(index)), D2D1::RectF(left + 10, y, left + 115, y + 58), 15, p.text, true);
                button(surface, D2D1::RectF(left + 120, y + 9, left + 208, y + 49), threshold && threshold->enabled ? L"Activado" : L"Desactivado", [this, index] {
                    auto& t = settings_.thresholds[index];
                    if (!t) t = Threshold{85, 95}; else t->enabled = !t->enabled;
                    change();
                }, threshold && threshold->enabled);
                if (threshold) {
                    const float x = left + 222;
                    button(surface, D2D1::RectF(x, y + 9, x + 32, y + 49), L"−", [this, index] { settings_.thresholds[index]->warning = std::max(1.0, settings_.thresholds[index]->warning - 1); change(); });
                    canvas.text(L"Aviso " + std::to_wstring(static_cast<int>(threshold->warning)), D2D1::RectF(x + 32, y, x + 112, y + 58), 14, p.text, false, DWRITE_TEXT_ALIGNMENT_CENTER);
                    button(surface, D2D1::RectF(x + 112, y + 9, x + 144, y + 49), L"+", [this, index] { settings_.thresholds[index]->warning = std::min(settings_.thresholds[index]->critical, settings_.thresholds[index]->warning + 1); change(); });
                    button(surface, D2D1::RectF(x + 158, y + 9, x + 190, y + 49), L"−", [this, index] { settings_.thresholds[index]->critical = std::max(settings_.thresholds[index]->warning, settings_.thresholds[index]->critical - 1); change(); });
                    canvas.text(L"Crítico " + std::to_wstring(static_cast<int>(threshold->critical)), D2D1::RectF(x + 190, y, x + 271, y + 58), 14, p.text, false, DWRITE_TEXT_ALIGNMENT_CENTER);
                    button(surface, D2D1::RectF(x + 271, y + 9, x + 303, y + 49), L"+", [this, index] { settings_.thresholds[index]->critical += 1; change(); });
                }
            }
        } else {
            float y = 104;
            const auto setting = [this, &surface, &canvas, &p, &y, left, right](std::wstring_view label, std::wstring_view value, std::function<void()> decrease, std::function<void()> increase) {
                canvas.fill(D2D1::RectF(left, y, right, y + 48), p.card, 5);
                canvas.text(label, D2D1::RectF(left + 15, y, right - 230, y + 48), 17, p.text);
                if (decrease) button(surface, D2D1::RectF(right - 224, y + 7, right - 184, y + 41), L"−", std::move(decrease));
                canvas.text(value, D2D1::RectF(right - 182, y, right - 52, y + 48), 16, p.text, true, DWRITE_TEXT_ALIGNMENT_CENTER);
                button(surface, D2D1::RectF(right - 50, y + 7, right - 10, y + 41), L"+", std::move(increase));
                y += 58;
            };
            setting(L"Intervalo de sensores", number(settings_.interval) + L" s", [this] { settings_.interval -= .5; change(); }, [this] { settings_.interval += .5; change(); });
            setting(L"Intervalo de FPS", number(settings_.fps_interval) + L" s", [this] { settings_.fps_interval -= .5; change(); }, [this] { settings_.fps_interval += .5; change(); });
            setting(L"Escala de widgets", number(settings_.scale) + L"×", [this] { settings_.scale -= .25; change(true); }, [this] { settings_.scale += .25; change(true); });
            setting(L"Opacidad", std::to_wstring(static_cast<int>(settings_.opacity * 100)) + L" %", [this] { settings_.opacity -= .1; change(); }, [this] { settings_.opacity += .1; change(); });
            setting(L"Unidad de temperatura", settings_.fahrenheit ? L"°F" : L"°C", {}, [this] { settings_.fahrenheit = !settings_.fahrenheit; change(); });
            const auto theme = settings_.theme == Theme::dark ? L"Oscuro" : settings_.theme == Theme::light ? L"Claro" : L"Sistema";
            setting(L"Tema", theme, {}, [this] { settings_.theme = settings_.theme == Theme::dark ? Theme::light : settings_.theme == Theme::light ? Theme::system : Theme::dark; change(); });
            setting(L"Color de acento", settings_.accent == "#E32636" ? L"Rojo AMD" : settings_.accent == "#3B9EFF" ? L"Azul" : L"Naranja", {}, [this] { settings_.accent = settings_.accent == "#E32636" ? "#3B9EFF" : settings_.accent == "#3B9EFF" ? "#E98125" : "#E32636"; change(); });
            button(surface, D2D1::RectF(left, y, left + 180, y + 40), L"Configurar alertas", [this] { alerts_page_ = true; invalidate(); });
            button(surface, D2D1::RectF(left + 190, y, left + 380, y + 40), L"Restaurar valores", [this] { const auto positions = settings_.positions; settings_ = Settings{}; settings_.positions = positions; change(true); });
            if (!demo_ && !benchmark_seconds_) button(surface, D2D1::RectF(left + 390, y, right, y + 40), L"Inicio automático", [this] { command(Command::autostart); }, startup_enabled());
        }
        canvas.translate(0, 0);
        surface.hit_offset_y = 0;
        canvas.stroke(D2D1::RectF(.5f, .5f, size.width - .5f, size.height - .5f), p.border, 1);
        canvas.fill(D2D1::RectF(0, 0, size.width, 2.5f), p.accent);
    }

    void widget_page(Surface& surface) {
        auto& canvas = surface.canvas;
        const auto size = canvas.size();
        const auto p = colors(settings_);
        const float scale = static_cast<float>(settings_.scale);
        canvas.translate(0, 0);
        canvas.clear(p.card_bottom);
        const auto top = p.dark ? D2D1::ColorF(0x302B2C) : p.card;
        canvas.gradient(D2D1::RectF(0, 0, size.width, size.height), top, p.card_bottom);
        canvas.stroke(D2D1::RectF(.5f, .5f, size.width - .5f, size.height - .5f), p.border, 1, 9 * scale);
        surface.hits.clear();
        surface.hit_offset_y = 0;
        const float header = surface.metric < 0 ? 45 * scale : 44 * scale;
        const auto icon_color = p.text;
        if (surface.metric < 0) {
            draw_mark(canvas, D2D1::RectF(17 * scale, 10 * scale, 40 * scale, 33 * scale), p.accent);
            canvas.text(demo_ ? L"HwWidgets · DEMO" : L"HwWidgets", D2D1::RectF(51 * scale, 3 * scale, size.width - 76 * scale, header - 4 * scale), 18 * scale, p.text, true);
        } else {
            draw_icon(canvas, metric_icon(static_cast<Metric>(surface.metric)), D2D1::RectF(14 * scale, 11 * scale, 37 * scale, 34 * scale), p.text);
            canvas.text(name(static_cast<Metric>(surface.metric)), D2D1::RectF(44 * scale, 3 * scale, size.width - 66 * scale, header - 4 * scale), 15 * scale, p.text, true);
        }
        const float pin_right = size.width - 36 * scale;
        draw_icon(canvas, Icon::pin, D2D1::RectF(pin_right - 24 * scale, 12 * scale, pin_right - 6 * scale, 30 * scale), settings_.always_on_top ? icon_color : p.muted);
        draw_icon(canvas, Icon::close, D2D1::RectF(size.width - 29 * scale, 12 * scale, size.width - 11 * scale, 30 * scale), icon_color);
        add_hit(surface, D2D1::RectF(size.width - 75 * scale, 0, pin_right, header), [this] { settings_.always_on_top = !settings_.always_on_top; change(); });
        add_hit(surface, D2D1::RectF(pin_right, 0, size.width, header), [this, metric = surface.metric] {
            if (metric < 0 || std::count(settings_.visible.begin(), settings_.visible.end(), true) == 1) settings_.widgets_visible = false;
            else settings_.visible[static_cast<std::size_t>(metric)] = false;
            change(true);
        });
        canvas.line(D2D1::Point2F(0, header), D2D1::Point2F(size.width, header), p.divider);
        if (surface.metric < 0) {
            float y = header;
            for (std::size_t index = 0; index < metric_count; ++index) {
                if (!settings_.visible[index]) continue;
                const auto metric = static_cast<Metric>(index);
                draw_icon(canvas, metric_icon(metric), D2D1::RectF(21 * scale, y + 19 * scale, 48 * scale, y + 46 * scale), p.text);
                canvas.text(name(metric), D2D1::RectF(65 * scale, y + 5 * scale, size.width - 95 * scale, y + 46 * scale), 17 * scale, p.text);
                chart(canvas, index, D2D1::RectF(118 * scale, y + 38 * scale, size.width - 89 * scale, y + 56 * scale), p);
                canvas.text(format(metric, sample_.readings[index], settings_.fahrenheit), D2D1::RectF(size.width - 108 * scale, y + 4 * scale, size.width - 14 * scale, y + 45 * scale), 24 * scale, metric_color(index, p), true, DWRITE_TEXT_ALIGNMENT_TRAILING);
                y += 65 * scale;
                if (y + 4 * scale < size.height) canvas.line(D2D1::Point2F(10 * scale, y), D2D1::Point2F(size.width - 10 * scale, y), p.divider);
            }
        } else {
            const auto index = static_cast<std::size_t>(surface.metric);
            canvas.text(format(static_cast<Metric>(index), sample_.readings[index], settings_.fahrenheit), D2D1::RectF(15 * scale, header + 4 * scale, size.width - 13 * scale, 98 * scale), 38 * scale, metric_color(index, p), true);
            chart(canvas, index, D2D1::RectF(15 * scale, 100 * scale, size.width - 15 * scale, size.height - 14 * scale), p);
        }
    }

    void paint(Surface& surface) {
        PAINTSTRUCT paint{};
        BeginPaint(surface.window, &paint);
        if (surface.canvas.begin(surface.window)) {
            if (surface.metric == -2) main_page(surface);
            else widget_page(surface);
            surface.canvas.end();
        }
        EndPaint(surface.window, &paint);
    }

    void quit() {
        if (quitting_) return;
        quitting_ = true;
        monitor_.reset();
        log_.write(L"Cierre de HwWidgets C++.");
        persist();
        for (auto& widget : widgets_) if (widget->window) DestroyWindow(widget->window);
        widgets_.clear();
        if (tray_added_) {
            NOTIFYICONDATAW icon{sizeof(icon)};
            icon.hWnd = main_->window;
            icon.uID = 1;
            Shell_NotifyIconW(NIM_DELETE, &icon);
        }
        DestroyWindow(main_->window);
    }

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
        auto* surface = reinterpret_cast<Surface*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            surface = static_cast<Surface*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
            surface->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(surface));
        }
        if (!surface) return DefWindowProcW(window, message, wparam, lparam);
        auto& app = *surface->owner;
        const bool main = surface->metric == -2;
        if (message == app.taskbar_created_ && main) { app.add_tray(); return 0; }
        switch (message) {
        case WM_NCCALCSIZE:
            if (main) {
                if (IsZoomed(window)) {
                    MONITORINFO monitor{sizeof(MONITORINFO)};
                    if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                        RECT* bounds = wparam ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(lparam)->rgrc[0] : reinterpret_cast<RECT*>(lparam);
                        *bounds = monitor.rcWork;
                    }
                }
                return 0;
            }
            break;
        case WM_NCPAINT:
            if (main) return 0;
            break;
        case WM_PAINT: app.paint(*surface); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_SIZE:
            surface->canvas.resize(window);
            if (!main) app.round_widget(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO:
            if (main) {
                auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
                const UINT dpi = GetDpiForWindow(window) ? GetDpiForWindow(window) : GetDpiForSystem();
                MONITORINFO monitor{sizeof(MONITORINFO)};
                if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                    const auto work_width = monitor.rcWork.right - monitor.rcWork.left;
                    const auto work_height = monitor.rcWork.bottom - monitor.rcWork.top;
                    info->ptMinTrackSize = {std::min<LONG>(MulDiv(1020, dpi, 96), work_width), std::min<LONG>(MulDiv(690, dpi, 96), work_height)};
                    info->ptMaxPosition = {monitor.rcWork.left - monitor.rcMonitor.left, monitor.rcWork.top - monitor.rcMonitor.top};
                    info->ptMaxSize = {work_width, work_height};
                }
            }
            return 0;
        case WM_DPICHANGED: {
            const auto* rect = reinterpret_cast<RECT*>(lparam);
            SetWindowPos(window, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
            surface->canvas.resize(window);
            if (!main) { app.round_widget(window); app.keep_visible(window, false); }
            return 0;
        }
        case WM_DISPLAYCHANGE:
            if (!main) app.keep_visible(window, false);
            return 0;
        case WM_POWERBROADCAST:
            if (main && (wparam == PBT_APMRESUMEAUTOMATIC || wparam == PBT_APMRESUMESUSPEND)) app.reset_sensors();
            return TRUE;
        case WM_SETTINGCHANGE:
            if (main) { app.apply_title_theme(); app.invalidate(); }
            return 0;
        case WM_NCHITTEST: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ScreenToClient(window, &point);
            RECT client{};
            GetClientRect(window, &client);
            const float dpi = GetDpiForWindow(window) / 96.0f;
            const float x = point.x / dpi, y = point.y / dpi, width = client.right / dpi, height = client.bottom / dpi;
            if (!main) {
                const auto scale = static_cast<float>(app.settings_.scale);
                if (y >= 0 && y <= 45 * scale && x >= width - 75 * scale) return HTCLIENT;
                return app.settings_.locked ? HTCLIENT : HTCAPTION;
            }
            if (!IsZoomed(window)) {
                constexpr float edge = 6;
                if (y < edge) return x < edge ? HTTOPLEFT : x >= width - edge ? HTTOPRIGHT : HTTOP;
                if (y >= height - edge) return x < edge ? HTBOTTOMLEFT : x >= width - edge ? HTBOTTOMRIGHT : HTBOTTOM;
                if (x < edge) return HTLEFT;
                if (x >= width - edge) return HTRIGHT;
            }
            return y < title_height && x < width - 138 ? HTCAPTION : HTCLIENT;
        }
        case WM_MOUSEACTIVATE:
            if (!main) return MA_NOACTIVATE;
            break;
        case WM_EXITSIZEMOVE:
            if (!main) app.save_position(*surface);
            return 0;
        case WM_CONTEXTMENU:
        case WM_NCRBUTTONUP:
            if (!main) { app.popup(); return 0; }
            break;
        case WM_LBUTTONUP:
            {
                const float dpi = GetDpiForWindow(window) / 96.0f;
                const auto x = GET_X_LPARAM(lparam) / dpi;
                const auto y = GET_Y_LPARAM(lparam) / dpi;
                for (const auto& hit : surface->hits) if (x >= hit.rect.left && x < hit.rect.right && y >= hit.rect.top && y < hit.rect.bottom) { auto action = hit.action; action(); break; }
            }
            return 0;
        case update_message: if (main) app.on_reading(); return 0;
        case tray_message:
            if (lparam == WM_LBUTTONUP || lparam == WM_LBUTTONDBLCLK) app.show_main();
            else if (lparam == WM_RBUTTONUP) app.popup();
            return 0;
        case WM_TIMER:
            if (main && (app.smoke_ || app.benchmark_seconds_)) app.quit();
            return 0;
        case WM_CLOSE:
            if (main) { if (app.tray_added_) ShowWindow(window, SW_HIDE); else app.quit(); }
            return 0;
        case WM_DESTROY: if (main) PostQuitMessage(0); return 0;
        case WM_NCDESTROY: surface->window = nullptr; SetWindowLongPtrW(window, GWLP_USERDATA, 0); break;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }
};

} // namespace
} // namespace hw::ui

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    auto arguments = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool demo = false, smoke = false, replace = false, autostart = false;
    int benchmark_seconds = 0;
    std::filesystem::path preview_directory;
    for (int index = 1; index < argc; ++index) {
        const std::wstring_view argument(arguments[index]);
        if (argument == L"--demo") demo = true;
        if (argument == L"--smoke") { smoke = true; demo = true; }
        if (argument == L"--replace") replace = true;
        if (argument == L"--autostart") autostart = true;
        if (argument == L"--benchmark") benchmark_seconds = 300;
        if (argument == L"--render-preview" && index + 1 < argc) preview_directory = arguments[++index];
    }
    LocalFree(arguments);
    if (!preview_directory.empty()) {
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(initialized)) return 1;
        int result = 1;
        {
            hw::ui::Application preview(instance, true, true, false, 0);
            result = preview.render_preview(preview_directory);
        }
        CoUninitialize();
        return result;
    }
    HANDLE mutex = CreateMutexW(nullptr, TRUE, demo ? L"Local\\HwWidgets.Cplus.Demo" : L"Local\\HwWidgets.Cplus.Instance");
    if (!mutex) return 1;
    const bool exists = GetLastError() == ERROR_ALREADY_EXISTS;
    if (exists && !replace) {
        HWND window = FindWindowW(hw::ui::class_name, hw::ui::window_title(demo));
        if (window) { ShowWindow(window, SW_RESTORE); SetForegroundWindow(window); }
        CloseHandle(mutex);
        return 0;
    }
    if (exists && replace) {
        const auto result = WaitForSingleObject(mutex, 15000);
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) { CloseHandle(mutex); return 1; }
    }
    hw::ui::Application app(instance, demo, smoke, autostart, benchmark_seconds);
    const int result = app.run(show);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return result;
}
