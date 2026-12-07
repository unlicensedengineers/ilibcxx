#include <ui/wallpaper.hpp>
#include <ui/theme.hpp>
#include <svg_renderer.hpp>
#include <cstring.hpp>

namespace ui {

namespace {

void append_text(char* buffer, std::size_t capacity, const char* text) {
    std::size_t n = std::strlen(buffer);
    while (*text && n + 1 < capacity) buffer[n++] = *text++;
    buffer[n] = 0;
}

// The Zandex mark as drawn on the wallpaper (Figma "Screens · Shell",
// "Wallpaper mark"): its two halves in the coordinates of the 1440x900
// frame, less 460 in x (the part right of x = 460 holds all of it).
constexpr char kWallMarkTop[] =
    "M1125.34 -0.834564C878.122 -190.311 526.237 -166.852 304.279 55.1062C84.1251 275.26 66.0797 625.341 253.752 "
    "870.758C266.985 888.803 281.421 890.006 297.061 874.367L500.974 670.454C513.004 658.424 514.808 644.589 506.387 "
    "628.95C414.356 464.737 464.883 269.846 620.073 177.815C753.609 98.4151 910.604 103.829 1044.14 150.747C1060.98 "
    "156.762 1075.42 153.754 1087.45 141.724L1128.95 49.6926C1143.39 30.4441 1142.19 13.6017 1125.34 -0.834564Z";
constexpr char kWallMarkBottom[] =
    "M374.656 980.835C621.878 1170.31 973.763 1146.85 1195.72 924.894C1415.88 704.74 1433.92 354.66 1246.25 "
    "109.242C1233.02 91.1969 1218.58 89.9939 1202.94 105.633L999.027 309.546C986.996 321.576 985.192 335.411 993.613 "
    "351.051C1085.64 515.264 1035.12 710.154 879.927 802.185C746.391 881.585 589.396 876.171 455.86 829.253C439.018 "
    "823.238 424.582 826.246 412.551 838.276L371.047 930.308C356.611 949.556 357.814 966.398 374.656 980.835Z";

void append_number(char* out, std::size_t size, int value) {
    char digits[16];
    int n = 0;
    const bool negative = value < 0;
    unsigned v = negative ? static_cast<unsigned>(-value) : static_cast<unsigned>(value);
    do {
        digits[n++] = static_cast<char>('0' + v % 10);
        v /= 10;
    } while (v != 0 && n < 15);
    char text[18];
    int at = 0;
    if (negative) {
        text[at++] = '-';
    }
    while (n > 0) {
        text[at++] = digits[--n];
    }
    text[at] = '\0';
    append_text(out, size, text);
}

void append_colour(char* out, std::size_t size, Color c) {
    static const char kHex[] = "0123456789abcdef";
    const char text[8] = { '#', kHex[c.r >> 4], kHex[c.r & 15], kHex[c.g >> 4], kHex[c.g & 15],
                           kHex[c.b >> 4], kHex[c.b & 15], '\0' };
    append_text(out, size, text);
}

// A circle as a path of four cubic quarters: the renderer flattens curves by
// their length on screen, but a <circle> always into 48 lines, which shows
// on one this large.
void append_circle_path(char* out, std::size_t size, int cx, int cy, int r) {
    const int k = r * 5523 / 10000;   // the control points' distance for a quarter
    const int points[] = {
        cx + r, cy,
        cx + r, cy + k, cx + k, cy + r, cx, cy + r,
        cx - k, cy + r, cx - r, cy + k, cx - r, cy,
        cx - r, cy - k, cx - k, cy - r, cx, cy - r,
        cx + k, cy - r, cx + r, cy - k, cx + r, cy,
    };
    append_text(out, size, "M");
    for (int i = 0; i < 26; ++i) {
        if (i == 2 || i == 8 || i == 14 || i == 20) {
            append_text(out, size, "C");
        } else if (i > 0) {
            append_text(out, size, " ");
        }
        append_number(out, size, points[i]);
    }
    append_text(out, size, "Z");
}

// The theme's wallpaper (Zandex: Figma "Screens · Shell"'s), at any size: the
// wallpaper colour, two thin orbits around the right half and the mark,
// large, in a shade of it. The 1440x900 frame is scaled to cover the screen;
// what is cut off is cut on the left, or evenly at the top and bottom, so the
// mark stays whole. False when the SVG renderer fails.
}  // namespace

bool draw_mark_wallpaper(Canvas& canvas) {
    const Theme& t = theme();
    const int w = canvas.width();
    const int h = canvas.height();
    if (w <= 0 || h <= 0 || canvas.pitch() <= 0) {
        return false;
    }
    // The part of the frame shown, in frame units.
    int viewW = 1440, viewH = 900, viewX = 0, viewY = 0;
    if (w * 900 > h * 1440) {        // wider than 16:10: cut the top and bottom
        viewH = 1440 * h / w;
        viewY = (900 - viewH) / 2;
    } else {                          // narrower: cut the left
        viewW = 900 * w / h;
        viewX = 1440 - viewW;
    }
    canvas.fill({ 0, 0, w, h }, t.color("wallpaper/base", t.wallpaperTop));

    static char svg[2048];
    svg[0] = '\0';
    const std::size_t size = sizeof(svg);
    append_text(svg, size, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"");
    append_number(svg, size, viewX - 460);
    append_text(svg, size, " ");
    append_number(svg, size, viewY);
    append_text(svg, size, " ");
    append_number(svg, size, viewW);
    append_text(svg, size, " ");
    append_number(svg, size, viewH);
    append_text(svg, size, "\"><path fill=\"none\" stroke-width=\"2\" stroke=\"");
    append_colour(svg, size, t.wallpaperArc);
    append_text(svg, size, "\" d=\"");
    append_circle_path(svg, size, 750, 490, 949);
    append_text(svg, size, "\"/><path fill=\"none\" stroke-width=\"1\" stroke=\"");
    append_colour(svg, size, t.wallpaperArc);
    append_text(svg, size, "\" d=\"");
    append_circle_path(svg, size, 750, 490, 1249);
    append_text(svg, size, "\"/><path fill=\"");
    append_colour(svg, size, t.wallpaperFold);
    append_text(svg, size, "\" d=\"");
    append_text(svg, size, kWallMarkTop);
    append_text(svg, size, "\"/><path fill=\"");
    append_colour(svg, size, t.wallpaperFold);
    append_text(svg, size, "\" d=\"");
    append_text(svg, size, kWallMarkBottom);
    append_text(svg, size, "\"/></svg>");

    const std::SvgRenderer::PixelBuffer target = { canvas.pixels(), w, h, canvas.pitch() };
    std::SvgRenderer::RenderOptions options = std::SvgRenderer::default_options();
    options.width = w;
    options.height = h;
    return std::SvgRenderer::render(svg, target, options);
}


}  // namespace ui
