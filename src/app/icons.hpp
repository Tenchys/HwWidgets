#pragma once

#include "app/canvas.hpp"
#include "core/metrics.hpp"

namespace hw::ui {

enum class Icon { home, grid, pulse, settings, cpu, thermometer, memory, graphics, display, pin, close, minimize, maximize, restore };

Icon metric_icon(Metric metric);
void draw_icon(Canvas& canvas, Icon icon, D2D1_RECT_F bounds, D2D1_COLOR_F color);
void draw_mark(Canvas& canvas, D2D1_RECT_F bounds, D2D1_COLOR_F color);

} // namespace hw::ui
