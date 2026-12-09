#pragma once

#include <ui/graphics.hpp>

namespace ui {

// The theme's own wallpaper (Zandex: the wallpaper colour, two thin orbits
// and the mark, large, in a shade of it) at the canvas's size. The desktop
// draws it; Settings shows it in its previews. False when the SVG renderer
// fails.
bool draw_mark_wallpaper(Canvas& canvas);

}  // namespace ui
