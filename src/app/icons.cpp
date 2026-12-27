#include "app/icons.hpp"

#include <array>
#include <cmath>

namespace hw::ui {

Icon metric_icon(Metric metric) {
    switch (metric) {
    case Metric::cpu: return Icon::cpu;
    case Metric::cpu_temperature:
    case Metric::gpu_temperature: return Icon::thermometer;
    case Metric::memory: return Icon::memory;
    case Metric::gpu: return Icon::graphics;
    case Metric::fps: return Icon::display;
    default: return Icon::pulse;
    }
}

void draw_icon(Canvas& canvas, Icon icon, D2D1_RECT_F bounds, D2D1_COLOR_F color) {
    const float scale = std::min(bounds.right - bounds.left, bounds.bottom - bounds.top) / 24;
    const auto point = [&](float x, float y) { return D2D1::Point2F(bounds.left + x * scale, bounds.top + y * scale); };
    const auto rect = [&](float x, float y, float width, float height) {
        const auto a = point(x, y), b = point(x + width, y + height);
        return D2D1::RectF(a.x, a.y, b.x, b.y);
    };
    const float stroke = 1.65f * scale;
    const auto line = [&](float x, float y, float x2, float y2) { canvas.line(point(x, y), point(x2, y2), color, stroke); };
    const auto box = [&](float x, float y, float width, float height, float radius = 0) {
        canvas.stroke(rect(x, y, width, height), color, stroke, radius * scale);
    };
    const auto circle = [&](float x, float y, float radius) { canvas.ellipse(point(x, y), radius * scale, radius * scale, color, stroke); };
    switch (icon) {
    case Icon::home:
        line(2, 11, 12, 2); line(12, 2, 22, 11);
        line(4.5f, 9, 4.5f, 21); line(4.5f, 21, 10, 21); line(10, 21, 10, 15);
        line(10, 15, 14, 15); line(14, 15, 14, 21); line(14, 21, 19.5f, 21); line(19.5f, 21, 19.5f, 9);
        break;
    case Icon::grid:
        box(2, 2, 8, 8, 1.5f); box(14, 2, 8, 8, 1.5f); box(2, 14, 8, 8, 1.5f); box(14, 14, 8, 8, 1.5f);
        break;
    case Icon::pulse:
        line(1, 12, 6, 12); line(6, 12, 8.5f, 3); line(8.5f, 3, 13, 21); line(13, 21, 16, 8); line(16, 8, 18, 12); line(18, 12, 23, 12);
        break;
    case Icon::settings: {
        constexpr float pi = 3.14159265358979323846f;
        circle(12, 12, 3.5f);
        for (int i = 0; i < 8; ++i) {
            const float angle = i * pi / 4;
            const auto tooth = [&](float offset, float radius) { return point(12 + std::cos(angle + offset) * radius, 12 + std::sin(angle + offset) * radius); };
            const std::array corners{tooth(-0.25f, 8), tooth(-0.20f, 10.5f), tooth(0.20f, 10.5f), tooth(0.25f, 8), tooth(pi / 4 - 0.25f, 8)};
            for (std::size_t j = 1; j < corners.size(); ++j) canvas.line(corners[j - 1], corners[j], color, stroke);
        }
        break;
    }
    case Icon::cpu:
        box(5, 5, 14, 14, 2);
        box(8.5f, 8.5f, 7, 7, 1);
        for (float v : {8.0f, 12.0f, 16.0f}) { line(v, 1, v, 5); line(v, 19, v, 23); line(1, v, 5, v); line(19, v, 23, v); }
        break;
    case Icon::thermometer:
        box(9, 2, 6, 14, 3); circle(12, 17.5f, 4.5f); line(12, 7, 12, 17.5f);
        canvas.ellipse(point(12, 17.5f), 1.6f * scale, 1.6f * scale, color, stroke);
        break;
    case Icon::memory:
        box(1, 6.5f, 22, 11, 1);
        for (float x : {4.0f, 9.0f, 14.0f, 19.0f}) { box(x, 9, 2, 4.5f, 0.5f); line(x, 17.5f, x, 20); }
        line(7.5f, 4.5f, 7.5f, 6.5f); line(16.5f, 4.5f, 16.5f, 6.5f);
        break;
    case Icon::graphics:
        box(1, 5, 22, 14, 1);
        circle(7, 12, 3.5f); circle(16.5f, 12, 3.5f);
        line(7, 9, 7, 15); line(4, 12, 10, 12); line(16.5f, 9, 16.5f, 15); line(13.5f, 12, 19.5f, 12);
        line(4, 19, 4, 21); line(20, 19, 20, 21);
        break;
    case Icon::display:
        box(2, 3, 20, 14, 1); line(12, 17, 12, 21); line(8, 21, 16, 21);
        break;
    case Icon::pin:
        line(10, 3, 21, 14); line(11, 4, 6, 12); line(6, 12, 3, 13); line(3, 13, 11, 21);
        line(11, 21, 12, 15); line(12, 15, 20, 14); line(7, 17, 2, 22);
        break;
    case Icon::close:
        line(5, 5, 19, 19); line(19, 5, 5, 19);
        break;
    case Icon::minimize:
        line(4, 12, 20, 12);
        break;
    case Icon::maximize:
        box(5, 5, 14, 14, 0.5f);
        break;
    case Icon::restore:
        box(4, 8, 12, 12, 0.5f); line(8, 8, 8, 4); line(8, 4, 20, 4); line(20, 4, 20, 16); line(20, 16, 16, 16);
        break;
    }
}

void draw_mark(Canvas& canvas, D2D1_RECT_F bounds, D2D1_COLOR_F color) {
    const float scale = std::min(bounds.right - bounds.left, bounds.bottom - bounds.top) / 24;
    const auto p = [&](float x, float y) { return D2D1::Point2F(bounds.left + x * scale, bounds.top + y * scale); };
    // Original angular H/W monogram, in the same vermilion palette as the hardware accents.
    const std::array left{p(1, 2), p(7, 2), p(7, 10), p(13, 6), p(13, 13), p(7, 17), p(7, 22), p(1, 22)};
    const std::array right{p(16, 2), p(23, 2), p(23, 22), p(17, 22), p(17, 14), p(10, 18), p(10, 11), p(16, 7)};
    canvas.polygon(left, color);
    canvas.polygon(right, color);
}

} // namespace hw::ui
