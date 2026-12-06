#include <ui/theme.hpp>

#include <instantos/paths.h>
#include <stdlib.h>
#include <ui/app.hpp>

// The theme is read on first use, and again by reload_theme() (a window's
// ThemeChanged event): the compiled-in Zandex, then the system's file of the
// theme the user picked, then the user's overrides, each over the one before. Colours are kept as the text they were given
// ("ink@8", "accent/soft") until all three are in, then resolved, so an
// override of a palette colour reaches every token that names it.

namespace ui {

namespace {

constexpr char kBuiltin[] =
#include "theme_zandex.inc"
    ;

constexpr char kDefaultTheme[] = "Zandex";
constexpr char kUserFile[] = "/.config/theme.json";
constexpr std::size_t kMaxFile = 24 * 1024;

using ThemeJson = JsonOf<448, 16 * 1024>;

// ---- small string helpers (no libc beyond getenv) ---------------------------

bool equal(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

void copy(char* dst, std::size_t size, const char* src) {
    std::size_t i = 0;
    for (; src && src[i] && i + 1 < size; ++i) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

std::size_t length_of(const char* s) {
    std::size_t n = 0;
    while (s[n]) {
        ++n;
    }
    return n;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// ---- the variables ----------------------------------------------------------

// A colour variable: a palette colour or a token. `value` is what the
// latest file said, `fallback` what the compiled-in theme said (used when
// `value` does not resolve: a typo in a user's file costs one colour).
struct Entry {
    char name[40];
    char value[40];
    char fallback[40];
    Color color;
    std::uint8_t state;     // 0 not resolved, 1 resolving, 2 resolved, 3 failed
};

struct Metric {
    char name[28];
    int value;
};

struct TypeSpec {
    const char* name;
    char file[64];
    float size;
    Font font;
    bool tried;
};

constexpr int kMaxEntries = 224;
constexpr int kMaxMetrics = 48;

Entry gEntries[kMaxEntries];
int gEntryCount = 0;
Metric gMetrics[kMaxMetrics];
int gMetricCount = 0;
bool gBuiltinPass = false;
char gName[32] = "Zandex";
char gMode[16] = "light";
char gAccent[16] = "";   // the user's "accent" ("" the theme's first)

// The theme's "accents" (each file's, later ones replacing by id), with
// the text of their accent/primary in the mode, resolved by fill().
struct AccentSlot {
    ThemeAccent accent;
    char swatch[40];
};
constexpr int kMaxAccents = 16;
AccentSlot gAccents[kMaxAccents];
int gAccentCount = 0;

void record_accent(const char* id, const char* name, const char* swatch) {
    if (!id || !id[0] || length_of(id) >= sizeof(ThemeAccent::id)) {
        return;
    }
    AccentSlot* slot = nullptr;
    for (int i = 0; i < gAccentCount; ++i) {
        if (equal(gAccents[i].accent.id, id)) {
            slot = &gAccents[i];
        }
    }
    if (!slot) {
        if (gAccentCount == kMaxAccents) {
            return;
        }
        slot = &gAccents[gAccentCount++];
        *slot = {};
        copy(slot->accent.id, sizeof(slot->accent.id), id);
    }
    copy(slot->accent.name, sizeof(slot->accent.name), name && name[0] ? name : id);
    if (swatch) {
        copy(slot->swatch, sizeof(slot->swatch), swatch);
    }
}

struct TypeDefault {
    const char* file;
    float size;
};
constexpr TypeDefault kTypeDefaults[] = {
    { "Inter-Regular.ttf", 13.0f }, { "Inter-Medium.ttf", 13.0f }, { "Inter-SemiBold.ttf", 14.0f },
    { "Inter-SemiBold.ttf", 18.0f }, { "Inter-Regular.ttf", 12.0f }, { "Inter-Medium.ttf", 12.0f },
    { "Inter-SemiBold.ttf", 12.0f }, { "JetBrainsMono-Regular.ttf", 13.0f },
};

TypeSpec gType[] = {
    { "body", "Inter-Regular.ttf", 13.0f, {}, false },
    { "body-strong", "Inter-Medium.ttf", 13.0f, {}, false },
    { "title", "Inter-SemiBold.ttf", 14.0f, {}, false },
    { "heading", "Inter-SemiBold.ttf", 18.0f, {}, false },
    { "small", "Inter-Regular.ttf", 12.0f, {}, false },
    { "small-strong", "Inter-Medium.ttf", 12.0f, {}, false },
    { "label", "Inter-SemiBold.ttf", 12.0f, {}, false },
    { "mono", "JetBrainsMono-Regular.ttf", 13.0f, {}, false },
};
enum TypeIndex { kBody, kBodyStrong, kTitle, kHeading, kSmall, kSmallStrong, kLabel, kMono };

Entry* find_entry(const char* name) {
    for (int i = 0; i < gEntryCount; ++i) {
        if (equal(gEntries[i].name, name)) {
            return &gEntries[i];
        }
    }
    return nullptr;
}

void set_colour(const char* name, const char* value) {
    if (!name || !value || !name[0] || length_of(name) >= sizeof(Entry::name) ||
        length_of(value) >= sizeof(Entry::value)) {
        return;
    }
    Entry* entry = find_entry(name);
    if (!entry) {
        if (gEntryCount == kMaxEntries) {
            return;
        }
        entry = &gEntries[gEntryCount++];
        copy(entry->name, sizeof(entry->name), name);
        entry->fallback[0] = '\0';
    }
    copy(entry->value, sizeof(entry->value), value);
    entry->state = 0;   // resolved again (a reload reuses the slots)
    if (gBuiltinPass) {
        copy(entry->fallback, sizeof(entry->fallback), value);
    }
}

void set_metric(const char* name, int value) {
    if (!name || length_of(name) >= sizeof(Metric::name)) {
        return;
    }
    for (int i = 0; i < gMetricCount; ++i) {
        if (equal(gMetrics[i].name, name)) {
            gMetrics[i].value = value;
            return;
        }
    }
    if (gMetricCount < kMaxMetrics) {
        copy(gMetrics[gMetricCount].name, sizeof(Metric::name), name);
        gMetrics[gMetricCount++].value = value;
    }
}

int get_metric(const char* name, int fallback) {
    for (int i = 0; i < gMetricCount; ++i) {
        if (equal(gMetrics[i].name, name)) {
            return gMetrics[i].value;
        }
    }
    return fallback;
}

bool resolve(Entry& entry);

// "#rrggbb", "#rrggbbaa" or a name, then optionally "@NN" (percent).
bool parse_colour(const char* text, Color& out) {
    char base[40];
    int percent = 100;
    std::size_t i = 0;
    for (; text[i] && text[i] != '@' && i + 1 < sizeof(base); ++i) {
        base[i] = text[i];
    }
    base[i] = '\0';
    while (i > 0 && base[i - 1] == ' ') {
        base[--i] = '\0';
    }
    const char* at = text;
    while (*at && *at != '@') {
        ++at;
    }
    if (*at == '@') {
        percent = 0;
        int digits = 0;
        for (++at; *at >= '0' && *at <= '9'; ++at, ++digits) {
            percent = percent * 10 + (*at - '0');
        }
        if (digits == 0 || percent > 100 || *at) {
            return false;
        }
    }
    Color colour;
    if (base[0] == '#') {
        const std::size_t n = length_of(base) - 1;
        if (n != 6 && n != 8) {
            return false;
        }
        std::uint32_t v = 0;
        for (std::size_t k = 1; k <= n; ++k) {
            const int d = hex_digit(base[k]);
            if (d < 0) {
                return false;
            }
            v = v << 4 | static_cast<std::uint32_t>(d);
        }
        colour = n == 6 ? rgb(v) : rgba(v >> 8, static_cast<std::uint8_t>(v & 0xFF));
    } else {
        Entry* named = find_entry(base);
        if (!named || !resolve(*named)) {
            return false;
        }
        colour = named->color;
    }
    colour.a = static_cast<std::uint8_t>((colour.a * percent + 50) / 100);
    out = colour;
    return true;
}

bool resolve(Entry& entry) {
    if (entry.state == 2) {
        return true;
    }
    if (entry.state == 1 || entry.state == 3) {
        return false;   // a cycle, or known bad
    }
    entry.state = 1;
    Color colour;
    bool ok = parse_colour(entry.value, colour);
    if (!ok && entry.fallback[0] && !equal(entry.fallback, entry.value)) {
        ok = parse_colour(entry.fallback, colour);
    }
    entry.state = ok ? 2 : 3;
    if (ok) {
        entry.color = colour;
    }
    return ok;
}

// One file's "palette", "tokens", "modes"[mode], "geometry" and "type".
void apply(const JsonReader& json) {
    const int root = json.root();
    if (json.type(root) != JsonReader::Type::Object) {
        return;
    }
    auto colours = [&](int object) {
        for (int m = json.first(object); m >= 0; m = json.next(m)) {
            set_colour(json.key(m), json.string(m));
        }
    };
    colours(json.member(root, "palette"));
    colours(json.member(root, "tokens"));
    colours(json.member(json.member(root, "modes"), gMode));

    // The accents on offer, then the chosen one's tokens in this mode.
    const int accents = json.member(root, "accents");
    for (int m = json.first(accents); m >= 0; m = json.next(m)) {
        record_accent(json.key(m), json.string(json.member(m, "name")),
                      json.string(json.member(json.member(m, gMode), "accent/primary")));
    }
    if (gAccent[0]) {
        colours(json.member(json.member(accents, gAccent), gMode));
    }

    const int geometry = json.member(root, "geometry");
    for (int m = json.first(geometry); m >= 0; m = json.next(m)) {
        if (json.type(m) == JsonReader::Type::Number) {
            set_metric(json.key(m), static_cast<int>(json.number(m)));
        }
    }

    const int type = json.member(root, "type");
    for (TypeSpec& spec : gType) {
        const int entry = json.member(type, spec.name);
        if (const char* file = json.string(json.member(entry, "file"))) {
            copy(spec.file, sizeof(spec.file), file);
        }
        const double size = json.number(json.member(entry, "size"));
        if (size >= 4.0 && size <= 96.0) {
            spec.size = static_cast<float>(size);
        }
    }
}

// Reads and applies a theme file; false when it is missing or not JSON.
bool apply_file(const char* path, ThemeJson& json, char* text) {
    const long length = read_small_file(path, text, kMaxFile);
    if (length <= 0 || !json.parse(text, static_cast<std::size_t>(length))) {
        return false;
    }
    apply(json);
    return true;
}

Color resolved(const char* name) {
    Entry* entry = find_entry(name);
    if (entry && resolve(*entry)) {
        return entry->color;
    }
    return rgb(0xff00ff);   // a token the compiled-in theme lacks: visible on purpose
}

void fill(Theme& t) {
    struct Field {
        Color Theme::*member;
        const char* token;
    };
    static constexpr Field kFields[] = {
        { &Theme::canvas, "bg/canvas" },
        { &Theme::window, "window" },
        { &Theme::subtle, "bg/subtle" },
        { &Theme::panel, "panel" },
        { &Theme::field, "field" },
        { &Theme::divider, "divider" },
        { &Theme::border, "border/default" },
        { &Theme::borderControl, "border/control" },
        { &Theme::text, "text/primary" },
        { &Theme::textDim, "text/secondary" },
        { &Theme::textDisabled, "text/disabled" },
        { &Theme::textUnfocused, "text/unfocused" },
        { &Theme::accent, "accent/primary" },
        { &Theme::accentHover, "accent/hover" },
        { &Theme::accentPressed, "accent/pressed" },
        { &Theme::accentSoft, "accent/soft" },
        { &Theme::accentText, "accent/on-primary" },
        { &Theme::success, "status/success" },
        { &Theme::successSoft, "status/success-bg" },
        { &Theme::warning, "status/warning" },
        { &Theme::warningSoft, "status/warning-bg" },
        { &Theme::danger, "status/danger" },
        { &Theme::dangerSoft, "status/danger-bg" },
        { &Theme::info, "status/info" },
        { &Theme::infoSoft, "status/info-bg" },
        { &Theme::controlHover, "control/hover" },
        { &Theme::controlPressed, "control/pressed" },
        { &Theme::selection, "selection" },
        { &Theme::selectionText, "selection/text" },
        { &Theme::selectionMarker, "selection/marker" },
        { &Theme::focus, "focus" },
        { &Theme::thumb, "scrollbar/thumb" },
        { &Theme::thumbHover, "scrollbar/thumb-hover" },
        { &Theme::tooltip, "tooltip/bg" },
        { &Theme::tooltipText, "tooltip/text" },
        { &Theme::scrim, "scrim" },
        { &Theme::shadow, "shadow" },
        { &Theme::kindFolder, "kind/folder" },
        { &Theme::kindProgram, "kind/program" },
        { &Theme::kindFile, "kind/file" },
        { &Theme::lineHighlight, "editor/line" },
        { &Theme::lineNumber, "editor/line-number" },
        { &Theme::lineNumberCurrent, "editor/line-number-current" },
        { &Theme::findMatch, "editor/find" },
        { &Theme::syntaxKeyword, "syntax/keyword" },
        { &Theme::syntaxType, "syntax/type" },
        { &Theme::syntaxString, "syntax/string" },
        { &Theme::syntaxNumber, "syntax/number" },
        { &Theme::syntaxComment, "syntax/comment" },
        { &Theme::syntaxPreproc, "syntax/preproc" },
        { &Theme::syntaxFunction, "syntax/function" },
        { &Theme::windowBorder, "window/border" },
        { &Theme::closeHover, "window/close-hover" },
        { &Theme::closeGlyph, "window/close-glyph" },
        { &Theme::appMark, "window/app-mark" },
        { &Theme::appMarkGlyph, "window/app-mark-glyph" },
        { &Theme::taskbar, "taskbar/bg" },
        { &Theme::taskbarBorder, "taskbar/border" },
        { &Theme::tileActive, "taskbar/tile-active" },
        { &Theme::tileHover, "taskbar/tile-hover" },
        { &Theme::running, "taskbar/running" },
        { &Theme::startButton, "start/bg" },
        { &Theme::startMark, "start/mark" },
        { &Theme::wallpaperTop, "wallpaper/top" },
        { &Theme::wallpaperMiddle, "wallpaper/middle" },
        { &Theme::wallpaperBottom, "wallpaper/bottom" },
        { &Theme::wallpaperArc, "wallpaper/arc" },
        { &Theme::wallpaperFold, "wallpaper/fold" },
    };
    for (const Field& field : kFields) {
        t.*(field.member) = resolved(field.token);
    }

    struct Size {
        int Theme::*member;
        const char* name;
        int fallback;
    };
    static constexpr Size kSizes[] = {
        { &Theme::padding, "space/2", 8 },
        { &Theme::spacing, "space/2", 8 },
        { &Theme::gap, "space/4", 16 },
        { &Theme::rowRadius, "radius/row", 6 },
        { &Theme::radius, "radius/control", 8 },
        { &Theme::tileRadius, "radius/tile", 10 },
        { &Theme::cardRadius, "radius/card", 12 },
        { &Theme::taskbarRadius, "radius/taskbar", 14 },
        { &Theme::windowRadius, "radius/window", 16 },
        { &Theme::controlHeight, "size/compact", 32 },
        { &Theme::controlHeightLarge, "size/control", 40 },
        { &Theme::touchHeight, "size/touch", 48 },
        { &Theme::rowHeight, "size/row", 32 },
        { &Theme::titleBarHeight, "size/title-bar", 40 },
        { &Theme::toolbarHeight, "size/toolbar", 48 },
        { &Theme::statusHeight, "size/status", 28 },
        { &Theme::sidebarWidth, "size/sidebar", 208 },
        { &Theme::scrollBarWidth, "size/scrollbar", 10 },
        { &Theme::checkSize, "size/check", 20 },
        { &Theme::iconSize, "size/icon", 16 },
    };
    for (const Size& size : kSizes) {
        t.*(size.member) = get_metric(size.name, size.fallback);
    }
    t.dark = equal(gMode, "dark");
    for (int i = 0; i < gAccentCount; ++i) {
        Color swatch = t.accent;
        if (!gAccents[i].swatch[0] || !parse_colour(gAccents[i].swatch, swatch)) {
            swatch = t.accent;
        }
        gAccents[i].accent.swatch = swatch;
    }
}

Theme gTheme = {};
std::uint32_t gGeneration = 0;

// Back to nothing read: the variables, the name and mode, the type's files
// and sizes (a font whose file or size then differs is loaded again).
void clear() {
    for (int i = 0; i < gEntryCount; ++i) {
        gEntries[i] = {};
    }
    gEntryCount = 0;
    gMetricCount = 0;
    copy(gName, sizeof(gName), kDefaultTheme);
    copy(gMode, sizeof(gMode), "light");
    gAccent[0] = '\0';
    gAccentCount = 0;
    for (std::size_t i = 0; i < sizeof(gType) / sizeof(gType[0]); ++i) {
        copy(gType[i].file, sizeof(gType[i].file), kTypeDefaults[i].file);
        gType[i].size = kTypeDefaults[i].size;
    }
}

void load(const char* home) {
    ThemeJson* json = new ThemeJson;
    char* text = new char[kMaxFile];

    char oldFiles[sizeof(gType) / sizeof(gType[0])][64];
    float oldSizes[sizeof(gType) / sizeof(gType[0])];
    for (std::size_t i = 0; i < sizeof(gType) / sizeof(gType[0]); ++i) {
        copy(oldFiles[i], sizeof(oldFiles[i]), gType[i].file);
        oldSizes[i] = gType[i].size;
    }
    clear();

    // The user's choice first: it names the theme and the mode.
    char userPath[256];
    if (!home || home[0] != '/') {
        home = getenv("HOME");
    }
    copy(userPath, sizeof(userPath), home && home[0] ? home : "/root");
    const std::size_t used = length_of(userPath);
    copy(userPath + used, sizeof(userPath) - used, kUserFile);
    bool haveUser = false;
    const long userLength = read_small_file(userPath, text, kMaxFile);
    if (userLength > 0 && json->parse(text, static_cast<std::size_t>(userLength))) {
        haveUser = true;
        const int root = json->root();
        if (const char* name = json->string(json->member(root, "theme"))) {
            copy(gName, sizeof(gName), name);
        }
        if (const char* mode = json->string(json->member(root, "mode"))) {
            copy(gMode, sizeof(gMode), mode);
        }
        if (const char* accent = json->string(json->member(root, "accent"))) {
            copy(gAccent, sizeof(gAccent), accent);
        }
    }

    // The compiled-in Zandex, in the user's mode (light when it has no such mode).
    ThemeJson* builtin = new ThemeJson;
    if (builtin->parse(kBuiltin, sizeof(kBuiltin) - 1)) {
        if (builtin->member(builtin->member(builtin->root(), "modes"), gMode) < 0) {
            copy(gMode, sizeof(gMode), "light");
        }
        gBuiltinPass = true;
        apply(*builtin);
        gBuiltinPass = false;
    }
    delete builtin;

    char path[128];
    copy(path, sizeof(path), INSTANTOS_THEMES_DIR);
    const std::size_t dir = length_of(path);
    copy(path + dir, sizeof(path) - dir, gName);
    const std::size_t named = length_of(path);
    copy(path + named, sizeof(path) - named, ".json");
    if (!apply_file(path, *json, text) && !equal(gName, kDefaultTheme)) {
        copy(gName, sizeof(gName), kDefaultTheme);   // its file is gone: Zandex
    }

    if (haveUser) {
        apply_file(userPath, *json, text);
    }
    delete[] text;
    delete json;

    for (std::size_t i = 0; i < sizeof(gType) / sizeof(gType[0]); ++i) {
        if (!equal(oldFiles[i], gType[i].file) || oldSizes[i] != gType[i].size) {
            gType[i].tried = false;
        }
    }
    fill(gTheme);
    ++gGeneration;
}

// A font of the "type" section, loaded on first use; Font::ui() when its
// file is missing, so text still shows.
const Font& typeface(TypeIndex index) {
    TypeSpec& spec = gType[index];
    if (!spec.tried) {
        spec.tried = true;
        char path[128];
        copy(path, sizeof(path), INSTANTOS_FONTS_DIR);
        const std::size_t dir = length_of(path);
        copy(path + dir, sizeof(path) - dir, spec.file);
        spec.font.load_em(path, spec.size);
    }
    return spec.font.valid() ? spec.font : Font::ui();
}

}  // namespace

const Theme& theme() {
    if (gGeneration == 0) {
        load(nullptr);
    }
    return gTheme;
}

bool reload_theme(const char* home) {
    if (gGeneration == 0) {
        load(home);
        return true;
    }
    char name[sizeof(gName)];
    char mode[sizeof(gMode)];
    char accent[sizeof(gAccent)];
    copy(name, sizeof(name), gName);
    copy(mode, sizeof(mode), gMode);
    copy(accent, sizeof(accent), gAccent);
    const Theme before = gTheme;
    load(home);
    return !equal(name, gName) || !equal(mode, gMode) || !equal(accent, gAccent) ||
           __builtin_memcmp(&before, &gTheme, sizeof(Theme)) != 0;
}

std::uint32_t theme_generation() {
    if (gGeneration == 0) {
        load(nullptr);
    }
    return gGeneration;
}

Color Theme::color(const char* name, Color fallback) const {
    Entry* entry = find_entry(name);
    return entry && resolve(*entry) ? entry->color : fallback;
}

int Theme::metric(const char* name, int fallback) const {
    return get_metric(name, fallback);
}

const char* Theme::name() const {
    return gName;
}

const char* Theme::mode() const {
    return gMode;
}

int Theme::accent_count() const {
    return gAccentCount;
}

const ThemeAccent* Theme::accent_at(int index) const {
    return index >= 0 && index < gAccentCount ? &gAccents[index].accent : nullptr;
}

const char* Theme::accent_id() const {
    for (int i = 0; i < gAccentCount; ++i) {
        if (equal(gAccents[i].accent.id, gAccent)) {
            return gAccent;
        }
    }
    return gAccentCount > 0 ? gAccents[0].accent.id : "";
}

const Font& Theme::font() const { return typeface(kBody); }
const Font& Theme::fontMedium() const { return typeface(kBodyStrong); }
const Font& Theme::fontTitle() const { return typeface(kTitle); }
const Font& Theme::fontHeading() const { return typeface(kHeading); }
const Font& Theme::fontSmall() const { return typeface(kSmall); }
const Font& Theme::fontSmallMedium() const { return typeface(kSmallStrong); }
const Font& Theme::fontLabel() const { return typeface(kLabel); }
const Font& Theme::fontMono() const { return typeface(kMono); }

}
