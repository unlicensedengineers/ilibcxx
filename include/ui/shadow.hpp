#pragma once

#include <ui/graphics.hpp>

namespace ui {

// A drop shadow as Figma draws one: rect moved down by dy, blurred by blur,
// alpha (0..1) of color; only what lies outside rect is drawn.
void draw_drop_shadow(Canvas& canvas, const Rect& rect, int radius, int blur, int dy, Color color, float alpha);

}  // namespace ui
