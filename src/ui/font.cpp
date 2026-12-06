#include <ui/graphics.hpp>

#include <cmath.hpp>
#include <cstring.hpp>
#include <fcntl.h>
#include <instantos/paths.h>
#include <math.h>
#include <stdlib.h>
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
// - Sized by pixel height (Font::load), the scale is nudged (at most half a
//   pixel of x-height) so the x-height lands on a whole pixel, as a light
//   autohinter does. Sized by em (load_em, the design's sizes) it is not:
//   text is then exactly as wide as in Figma.
// - A monospaced font keeps whole-pixel advances and no kerning, so columns
//   (the terminal, the editor) stay on a grid.
// - Any code point can be drawn: a glyph is looked up in the font, then in
//   the fallback fonts below in order (each mapped when first asked, sized to
//   the same em), and kept. What no font has is a small box. There is no
//   shaping: a combining mark sits where its glyph puts it, and text runs
//   left to right.
// Everything beyond loading the file is done when first needed.

namespace {
constexpr int kFirstGlyph = 32;
constexpr int kLastGlyph = 126;
constexpr int kAsciiCount = kLastGlyph - kFirstGlyph + 1;
constexpr int kPhases = 4;
constexpr int kNoGlyphAdvance = 6;
constexpr int kDirect = 0x100;          // code points below have a slot of their own
constexpr int kFirstBuckets = 256;
constexpr std::int16_t kUnknownKern = -32768;

constexpr char kUIFontPath[] = INSTANTOS_FONTS_DIR "Inter-Regular.ttf";
constexpr float kUIFontEm = 13.0f;
constexpr char kFallbackFontPath[] = INSTANTOS_FONTS_DIR "JetBrainsMono-Regular.ttf";
constexpr std::uint32_t kFallbackPixelHeight = 13;

// ---- font files --------------------------------------------------------------

// A font file in memory, kept for the life of the program and shared by every
// Font made from it (the theme loads one file at several sizes).
struct Face {
    char path[96];
    int index;                          // the face in a collection
    const unsigned char* bytes;
    stbtt_fontinfo info;
    bool ok;
};

constexpr int kMaxFaces = 32;
Face gFaces[kMaxFaces];
int gFaceCount = 0;
bool gFaceLock = false;

struct FaceGuard {
    FaceGuard() {
        while (__atomic_test_and_set(&gFaceLock, __ATOMIC_ACQUIRE)) {
        }
    }
    ~FaceGuard() { __atomic_clear(&gFaceLock, __ATOMIC_RELEASE); }
};

// The file's bytes: mapped (its pages are then shared by every program that
// has the font, and only those touched are read), or read into the heap.
const unsigned char* file_bytes(const char* path) {
    std::Stat stat = {};
    if (std::stat(path, &stat) == static_cast<std::uint64_t>(-1) || stat.st_size == 0) {
        return nullptr;
    }
    const std::Handle file = std::open(path, O_RDONLY);
    if (file == static_cast<std::Handle>(-1)) {
        return nullptr;
    }
    const std::size_t size = static_cast<std::size_t>(stat.st_size);
    struct {
        std::uint64_t address, length, protection, flags, file, offset;
    } args = { 0, size, 1 /* read */, 2 /* private */, file, 0 };
    const std::uint64_t mapped = _syscall_impl(static_cast<std::uint64_t>(std::Syscall::MmapFile),
                                               reinterpret_cast<std::uint64_t>(&args));
    if (mapped != 0 && mapped < static_cast<std::uint64_t>(-4096)) {
        std::close(file);
        return reinterpret_cast<const unsigned char*>(mapped);
    }
    unsigned char* bytes = new (std::nothrow) unsigned char[size];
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
        return nullptr;
    }
    return bytes;
}

// The face of `path` (asked once per path; a file that is not there or not a
// font stays known as such), or null.
Face* face_of(const char* path, int index) {
    if (!path) {
        return nullptr;
    }
    FaceGuard guard;
    for (int i = 0; i < gFaceCount; ++i) {
        if (gFaces[i].index == index && std::strcmp(gFaces[i].path, path) == 0) {
            return gFaces[i].ok ? &gFaces[i] : nullptr;
        }
    }
    if (gFaceCount == kMaxFaces || std::strlen(path) >= sizeof(gFaces[0].path)) {
        return nullptr;
    }
    Face& face = gFaces[gFaceCount];
    std::strcpy(face.path, path);
    face.index = index;
    face.ok = false;
    face.bytes = file_bytes(path);
    if (face.bytes) {
        const int offset = stbtt_GetFontOffsetForIndex(face.bytes, index);
        face.ok = offset >= 0 && stbtt_InitFont(&face.info, face.bytes, offset) != 0;
    }
    ++gFaceCount;   // the bytes of a file that is no font stay: it is asked once
    return face.ok ? &face : nullptr;
}

// ---- fallback fonts ----------------------------------------------------------

// Asked in this order for what the font itself lacks (tools/fetch-fonts.sh
// gets the Noto ones; a file that is not in the image is skipped). Text
// symbols come before the emoji font, so a check mark or an arrow is drawn as
// text; the two fonts of the UI stand in for each other (JetBrains Mono has
// the box-drawing characters).
struct Fallback {
    const char* path;
    bool byLanguage;                    // a collection: the face of LANG
};
constexpr Fallback kFallbacks[] = {
    { INSTANTOS_FONTS_DIR "NotoSans-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "JetBrainsMono-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "Inter-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansSymbols2-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansSymbols-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansMath-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansArmenian-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansGeorgian-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansThai-Regular.ttf", false },
    { INSTANTOS_FONTS_DIR "NotoSansCJK-Regular.ttc", true },
    { INSTANTOS_FONTS_DIR "NotoEmoji-Regular.ttf", false },
};
constexpr int kFallbackCount = static_cast<int>(sizeof(kFallbacks) / sizeof(kFallbacks[0]));

// Noto Sans CJK's faces draw the characters Chinese, Japanese and Korean
// share each in its own way: 0 Japanese, 1 Korean, 2 Simplified Chinese,
// 3 Traditional Chinese (Taiwan), 4 Hong Kong.
int cjk_face_of_language() {
    const char* lang = getenv("LANG");
    if (!lang) {
        return 2;
    }
    if (std::strncmp(lang, "ja", 2) == 0) {
        return 0;
    }
    if (std::strncmp(lang, "ko", 2) == 0) {
        return 1;
    }
    if (std::strncmp(lang, "zh_TW", 5) == 0 || std::strncmp(lang, "zh-TW", 5) == 0) {
        return 3;
    }
    if (std::strncmp(lang, "zh_HK", 5) == 0 || std::strncmp(lang, "zh-HK", 5) == 0) {
        return 4;
    }
    return 2;
}

Face* fallback_face(int which) {
    static Face* faces[kFallbackCount];
    static bool asked[kFallbackCount];
    if (!asked[which]) {
        faces[which] = face_of(kFallbacks[which].path, kFallbacks[which].byLanguage ? cjk_face_of_language() : 0);
        asked[which] = true;   // after the pointer: another thread at worst asks again
    }
    return faces[which];
}

// Characters that take no room and draw nothing: joiners, direction marks,
// variation selectors, the soft hyphen, the byte order mark.
bool is_invisible(std::uint32_t cp) {
    return cp == 0x00AD || cp == 0x034F || (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
           (cp >= 0x2060 && cp <= 0x2064) || (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF ||
           (cp >= 0xE0100 && cp <= 0xE01EF);
}

bool is_control(std::uint32_t cp) {
    return cp < 0x20 || (cp >= 0x7F && cp < 0xA0);
}

const Font::Glyph kNoGlyph = { nullptr, 0, 0, 0, 0, kNoGlyphAdvance };

enum : std::int8_t { kFromFont = -1, kNowhere = -2, kNothing = -3 };

// What is known of one code point in one Font.
struct Entry {
    std::uint32_t cp;
    std::int8_t source;                 // kFromFont, a fallback's number, kNowhere (a box), kNothing (no mark)
    int glyphIndex;
    int advance64;
    Font::Glyph glyphs[kPhases];
    bool rendered[kPhases];
    Entry* next;                        // in its bucket
};

struct FontData {
    Face* face;
    float scale;
    float emPixels;
    int lineHeight;
    int ascent;
    int capHeight;                      // of the box drawn for a missing glyph
    bool monospace;
    bool kerning;                       // the font has kern or GPOS tables
    Entry* direct[kDirect];
    Entry** buckets;                    // the code points from kDirect on
    int bucketCount;
    int entryCount;
    float fallbackScale[kFallbackCount];   // 0: not asked yet
    std::int16_t* kern;                 // ASCII pairs in 1/64 px, kUnknownKern until asked
};

// Renders glyph `index` of `info` into `glyph`, `phase` quarters of a pixel right.
void render_glyph(const stbtt_fontinfo* info, float scale, int index, int phase, Font::Glyph& glyph) {
    const float shift = static_cast<float>(phase) / kPhases;
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    stbtt_GetGlyphBitmapBoxSubpixel(info, index, scale, scale, shift, 0.0f, &x0, &y0, &x1, &y1);
    const int width = x1 - x0;
    const int height = y1 - y0;
    if (width <= 0 || height <= 0 || width > 512 || height > 512) {
        return;
    }
    auto* alpha = new (std::nothrow) std::uint8_t[static_cast<std::size_t>(width) * height];
    if (!alpha) {
        return;
    }
    std::memset(alpha, 0, static_cast<std::size_t>(width) * height);
    stbtt_MakeGlyphBitmapSubpixel(info, alpha, width, height, width, scale, scale, shift, 0.0f, index);
    glyph.alpha = alpha;
    glyph.width = width;
    glyph.height = height;
    glyph.xOffset = x0;
    glyph.yOffset = y0;
}

// The box that stands for a character no font has.
void render_box(int width, int height, Font::Glyph& glyph) {
    if (width < 3 || height < 3) {
        return;
    }
    auto* alpha = new (std::nothrow) std::uint8_t[static_cast<std::size_t>(width) * height];
    if (!alpha) {
        return;
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const bool edge = x == 0 || y == 0 || x == width - 1 || y == height - 1;
            alpha[y * width + x] = edge ? 150 : 0;
        }
    }
    glyph.alpha = alpha;
    glyph.width = width;
    glyph.height = height;
    glyph.xOffset = 1;
    glyph.yOffset = -height;
}

int box_width(const FontData* data) {
    const int width = static_cast<int>(data->emPixels * 0.5f + 0.5f);
    return width < 5 ? 5 : width;
}

const stbtt_fontinfo* info_of(const FontData* data, const Entry* entry) {
    if (entry->source == kFromFont) {
        return &data->face->info;
    }
    Face* face = entry->source >= 0 ? fallback_face(entry->source) : nullptr;
    return face ? &face->info : nullptr;
}

float scale_of(FontData* data, const Entry* entry) {
    if (entry->source == kFromFont) {
        return data->scale;
    }
    float& scale = data->fallbackScale[entry->source];
    if (scale == 0.0f) {
        scale = stbtt_ScaleForMappingEmToPixels(&fallback_face(entry->source)->info, data->emPixels);
    }
    return scale;
}

// Finds who draws `entry->cp` and how far it moves the pen.
void resolve(FontData* data, Entry* entry) {
    const std::uint32_t cp = entry->cp;
    entry->source = kNothing;
    entry->advance64 = 0;
    if (is_control(cp)) {
        entry->advance64 = kNoGlyphAdvance * 64;
        return;
    }
    if (is_invisible(cp)) {
        return;
    }
    int index = stbtt_FindGlyphIndex(&data->face->info, static_cast<int>(cp));
    if (index != 0) {
        entry->source = kFromFont;
    }
    for (int i = 0; index == 0 && i < kFallbackCount; ++i) {
        Face* face = fallback_face(i);
        if (face && face != data->face) {
            index = stbtt_FindGlyphIndex(&face->info, static_cast<int>(cp));
            if (index != 0) {
                entry->source = static_cast<std::int8_t>(i);
            }
        }
    }
    if (index == 0) {
        entry->source = kNowhere;
        entry->advance64 = (box_width(data) + 2) * 64;
        return;
    }
    entry->glyphIndex = index;
    int advance = 0;
    int bearing = 0;
    stbtt_GetGlyphHMetrics(info_of(data, entry), index, &advance, &bearing);
    float pixels = static_cast<float>(advance) * scale_of(data, entry);
    if (data->monospace) {
        pixels = std::floor(pixels + 0.5f);   // whole pixels, so columns hold
    }
    entry->advance64 = static_cast<int>(pixels * 64.0f + 0.5f);
    if (entry->advance64 < 0) {
        entry->advance64 = 0;
    }
}

std::uint32_t bucket_of(std::uint32_t cp, int count) {
    return (cp * 2654435761u) >> 8 & static_cast<std::uint32_t>(count - 1);
}

// The entry of `cp`, made when first asked; null only without memory.
Entry* entry_of(FontData* data, std::uint32_t cp) {
    Entry** slot = nullptr;
    if (cp < kDirect) {
        slot = &data->direct[cp];
        if (*slot) {
            return *slot;
        }
    } else {
        if (!data->buckets) {
            data->buckets = new (std::nothrow) Entry*[kFirstBuckets] {};
            if (!data->buckets) {
                return nullptr;
            }
            data->bucketCount = kFirstBuckets;
        }
        for (Entry* e = data->buckets[bucket_of(cp, data->bucketCount)]; e; e = e->next) {
            if (e->cp == cp) {
                return e;
            }
        }
        if (data->entryCount >= data->bucketCount * 2) {
            // Twice the buckets; the entries stay where they are.
            const int count = data->bucketCount * 2;
            Entry** grown = new (std::nothrow) Entry*[count] {};
            if (grown) {
                for (int b = 0; b < data->bucketCount; ++b) {
                    for (Entry* e = data->buckets[b]; e;) {
                        Entry* next = e->next;
                        Entry** to = &grown[bucket_of(e->cp, count)];
                        e->next = *to;
                        *to = e;
                        e = next;
                    }
                }
                delete[] data->buckets;
                data->buckets = grown;
                data->bucketCount = count;
            }
        }
        slot = &data->buckets[bucket_of(cp, data->bucketCount)];
    }
    Entry* entry = new (std::nothrow) Entry {};
    if (!entry) {
        return nullptr;
    }
    entry->cp = cp;
    resolve(data, entry);
    if (cp >= kDirect) {
        entry->next = *slot;
        ++data->entryCount;
    }
    *slot = entry;
    return entry;
}

void free_entry(Entry* entry) {
    for (int p = 0; p < kPhases; ++p) {
        delete[] entry->glyphs[p].alpha;
    }
    delete entry;
}

}  // namespace

struct Font::Data : FontData {};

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
    for (int i = 0; i < kDirect; ++i) {
        if (data_->direct[i]) {
            free_entry(data_->direct[i]);
        }
    }
    for (int b = 0; b < data_->bucketCount; ++b) {
        for (Entry* e = data_->buckets[b]; e;) {
            Entry* next = e->next;
            free_entry(e);
            e = next;
        }
    }
    delete[] data_->buckets;
    delete[] data_->kern;
    delete data_;   // the file stays: other fonts share it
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
    Face* face = face_of(path, 0);
    Data* data = face ? new (std::nothrow) Data {} : nullptr;
    if (!data) {
        return false;
    }
    data->face = face;
    const stbtt_fontinfo* info = &face->info;
    float scale = em ? stbtt_ScaleForMappingEmToPixels(info, fontSize) : stbtt_ScaleForPixelHeight(info, fontSize);
    // By pixel height: the x-height on a whole pixel (Inter 13: 7.06 -> 7).
    // By em (the design's sizes) the scale is the font's own, so text is as
    // wide as in Figma (the nudge made Inter 12 6.8% wider).
    int bx0 = 0;
    int by0 = 0;
    int bx1 = 0;
    int by1 = 0;
    if (!em && stbtt_GetCodepointBox(info, 'x', &bx0, &by0, &bx1, &by1) && by1 > 0) {
        const float xHeight = static_cast<float>(by1) * scale;
        const float snapped = std::floor(xHeight + 0.5f);
        if (snapped >= 1.0f) {
            scale *= snapped / xHeight;
        }
    }
    data->scale = scale;
    data->emPixels = scale / stbtt_ScaleForMappingEmToPixels(info, 1.0f);

    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
    stbtt_GetFontVMetrics(info, &ascent, &descent, &lineGap);
    data->ascent = static_cast<int>(ascent * scale + 0.999f);
    data->lineHeight = static_cast<int>((ascent - descent + lineGap) * scale + 0.999f);
    if (data->lineHeight <= 0) {
        data->lineHeight = static_cast<int>(fontSize) + 4;
    }
    data->capHeight = static_cast<int>(data->emPixels * 0.7f + 0.5f);
    if (stbtt_GetCodepointBox(info, 'H', &bx0, &by0, &bx1, &by1) && by1 > 0) {
        data->capHeight = static_cast<int>(static_cast<float>(by1) * scale + 0.5f);
    }

    int advanceI = 0;
    int advanceM = 0;
    int bearing = 0;
    stbtt_GetCodepointHMetrics(info, 'i', &advanceI, &bearing);
    stbtt_GetCodepointHMetrics(info, 'M', &advanceM, &bearing);
    data->monospace = advanceI == advanceM;
    data->kerning = !data->monospace && (info->kern != 0 || info->gpos != 0);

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
    const Entry* entry = data_ ? entry_of(data_, cp) : nullptr;
    return entry ? entry->advance64 : kNoGlyphAdvance * 64;
}

bool Font::has(std::uint32_t cp) const {
    const Entry* entry = data_ ? entry_of(data_, cp) : nullptr;
    return entry && entry->source != kNowhere && entry->source != kNothing;
}

int Font::kern64(std::uint32_t left, std::uint32_t right) const {
    if (!data_ || !data_->kerning || left < kFirstGlyph || left > kLastGlyph || right < kFirstGlyph ||
        right > kLastGlyph) {
        return 0;   // only ASCII pairs are kerned
    }
    const int a = static_cast<int>(left) - kFirstGlyph;
    const int b = static_cast<int>(right) - kFirstGlyph;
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
        const int units =
            stbtt_GetCodepointKernAdvance(&data_->face->info, static_cast<int>(left), static_cast<int>(right));
        const float value = static_cast<float>(units) * data_->scale * 64.0f;
        cached = static_cast<std::int16_t>(value < 0.0f ? value - 0.5f : value + 0.5f);
    }
    return cached;
}

const Font::Glyph& Font::glyph_at(std::uint32_t cp, int phase) const {
    Entry* entry = data_ ? entry_of(data_, cp) : nullptr;
    if (!entry) {
        return kNoGlyph;
    }
    if (phase < 0 || phase >= kPhases || data_->monospace || entry->source == kNowhere) {
        phase = 0;
    }
    Glyph& glyph = entry->glyphs[phase];
    if (!entry->rendered[phase]) {
        entry->rendered[phase] = true;
        glyph = { nullptr, 0, 0, 0, 0, 0 };
        if (entry->source == kNowhere) {
            render_box(box_width(data_), data_->capHeight, glyph);
        } else if (const stbtt_fontinfo* info = info_of(data_, entry)) {
            render_glyph(info, scale_of(data_, entry), entry->glyphIndex, phase, glyph);
        }
        glyph.advance = (entry->advance64 + 32) >> 6;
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

namespace {
#include "unicode_width.inc"

template <int N>
bool in_ranges(const unsigned (&ranges)[N][2], std::uint32_t cp) {
    int low = 0;
    int high = N - 1;
    while (low <= high) {
        const int mid = (low + high) / 2;
        if (ranges[mid][1] < cp) {
            low = mid + 1;
        } else if (ranges[mid][0] > cp) {
            high = mid - 1;
        } else {
            return true;
        }
    }
    return false;
}
}  // namespace

int char_cells(std::uint32_t cp) {
    if (cp < 0x300) {
        return 1;
    }
    if (in_ranges(kZeroWidth, cp)) {
        return 0;
    }
    return in_ranges(kWideWidth, cp) ? 2 : 1;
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
