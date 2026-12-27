#pragma once

#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <map>
#include <span>
#include <string_view>

namespace hw::ui {

using Microsoft::WRL::ComPtr;

class Canvas {
public:
    Canvas(ID2D1Factory* factory, IDWriteFactory* text);
    bool begin(HWND window);
    bool begin_bitmap(IWICBitmap* bitmap);
    void end();
    void resize(HWND window);
    D2D1_SIZE_F size() const { return target_->GetSize(); }
    void clear(D2D1_COLOR_F color);
    void fill(D2D1_RECT_F rect, D2D1_COLOR_F color, float radius = 0);
    void gradient(D2D1_RECT_F rect, D2D1_COLOR_F top, D2D1_COLOR_F bottom, float radius = 0);
    void stroke(D2D1_RECT_F rect, D2D1_COLOR_F color, float width = 1, float radius = 0);
    void line(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_COLOR_F color, float width = 1);
    void ellipse(D2D1_POINT_2F center, float rx, float ry, D2D1_COLOR_F color, float width = 1);
    void polygon(std::span<const D2D1_POINT_2F> points, D2D1_COLOR_F color);
    void translate(float x, float y);
    void text(std::wstring_view value, D2D1_RECT_F rect, float size, D2D1_COLOR_F color,
              bool bold = false, DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING);
private:
    bool initialize_target();
    void release_target();
    ID2D1SolidColorBrush* brush(D2D1_COLOR_F color);
    IDWriteTextFormat* text_format(float size, bool bold);
    ID2D1Factory* factory_;
    IDWriteFactory* text_;
    ComPtr<ID2D1RenderTarget> target_;
    ComPtr<ID2D1HwndRenderTarget> window_target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    std::map<std::array<float, 8>, ComPtr<ID2D1LinearGradientBrush>> gradients_;
    std::map<std::pair<float, bool>, ComPtr<IDWriteTextFormat>> formats_;
};

} // namespace hw::ui
