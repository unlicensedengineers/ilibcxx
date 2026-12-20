#pragma once

// App bundles (plans/layout.md): an app is a folder, /Apps/<Name>/ (or
// ~/Apps/<Name>/), holding
//
//   app.json      what it is (below)
//   NAME.app      the program (an ELF) that "launch" names
//   NAME.svg      its icon, a white line icon the desktop tints
//   stuff/        anything else of its own (Ladybird's whole tree)
//
// app.json is JSON with comments (JSONC: // and /* */, trailing commas):
//
//   {
//       "name": "Ladybird",
//       "description": { "default": "A web browser", "fr-FR": "Un navigateur web" },
//       "launch": "ladybird.app",      // relative to app.json's folder
//       "icon": "ladybird.svg",        // optional
//       "keywords": ["browser", "internet"],   // optional: what search finds it by
//       "extra": { "window": "Ladybird",       // the title of its windows
//                  "note": "GPU demo" }        // optional: a few words beside its name
//   }
//
// "description" may also be a plain string. Here for native apps and the
// mlibc compositor alike (no allocation, no libc beyond getenv).

#include <cstddef.hpp>
#include <cstdint.hpp>

namespace ui {

// A small JSONC reader: parses a document into a fixed tree of values that
// are addressed by index (-1: none). Strict JSON plus comments and trailing
// commas; a comma missing between two members on separate lines is accepted
// too, but noted in warning(). Anything else fails with error() saying
// where ("line 4, column 9: expected ':' after the key"). The tree lives in
// storage the user picks: Json holds 160 values, JsonOf<N, P> N values and
// P bytes of strings (keys and texts).
class JsonReader {
public:
    enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

    bool parse(const char* text, std::size_t length);
    const char* error() const { return error_; }
    const char* warning() const { return warning_; }

    int root() const { return count_ > 0 ? 0 : -1; }
    Type type(int value) const { return value >= 0 && value < count_ ? nodes_[value].type : Type::Null; }
    // The member `key` of an object (the last one when repeated), or -1.
    int member(int object, const char* key) const;
    // Children of an array or object in order, and an object member's key.
    int first(int value) const { return value >= 0 && value < count_ ? nodes_[value].first : -1; }
    int next(int value) const { return value >= 0 && value < count_ ? nodes_[value].next : -1; }
    const char* key(int value) const;
    // The string's text (UTF-8, unescaped), or nullptr when not a string.
    const char* string(int value) const;
    double number(int value) const { return type(value) == Type::Number ? nodes_[value].number : 0.0; }
    bool boolean(int value) const { return type(value) == Type::Bool && nodes_[value].flag; }

protected:
    struct Node {
        Type type;
        bool flag;
        int key;      // pool offset of an object member's key, or -1
        int text;     // pool offset of a string's text
        double number;
        int first;
        int last;
        int next;
    };
    JsonReader(Node* nodes, int maxNodes, char* pool, int poolSize)
        : nodes_(nodes), maxNodes_(maxNodes), pool_(pool), poolSize_(poolSize) {}

private:
    int parse_value(int depth);
    void append_child(int parent, int child);
    bool parse_string(int* offset);
    void skip_space();
    bool fail(const char* what);
    int new_node(Type type);

    Node* nodes_;
    int maxNodes_;
    int count_ = 0;
    char* pool_;
    int poolSize_;
    int poolUsed_ = 0;
    const char* text_ = nullptr;
    std::size_t length_ = 0;
    std::size_t at_ = 0;
    char error_[112] = {};
    char warning_[112] = {};
};

template <int Nodes, int PoolBytes>
class JsonOf : public JsonReader {
public:
    JsonOf() : JsonReader(storage_, Nodes, pool_, PoolBytes) {}
    JsonOf(const JsonOf&) = delete;
    JsonOf& operator=(const JsonOf&) = delete;

private:
    Node storage_[Nodes];
    char pool_[PoolBytes];
};

using Json = JsonOf<160, 6144>;

struct AppManifest {
    char dir[256] = {};          // the bundle's folder
    char name[64] = {};
    char description[192] = {};  // in the locale asked for
    char launch[256] = {};       // absolute
    char icon[256] = {};         // absolute; empty when it names none
    char window[64] = {};        // extra.window, else the name
    char keywords[160] = {};     // "keywords", lower case, separated by spaces
    char note[48] = {};          // extra.note: shown beside the name in the start menu's lists
    char error[160] = {};        // why load() failed, or what it let through

    // Reads `bundleDir`/app.json; the description in `locale` ("fr-FR"; then
    // its language, then "default"), the user's (user_locale) when null.
    bool load(const char* bundleDir, const char* locale = nullptr);
};

// The bundle `name` in /Apps, else in ~/Apps.
bool find_app(const char* name, AppManifest& out, const char* locale = nullptr);
// The home folder whose Apps find_app searches, in place of $HOME (the
// compositor runs as root and sets the signed-in account's); null: $HOME.
void set_apps_home(const char* home);
// Whether `path` is a bundle folder (holds an app.json).
bool is_bundle(const char* path);
// The whole of a small file into `buffer`, NUL-terminated (at most
// capacity - 1 bytes); its length, or -1 when it cannot be read.
long read_small_file(const char* path, char* buffer, std::size_t capacity);
// LANG as a locale name ("fr_FR.UTF-8" -> "fr-FR"), or nullptr.
const char* user_locale();

}  // namespace ui
