#include "app/canvas.hpp"

namespace hw::ui {

Canvas::Canvas(ID2D1Factory* factory, IDWriteFactory* text) : factory_(factory), text_(text) {}

bool Canvas::begin(HWND window) {
    if (!target_) {
        RECT client{};
        GetClientRect(window, &client);
        const auto dpi = static_cast<float>(GetDpiForWindow(window));
        auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(), dpi, dpi);
        auto hwnd = D2D1::HwndRenderTargetProperties(window, D2D1::SizeU(client.right, client.bottom), D2D1_PRESENT_OPTIONS_NONE);
        if (FAILED(factory_->CreateHwndRenderTarget(properties, hwnd, &window_target_))) return false;
        target_ = window_target_;
        if (!initialize_target()) return false;
    }
    target_->BeginDraw();
    return true;
}

bool Canvas::begin_bitmap(IWICBitmap* bitmap) {
    release_target();
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (FAILED(factory_->CreateWicBitmapRenderTarget(bitmap, properties, &target_)) || !initialize_target()) return false;
    target_->BeginDraw();
    return true;
}

bool Canvas::initialize_target() {
    if (FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush_))) {
        release_target();
        return false;
    }
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

void Canvas::release_target() {
    gradients_.clear();
    brush_.Reset();
    target_.Reset();
    window_target_.Reset();
}

void Canvas::end() {
    if (FAILED(target_->EndDraw())) release_target();
}

void Canvas::resize(HWND window) {
    if (!window_target_) return;
    RECT client{};
    GetClientRect(window, &client);
    const auto dpi = static_cast<float>(GetDpiForWindow(window));
    target_->SetDpi(dpi, dpi);
    if (client.right && client.bottom) window_target_->Resize(D2D1::SizeU(client.right, client.bottom));
}

ID2D1SolidColorBrush* Canvas::brush(D2D1_COLOR_F color) { brush_->SetColor(color); return brush_.Get(); }
void Canvas::clear(D2D1_COLOR_F color) { target_->Clear(color); }

void Canvas::fill(D2D1_RECT_F rect, D2D1_COLOR_F color, float radius) {
    if (radius) target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush(color));
    else target_->FillRectangle(rect, brush(color));
}

void Canvas::gradient(D2D1_RECT_F rect, D2D1_COLOR_F top, D2D1_COLOR_F bottom, float radius) {
    const std::array<float, 8> key{top.r, top.g, top.b, top.a, bottom.r, bottom.g, bottom.b, bottom.a};
    auto& gradient = gradients_[key];
    if (!gradient) {
        const D2D1_GRADIENT_STOP stops[] = {{0.0f, top}, {1.0f, bottom}};
        ComPtr<ID2D1GradientStopCollection> collection;
        if (FAILED(target_->CreateGradientStopCollection(stops, 2, &collection))) return;
        if (FAILED(target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, 1)), collection.Get(), &gradient))) return;
    }
    gradient->SetStartPoint(D2D1::Point2F(rect.left, rect.top));
    gradient->SetEndPoint(D2D1::Point2F(rect.left, rect.bottom));
    if (radius) target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), gradient.Get());
    else target_->FillRectangle(rect, gradient.Get());
}

void Canvas::stroke(D2D1_RECT_F rect, D2D1_COLOR_F color, float width, float radius) {
    if (radius) target_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush(color), width);
    else target_->DrawRectangle(rect, brush(color), width);
}

void Canvas::line(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_COLOR_F color, float width) { target_->DrawLine(a, b, brush(color), width); }

void Canvas::ellipse(D2D1_POINT_2F center, float rx, float ry, D2D1_COLOR_F color, float width) {
    target_->DrawEllipse(D2D1::Ellipse(center, rx, ry), brush(color), width);
}

void Canvas::polygon(std::span<const D2D1_POINT_2F> points, D2D1_COLOR_F color) {
    if (points.size() < 3) return;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (SUCCEEDED(sink->Close())) target_->FillGeometry(path.Get(), brush(color));
}

void Canvas::translate(float x, float y) {
    target_->SetTransform(D2D1::Matrix3x2F::Translation(x, y));
}

IDWriteTextFormat* Canvas::text_format(float size, bool bold) {
    auto& format = formats_[{size, bold}];
    if (!format) {
        text_->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"es-ES", &format);
        if (format) {
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }
    return format.Get();
}

void Canvas::text(std::wstring_view value, D2D1_RECT_F rect, float size, D2D1_COLOR_F color, bool bold, DWRITE_TEXT_ALIGNMENT alignment) {
    if (auto* format = text_format(size, bold)) {
        format->SetTextAlignment(alignment);
        target_->DrawTextW(value.data(), static_cast<UINT32>(value.size()), format, rect, brush(color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
}

} // namespace hw::ui
