#include <ui/graphics.hpp>

#include <cmath.hpp>
#include <cstring.hpp>
#include <fcntl.h>
#include <instantos/paths.h>
#include <math.h>
#include <new.hpp>
#include <syscall.hpp>

// stb_truetype, private to this file, with the few maths functions it needs.
namespace ui_stb {
static double cuberoot(double value) {
    if (value == 0.0) {
        return 0.0;
    }
    const double sign = value < 0.0 ? -1.0 : 1.0;
    double guess = std::fabs(value);
    if (guess < 1.0) {
        guess = 1.0;
    }
    for (int iteration = 0; iteration < 24; ++iteration) {
        guess = (2.0 * guess + std::fabs(value) / (guess * guess)) / 3.0;
    }
    return sign * guess;
}

static double fmod(double value, double modulus) {
    return std::fmod(value, modulus);
}

static double pow(double value, double exponent) {
    const double diff = exponent - 1.0 / 3.0;
    if (diff > -0.000001 && diff < 0.000001) {
        return cuberoot(value);
    }
    if (exponent == 0.0) {
        return 1.0;
    }
    if (exponent == 1.0) {
        return value;
    }
    const double integer = std::floor(exponent);
    if (exponent == integer) {
        const bool negative = integer < 0.0;
        const std::uint64_t count = static_cast<std::uint64_t>(negative ? -integer : integer);
        double result = 1.0;
        for (std::uint64_t index = 0; index < count; ++index) {
            result *= value;
        }
        return negative ? (result == 0.0 ? 0.0 : 1.0 / result) : result;
    }
    return 1.0;
}

static double acos(double value) {
    if (value <= -1.0) {
        return 3.14159265358979323846;
    }
    if (value >= 1.0) {
        return 0.0;
    }
    return static_cast<double>(acosf(static_cast<float>(value)));
}
}  // namespace ui_stb

// stb wants a NULL that converts to any pointer type.
#ifdef NULL
#undef NULL
#endif
#define NULL 0
#define STBTT_ifloor(x) static_cast<int>(std::floor(x))
#define STBTT_iceil(x) static_cast<int>(std::ceil(x))
#define STBTT_sqrt(x) std::sqrt(x)
#define STBTT_fmod(x, y) ui_stb::fmod((x), (y))
#define STBTT_pow(x, y) ui_stb::pow((x), (y))
#define STBTT_cos(x) std::cos(x)
#define STBTT_acos(x) ui_stb::acos((x))
#define STBTT_fabs(x) std::fabs(x)
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

namespace ui {

// How text is rendered (the quality of every word on screen):
// - Glyphs are rasterized once each, at 1x, with stb_truetype's exact-area
//   anti-aliasing, and kept.
// - Pen positions are in 1/64 px: each glyph's advance is the font's, not
//   rounded, and pairs are kerned (the font's kern/GPOS tables), so spacing is
//   even. A glyph is drawn from one of kPhases bitmaps rendered at quarter-
//   pixel offsets, whichever is nearest its pen position.
// - The scale is nudged (at most half a pixel of x-height) so the x-height
//   lands on a whole pixel: lowercase tops and the baseline are then sharp,
//   as a light autohinter makes them.
// - A monospaced font keeps whole-pixel advances and no kerning, so columns
//   (the terminal, the editor) stay on a grid.
// Everything beyond loading the file is done when first needed.

namespace {
constexpr int kFirstGlyph = 32;
constexpr int kLastGlyph = 126;
constexpr int kAsciiCount = kLastGlyph - kFirstGlyph + 1;
constexpr int kPhases = 4;
constexpr int kNoGlyphAdvance = 6;
// Beyond ASCII: Latin-1 (U+00A0..U+00FF), then these.
constexpr std::uint32_t kExtraCodepoints[] = {
    0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2039, 0x203A,
    0x2190, 0x2191, 0x2192, 0x2193, 0x2212, 0x2713, 0x2715, 0x00D7,
};
constexpr int kLatinCount = 0x100 - 0xA0;
constexpr int kExtraCount = kLatinCount + static_cast<int>(sizeof(kExtraCodepoints) / sizeof(kExtraCodepoints[0]));
constexpr int kSlots = kAsciiCount + kExtraCount;
constexpr std::int16_t kUnknownKern = -32768;

constexpr char kUIFontPath[] = INSTANTOS_FONTS_DIR "Inter-Regular.ttf";
constexpr float kUIFontEm = 13.0f;
constexpr char kFallbackFontPath[] = INSTANTOS_FONTS_DIR "JetBrainsMono-Regular.ttf";
constexpr std::uint32_t kFallbackPixelHeight = 13;

// The glyph slot of a code point, or -1.
int slot_of(std::uint32_t cp) {
    if (cp >= kFirstGlyph && cp <= kLastGlyph) {
        return static_cast<int>(cp) - kFirstGlyph;
    }
    if (cp >= 0xA0 && cp <= 0xFF) {
        return kAsciiCount + static_cast<int>(cp - 0xA0);
    }
    for (int i = 0; i < kExtraCount - kLatinCount; ++i) {
        if (kExtraCodepoints[i] == cp) {
            return kAsciiCount + kLatinCount + i;
        }
    }
    return -1;
}

std::uint32_t codepoint_of(int slot) {
    if (slot < kAsciiCount) {
        return static_cast<std::uint32_t>(slot + kFirstGlyph);
    }
    slot -= kAsciiCount;
    return slot < kLatinCount ? static_cast<std::uint32_t>(0xA0 + slot) : kExtraCodepoints[slot - kLatinCount];
}

const Font::Glyph kNoGlyph = { nullptr, 0, 0, 0, 0, kNoGlyphAdvance };
}  // namespace

struct Font::Data {
    unsigned char* file;
    stbtt_fontinfo info;
    float scale;
    int lineHeight;
    int ascent;
    bool monospace;
    bool kerning;                       // the font has kern or GPOS tables
    Glyph glyphs[kSlots][kPhases];
    bool rendered[kSlots][kPhases];
    int advance64[kSlots];              // 0: not read yet
    std::int16_t* kern;                 // ASCII pairs in 1/64 px, kUnknownKern until asked
};

namespace {

// Renders code point `cp` into `glyph`, `phase` quarters of a pixel right.
void render_glyph(const stbtt_fontinfo* info, float scale, std::uint32_t cp, int phase, Font::Glyph& glyph) {
    const float shift = static_cast<float>(phase) / kPhases;
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    stbtt_GetCodepointBitmapBoxSubpixel(info, static_cast<int>(cp), scale, scale, shift, 0.0f, &x0, &y0, &x1, &y1);
    const int width = x1 - x0;
    const int height = y1 - y0;
    if (width <= 0 || height <= 0) {
        return;
    }
    auto* alpha = new (std::nothrow) std::uint8_t[static_cast<std::size_t>(width) * height];
    if (!alpha) {
        return;
    }
    stbtt_MakeCodepointBitmapSubpixel(info, alpha, width, height, width, scale, scale, shift, 0.0f, static_cast<int>(cp));
    glyph.alpha = alpha;
    glyph.width = width;
    glyph.height = height;
    glyph.xOffset = x0;
    glyph.yOffset = y0;
}

}  // namespace

Font::Font(Font&& other) noexcept : data_(other.data_) {
    other.data_ = nullptr;
}

Font& Font::operator=(Font&& other) noexcept {
    if (this != &other) {
        reset();
        data_ = other.data_;
        other.data_ = nullptr;
    }
    return *this;
}

Font::~Font() {
    reset();
}

void Font::reset() {
    if (!data_) {
        return;
    }
    for (int s = 0; s < kSlots; ++s) {
        for (int p = 0; p < kPhases; ++p) {
            delete[] data_->glyphs[s][p].alpha;
        }
    }
    delete[] data_->kern;
    delete[] data_->file;
    delete data_;
    data_ = nullptr;
}

bool Font::load(const char* path, std::uint32_t pixelHeight) {
    return load_scaled(path, static_cast<float>(pixelHeight), false);
}

bool Font::load_em(const char* path, float emPixels) {
    return load_scaled(path, emPixels, true);
}

bool Font::load_scaled(const char* path, float fontSize, bool em) {
    reset();
    std::Stat stat = {};
    if (!path || std::stat(path, &stat) == static_cast<std::uint64_t>(-1) || stat.st_size == 0) {
        return false;
    }
    const std::Handle file = std::open(path, O_RDONLY);
    if (file == static_cast<std::Handle>(-1)) {
        return false;
    }
    Data* data = new (std::nothrow) Data {};
    const std::size_t size = static_cast<std::size_t>(stat.st_size);
    unsigned char* bytes = data ? new (std::nothrow) unsigned char[size] : nullptr;
    std::size_t total = 0;
    while (bytes && total < size) {
        const std::uint64_t got = std::read(file, bytes + total, size - total);
        if (got == static_cast<std::uint64_t>(-1) || got == 0) {
            break;
        }
        total += static_cast<std::size_t>(got);
    }
    std::close(file);
    if (!bytes || total != size) {
        delete[] bytes;
        delete data;
        return false;
    }
    data->file = bytes;

    const int offset = stbtt_GetFontOffsetForIndex(bytes, 0);
    if (offset < 0 || stbtt_InitFont(&data->info, bytes, offset) == 0) {
        delete[] bytes;
        delete data;
        return false;
    }
    float scale = em ? stbtt_ScaleForMappingEmToPixels(&data->info, fontSize)
                     : stbtt_ScaleForPixelHeight(&data->info, fontSize);
    // The x-height on a whole pixel (Inter 13: 7.06 -> 7).
    int bx0 = 0;
    int by0 = 0;
    int bx1 = 0;
    int by1 = 0;
    if (stbtt_GetCodepointBox(&data->info, 'x', &bx0, &by0, &bx1, &by1) && by1 > 0) {
        const float xHeight = static_cast<float>(by1) * scale;
        const float snapped = std::floor(xHeight + 0.5f);
        if (snapped >= 1.0f) {
            scale *= snapped / xHeight;
        }
    }
    data->scale = scale;

    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
    stbtt_GetFontVMetrics(&data->info, &ascent, &descent, &lineGap);
    data->ascent = static_cast<int>(ascent * scale + 0.999f);
    data->lineHeight = static_cast<int>((ascent - descent + lineGap) * scale + 0.999f);
    if (data->lineHeight <= 0) {
        data->lineHeight = static_cast<int>(fontSize) + 4;
    }

    int advanceI = 0;
    int advanceM = 0;
    int bearing = 0;
    stbtt_GetCodepointHMetrics(&data->info, 'i', &advanceI, &bearing);
    stbtt_GetCodepointHMetrics(&data->info, 'M', &advanceM, &bearing);
    data->monospace = advanceI == advanceM;
    data->kerning = !data->monospace && (data->info.kern != 0 || data->info.gpos != 0);

    data_ = data;
    return true;
}

int Font::line_height() const {
    return data_ ? data_->lineHeight : 0;
}

int Font::ascent() const {
    return data_ ? data_->ascent : 0;
}

int Font::advance64(std::uint32_t cp) const {
    const int slot = data_ ? slot_of(cp) : -1;
    if (slot < 0) {
        return kNoGlyphAdvance * 64;
    }
    int& cached = data_->advance64[slot];
    if (cached == 0) {
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&data_->info, static_cast<int>(cp), &advance, &bearing);
        float pixels = static_cast<float>(advance) * data_->scale;
        if (data_->monospace) {
            pixels = std::floor(pixels + 0.5f);   // whole cells
        }
        cached = static_cast<int>(pixels * 64.0f + 0.5f);
        if (cached <= 0) {
            cached = kNoGlyphAdvance * 64;
        }
    }
    return cached;
}

int Font::kern64(std::uint32_t left, std::uint32_t right) const {
    if (!data_ || !data_->kerning || left == 0) {
        return 0;
    }
    const int a = slot_of(left);
    const int b = slot_of(right);
    if (a < 0 || b < 0 || a >= kAsciiCount || b >= kAsciiCount) {
        return 0;   // only ASCII pairs are kerned
    }
    if (!data_->kern) {
        data_->kern = new (std::nothrow) std::int16_t[kAsciiCount * kAsciiCount];
        if (!data_->kern) {
            return 0;
        }
        for (int i = 0; i < kAsciiCount * kAsciiCount; ++i) {
            data_->kern[i] = kUnknownKern;
        }
    }
    std::int16_t& cached = data_->kern[a * kAsciiCount + b];
    if (cached == kUnknownKern) {
        const int units = stbtt_GetCodepointKernAdvance(&data_->info, static_cast<int>(left), static_cast<int>(right));
        const float value = static_cast<float>(units) * data_->scale * 64.0f;
        cached = static_cast<std::int16_t>(value < 0.0f ? value - 0.5f : value + 0.5f);
    }
    return cached;
}

const Font::Glyph& Font::glyph_at(std::uint32_t cp, int phase) const {
    const int slot = data_ ? slot_of(cp) : -1;
    if (slot < 0) {
        return kNoGlyph;
    }
    if (phase < 0 || phase >= kPhases || data_->monospace) {
        phase = 0;
    }
    Glyph& glyph = data_->glyphs[slot][phase];
    if (!data_->rendered[slot][phase]) {
        data_->rendered[slot][phase] = true;
        glyph = { nullptr, 0, 0, 0, 0, 0 };
        render_glyph(&data_->info, data_->scale, codepoint_of(slot), phase, glyph);
        glyph.advance = (advance64(cp) + 32) >> 6;
    }
    return glyph;
}

const Font::Glyph& Font::glyph(unsigned char ch) const {
    if (ch < kFirstGlyph || ch > kLastGlyph) {
        return kNoGlyph;
    }
    return glyph_at(ch, 0);
}

const Font::Glyph& Font::glyph_of(std::uint32_t cp) const {
    return glyph_at(cp, 0);
}

void Font::pen_position(int pen64, int* pixel, int* phase) {
    const int quarters = (pen64 * kPhases + 32) >> 6;   // rounded to the nearest phase
    *pixel = quarters >> 2;
    *phase = quarters & (kPhases - 1);
}

std::uint32_t Font::next_codepoint(const char* text, std::size_t* at) {
    const auto* s = reinterpret_cast<const unsigned char*>(text);
    const std::size_t i = *at;
    const unsigned char c = s[i];
    int extra = c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 ? (c < 0xF0 ? 2 : 0) : c >= 0xC0 ? 1 : 0;
    std::uint32_t cp = extra == 3 ? c & 0x07u : extra == 2 ? c & 0x0Fu : extra == 1 ? c & 0x1Fu : c;
    for (int k = 1; k <= extra; ++k) {
        if ((s[i + k] & 0xC0) != 0x80) {
            *at = i + 1;
            return c;   // not UTF-8: the byte stands for itself
        }
        cp = cp << 6 | (s[i + k] & 0x3Fu);
    }
    *at = i + 1 + extra;
    return cp;
}

int Font::width64(const char* text, std::size_t length) const {
    if (!data_ || !text) {
        return 0;
    }
    int pen = 0;
    std::uint32_t previous = 0;
    for (std::size_t i = 0; i < length && text[i] != '\0';) {
        const std::uint32_t cp = next_codepoint(text, &i);
        pen += kern64(previous, cp) + advance64(cp);
        previous = cp;
    }
    return pen;
}

int Font::width(const char* text, std::size_t length) const {
    return (width64(text, length) + 32) >> 6;
}

int Font::width(const char* text) const {
    return width(text, static_cast<std::size_t>(-1));
}

int Font::fit(const char* text, int maxWidth, char* out, std::size_t outSize) const {
    if (!out || outSize == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!text) {
        return 0;
    }
    std::size_t length = 0;
    while (text[length] != '\0' && length + 1 < outSize) {
        ++length;
    }
    if (width(text, length) <= maxWidth && text[length] == '\0') {
        std::memcpy(out, text, length);
        out[length] = '\0';
        return width(out);
    }
    // Cut, between characters: as much as fits in front of "..".
    const int max64 = maxWidth * 64;
    const int dots = width64("..", 2);
    int used = 0;
    std::size_t keep = 0;
    std::uint32_t previous = 0;
    while (keep < length) {
        std::size_t next = keep;
        const std::uint32_t cp = next_codepoint(text, &next);
        const int advance = kern64(previous, cp) + advance64(cp);
        if (used + advance + dots > max64 || next + 3 > outSize) {
            break;
        }
        used += advance;
        previous = cp;
        keep = next;
    }
    if (used + dots > max64 || keep + 3 > outSize) {
        return 0;
    }
    std::memcpy(out, text, keep);
    out[keep] = '.';
    out[keep + 1] = '.';
    out[keep + 2] = '\0';
    return width(out);
}

Font& Font::ui() {
    static Font font;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (!font.load_em(kUIFontPath, kUIFontEm)) {
            font.load(kFallbackFontPath, kFallbackPixelHeight);
        }
    }
    return font;
}

}  // namespace ui
