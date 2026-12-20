#include <ui/app.hpp>

#include <fcntl.h>
#include <stdlib.h>
#include <syscall.hpp>

namespace ui {

namespace {

constexpr std::uint64_t kFail = static_cast<std::uint64_t>(-1);
constexpr int kMaxDepth = 32;
constexpr std::size_t kMaxManifest = 16 * 1024;

std::size_t length_of(const char* s) {
    std::size_t n = 0;
    while (s && s[n] != '\0') {
        ++n;
    }
    return n;
}

// Appends `text` to the string in `out` (capacity bytes); false when cut.
bool append(char* out, std::size_t capacity, const char* text) {
    std::size_t n = length_of(out);
    std::size_t i = 0;
    while (text && text[i] != '\0' && n + 1 < capacity) {
        out[n++] = text[i++];
    }
    out[n] = '\0';
    return !text || text[i] == '\0';
}

void append_int(char* out, std::size_t capacity, int value) {
    char digits[16];
    int count = 0;
    unsigned v = value < 0 ? 0U : static_cast<unsigned>(value);
    do {
        digits[count++] = static_cast<char>('0' + v % 10);
        v /= 10;
    } while (v > 0 && count < 15);
    char text[16];
    for (int i = 0; i < count; ++i) {
        text[i] = digits[count - 1 - i];
    }
    text[count] = '\0';
    append(out, capacity, text);
}

void copy(char* out, std::size_t capacity, const char* text) {
    out[0] = '\0';
    append(out, capacity, text);
}

bool equal(const char* a, const char* b) {
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// Locale names compare without case, '_' as '-': "fr_fr" is "fr-FR".
bool same_locale(const char* a, const char* b, bool languageOnly) {
    for (;; ++a, ++b) {
        const bool endA = *a == '\0' || (languageOnly && (*a == '-' || *a == '_'));
        const bool endB = *b == '\0' || (languageOnly && (*b == '-' || *b == '_'));
        if (endA || endB) {
            return endA && endB;
        }
        const char x = *a == '_' ? '-' : lower(*a);
        const char y = *b == '_' ? '-' : lower(*b);
        if (x != y) {
            return false;
        }
    }
}

}  // namespace

long read_small_file(const char* path, char* buffer, std::size_t capacity) {
    std::Stat stat = {};
    if (std::stat(path, &stat) == kFail) {
        return -1;
    }
    const std::Handle file = std::open(path, O_RDONLY);
    if (file == static_cast<std::Handle>(kFail)) {
        return -1;
    }
    std::size_t total = 0;
    while (total + 1 < capacity) {
        const std::uint64_t got = std::read(file, buffer + total, capacity - 1 - total);
        if (got == kFail || got == 0) {
            break;
        }
        total += static_cast<std::size_t>(got);
    }
    std::close(file);
    buffer[total] = '\0';
    return static_cast<long>(total);
}


// ---- Json ---------------------------------------------------------------------

int JsonReader::new_node(Type type) {
    if (count_ >= maxNodes_) {
        fail("too many values");
        return -1;
    }
    nodes_[count_] = { type, false, -1, -1, 0.0, -1, -1, -1 };
    return count_++;
}

void JsonReader::append_child(int parent, int child) {
    Node& p = nodes_[parent];
    if (p.first < 0) {
        p.first = child;
    } else {
        nodes_[p.last].next = child;
    }
    p.last = child;
}

bool JsonReader::fail(const char* what) {
    if (error_[0] != '\0') {
        return false;
    }
    int line = 1;
    int column = 1;
    for (std::size_t i = 0; i < at_ && i < length_; ++i) {
        if (text_[i] == '\n') {
            ++line;
            column = 1;
        } else {
            ++column;
        }
    }
    copy(error_, sizeof(error_), "line ");
    append_int(error_, sizeof(error_), line);
    append(error_, sizeof(error_), ", column ");
    append_int(error_, sizeof(error_), column);
    append(error_, sizeof(error_), ": ");
    append(error_, sizeof(error_), what);
    return false;
}

void JsonReader::skip_space() {
    while (at_ < length_) {
        const char c = text_[at_];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            ++at_;
        } else if (c == '/' && at_ + 1 < length_ && text_[at_ + 1] == '/') {
            while (at_ < length_ && text_[at_] != '\n') {
                ++at_;
            }
        } else if (c == '/' && at_ + 1 < length_ && text_[at_ + 1] == '*') {
            const std::size_t start = at_;
            at_ += 2;
            while (at_ + 1 < length_ && !(text_[at_] == '*' && text_[at_ + 1] == '/')) {
                ++at_;
            }
            if (at_ + 1 >= length_) {
                at_ = start;
                fail("a /* comment is not closed");
                at_ = length_;
                return;
            }
            at_ += 2;
        } else {
            return;
        }
    }
}

bool JsonReader::parse_string(int* offset) {
    ++at_;   // the opening quote
    *offset = poolUsed_;
    auto put = [this](char c) {
        if (poolUsed_ + 1 >= poolSize_) {
            return false;
        }
        pool_[poolUsed_++] = c;
        return true;
    };
    auto put_code = [&](std::uint32_t code) {
        bool ok = true;
        if (code < 0x80) {
            ok = put(static_cast<char>(code));
        } else if (code < 0x800) {
            ok = put(static_cast<char>(0xC0 | (code >> 6))) && put(static_cast<char>(0x80 | (code & 0x3F)));
        } else if (code < 0x10000) {
            ok = put(static_cast<char>(0xE0 | (code >> 12))) && put(static_cast<char>(0x80 | ((code >> 6) & 0x3F))) &&
                 put(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            ok = put(static_cast<char>(0xF0 | (code >> 18))) && put(static_cast<char>(0x80 | ((code >> 12) & 0x3F))) &&
                 put(static_cast<char>(0x80 | ((code >> 6) & 0x3F))) && put(static_cast<char>(0x80 | (code & 0x3F)));
        }
        return ok;
    };
    auto hex4 = [this](std::uint32_t* out) {
        if (at_ + 4 > length_) {
            return false;
        }
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[at_ + i];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return false;
        }
        at_ += 4;
        *out = v;
        return true;
    };
    while (at_ < length_) {
        const char c = text_[at_];
        if (c == '"') {
            ++at_;
            if (!put('\0')) {
                return fail("the file is too large");
            }
            return true;
        }
        if (static_cast<unsigned char>(c) < 0x20) {
            return fail(c == '\n' ? "a string runs past the end of its line (a '\"' is missing)"
                                  : "a control character in a string");
        }
        if (c != '\\') {
            if (!put(c)) {
                return fail("the file is too large");
            }
            ++at_;
            continue;
        }
        if (at_ + 1 >= length_) {
            break;
        }
        const char e = text_[at_ + 1];
        at_ += 2;
        char plain = 0;
        switch (e) {
        case '"': plain = '"'; break;
        case '\\': plain = '\\'; break;
        case '/': plain = '/'; break;
        case 'b': plain = '\b'; break;
        case 'f': plain = '\f'; break;
        case 'n': plain = '\n'; break;
        case 'r': plain = '\r'; break;
        case 't': plain = '\t'; break;
        case 'u': {
            std::uint32_t code = 0;
            if (!hex4(&code)) {
                return fail("\\u needs four hex digits");
            }
            if (code >= 0xD800 && code < 0xDC00 && at_ + 1 < length_ && text_[at_] == '\\' && text_[at_ + 1] == 'u') {
                at_ += 2;
                std::uint32_t low = 0;
                if (!hex4(&low) || low < 0xDC00 || low >= 0xE000) {
                    return fail("a \\u surrogate pair is broken");
                }
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            }
            if (!put_code(code)) {
                return fail("the file is too large");
            }
            continue;
        }
        default:
            at_ -= 2;
            return fail("an unknown escape in a string (a \\ goes before \" \\ / b f n r t or u)");
        }
        if (!put(plain)) {
            return fail("the file is too large");
        }
    }
    return fail("a string is not closed (a '\"' is missing)");
}

int JsonReader::parse_value(int depth) {
    if (depth > kMaxDepth) {
        fail("nested too deeply");
        return -1;
    }
    skip_space();
    if (error_[0] != '\0') {
        return -1;
    }
    if (at_ >= length_) {
        fail("expected a value, found the end of the file");
        return -1;
    }
    const char c = text_[at_];
    if (c == '{' || c == '[') {
        const bool object = c == '{';
        const char close = object ? '}' : ']';
        const int node = new_node(object ? Type::Object : Type::Array);
        if (node < 0) {
            return -1;
        }
        ++at_;
        bool needComma = false;
        std::size_t lastEnd = at_;
        for (;;) {
            skip_space();
            if (error_[0] != '\0') {
                return -1;
            }
            if (at_ >= length_) {
                fail(object ? "the object is not closed (a '}' is missing)" : "the array is not closed (a ']' is missing)");
                return -1;
            }
            const char d = text_[at_];
            if (d == close) {
                ++at_;
                return node;
            }
            if (needComma) {
                if (d == ',') {
                    ++at_;
                    needComma = false;
                    continue;
                }
                bool newline = false;
                for (std::size_t i = lastEnd; i < at_; ++i) {
                    newline = newline || text_[i] == '\n';
                }
                if (!newline || (object && d != '"')) {
                    fail(object ? "expected ',' or '}'" : "expected ',' or ']'");
                    return -1;
                }
                // Lenient: the line before has no comma at its end.
                if (warning_[0] == '\0') {
                    const std::size_t here = at_;
                    at_ = lastEnd;
                    fail("a ',' is missing at the end of this line");
                    copy(warning_, sizeof(warning_), error_);
                    error_[0] = '\0';
                    at_ = here;
                }
            } else if (d == ',') {
                fail(object ? "expected a member, not ','" : "expected a value, not ','");
                return -1;
            }
            int key = -1;
            if (object) {
                if (d != '"') {
                    fail(d == '\'' ? "keys take double quotes" : "expected a key in double quotes");
                    return -1;
                }
                if (!parse_string(&key)) {
                    return -1;
                }
                skip_space();
                if (error_[0] != '\0') {
                    return -1;
                }
                if (at_ >= length_ || text_[at_] != ':') {
                    fail("expected ':' after the key");
                    return -1;
                }
                ++at_;
            }
            const int child = parse_value(depth + 1);
            if (child < 0) {
                return -1;
            }
            nodes_[child].key = key;
            append_child(node, child);
            needComma = true;
            lastEnd = at_;
        }
    }
    if (c == '"') {
        const int node = new_node(Type::String);
        if (node < 0) {
            return -1;
        }
        int text = -1;
        if (!parse_string(&text)) {
            return -1;
        }
        nodes_[node].text = text;
        return node;
    }
    auto word = [this](const char* w) {
        const std::size_t n = length_of(w);
        if (at_ + n > length_) {
            return false;
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (text_[at_ + i] != w[i]) {
                return false;
            }
        }
        at_ += n;
        return true;
    };
    if (word("true") || word("false")) {
        const int node = new_node(Type::Bool);
        if (node >= 0) {
            nodes_[node].flag = text_[at_ - 1] == 'e' && text_[at_ - 2] == 'u';
        }
        return node;
    }
    if (word("null")) {
        return new_node(Type::Null);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        const std::size_t start = at_;
        bool negative = false;
        if (text_[at_] == '-') {
            negative = true;
            ++at_;
        }
        auto digit = [this] { return at_ < length_ && text_[at_] >= '0' && text_[at_] <= '9'; };
        if (!digit()) {
            at_ = start;
            fail("a malformed number");
            return -1;
        }
        double value = 0.0;
        while (digit()) {
            value = value * 10.0 + (text_[at_++] - '0');
        }
        if (at_ < length_ && text_[at_] == '.') {
            ++at_;
            if (!digit()) {
                at_ = start;
                fail("a malformed number");
                return -1;
            }
            double scale = 0.1;
            while (digit()) {
                value += (text_[at_++] - '0') * scale;
                scale *= 0.1;
            }
        }
        if (at_ < length_ && (text_[at_] == 'e' || text_[at_] == 'E')) {
            ++at_;
            bool down = false;
            if (at_ < length_ && (text_[at_] == '+' || text_[at_] == '-')) {
                down = text_[at_++] == '-';
            }
            if (!digit()) {
                at_ = start;
                fail("a malformed number");
                return -1;
            }
            int exponent = 0;
            while (digit()) {
                exponent = exponent < 1000 ? exponent * 10 + (text_[at_] - '0') : exponent;
                ++at_;
            }
            for (int i = 0; i < exponent; ++i) {
                value = down ? value / 10.0 : value * 10.0;
            }
        }
        const int node = new_node(Type::Number);
        if (node >= 0) {
            nodes_[node].number = negative ? -value : value;
        }
        return node;
    }
    fail(c == '\'' ? "strings take double quotes" : "expected a value");
    return -1;
}

bool JsonReader::parse(const char* text, std::size_t length) {
    count_ = 0;
    poolUsed_ = 0;
    error_[0] = '\0';
    warning_[0] = '\0';
    text_ = text ? text : "";
    length_ = text ? length : 0;
    at_ = 0;
    if (length_ >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF && static_cast<unsigned char>(text_[1]) == 0xBB &&
        static_cast<unsigned char>(text_[2]) == 0xBF) {
        at_ = 3;   // a UTF-8 byte order mark
    }
    if (parse_value(0) < 0) {
        count_ = 0;
        return false;
    }
    skip_space();
    if (error_[0] == '\0' && at_ < length_) {
        fail("more text after the end of the document");
    }
    if (error_[0] != '\0') {
        count_ = 0;
        return false;
    }
    return true;
}

int JsonReader::member(int object, const char* key) const {
    if (type(object) != Type::Object || !key) {
        return -1;
    }
    int found = -1;
    for (int child = nodes_[object].first; child >= 0; child = nodes_[child].next) {
        if (nodes_[child].key >= 0 && equal(pool_ + nodes_[child].key, key)) {
            found = child;
        }
    }
    return found;
}

const char* JsonReader::key(int value) const {
    return value >= 0 && value < count_ && nodes_[value].key >= 0 ? pool_ + nodes_[value].key : nullptr;
}

const char* JsonReader::string(int value) const {
    return type(value) == Type::String ? pool_ + nodes_[value].text : nullptr;
}

// ---- bundles --------------------------------------------------------------------

namespace {

// The description to show: `locale`'s, its language's, "default", or the first.
const char* pick_description(const Json& json, int value, const char* locale) {
    if (const char* plain = json.string(value)) {
        return plain;
    }
    if (json.type(value) != Json::Type::Object) {
        return "";
    }
    for (int pass = 0; locale && pass < 2; ++pass) {
        for (int child = json.first(value); child >= 0; child = json.next(child)) {
            const char* text = json.string(child);
            if (text && same_locale(json.key(child), locale, pass == 1)) {
                return text;
            }
        }
    }
    if (const char* fallback = json.string(json.member(value, "default"))) {
        return fallback;
    }
    for (int child = json.first(value); child >= 0; child = json.next(child)) {
        if (const char* text = json.string(child)) {
            return text;
        }
    }
    return "";
}

void bundle_path(char* out, std::size_t capacity, const char* dir, const char* name) {
    copy(out, capacity, "");
    if (name[0] != '/') {
        append(out, capacity, dir);
        append(out, capacity, "/");
    }
    append(out, capacity, name);
}

char gAppsHome[160];

const char* home_dir() {
    if (gAppsHome[0] == '/') return gAppsHome;
    const char* home = getenv("HOME");
    return home && home[0] != '\0' ? home : "/root";
}

}  // namespace

void set_apps_home(const char* home) {
    copy(gAppsHome, sizeof(gAppsHome), home && home[0] == '/' ? home : "");
}

bool AppManifest::load(const char* bundleDir, const char* locale) {
    *this = AppManifest {};
    copy(dir, sizeof(dir), bundleDir ? bundleDir : "");
    std::size_t n = length_of(dir);
    while (n > 1 && dir[n - 1] == '/') {
        dir[--n] = '\0';
    }
    char path[300];
    copy(path, sizeof(path), dir);
    append(path, sizeof(path), "/app.json");
    static char text[kMaxManifest];
    const long length = read_small_file(path, text, sizeof(text));
    if (length < 0) {
        copy(error, sizeof(error), "no app.json in the bundle");
        return false;
    }
    static Json json;   // ~13 KiB: not on the stack
    if (!json.parse(text, static_cast<std::size_t>(length))) {
        copy(error, sizeof(error), "app.json: ");
        append(error, sizeof(error), json.error());
        return false;
    }
    const int root = json.root();
    if (json.type(root) != Json::Type::Object) {
        copy(error, sizeof(error), "app.json: the document is not an object ({ ... })");
        return false;
    }
    const char* nameText = json.string(json.member(root, "name"));
    const char* launchText = json.string(json.member(root, "launch"));
    if (!nameText || nameText[0] == '\0') {
        copy(error, sizeof(error), "app.json: no \"name\" string");
        return false;
    }
    if (!launchText || launchText[0] == '\0') {
        copy(error, sizeof(error), "app.json: no \"launch\" string");
        return false;
    }
    copy(name, sizeof(name), nameText);
    bundle_path(launch, sizeof(launch), dir, launchText);
    if (const char* iconText = json.string(json.member(root, "icon"))) {
        if (iconText[0] != '\0') {
            bundle_path(icon, sizeof(icon), dir, iconText);
        }
    }
    copy(description, sizeof(description),
         pick_description(json, json.member(root, "description"), locale ? locale : user_locale()));
    const char* windowText = json.string(json.member(json.member(root, "extra"), "window"));
    copy(window, sizeof(window), windowText && windowText[0] != '\0' ? windowText : name);
    const char* noteText = json.string(json.member(json.member(root, "extra"), "note"));
    copy(note, sizeof(note), noteText ? noteText : "");
    keywords[0] = '\0';
    const int keywordList = json.member(root, "keywords");
    for (int k = json.first(keywordList); k >= 0; k = json.next(k)) {
        const char* word = json.string(k);
        if (!word) continue;
        if (keywords[0] != '\0') append(keywords, sizeof(keywords), " ");
        const std::size_t at = __builtin_strlen(keywords);
        append(keywords, sizeof(keywords), word);
        for (char* c = keywords + at; *c; ++c) {
            if (*c >= 'A' && *c <= 'Z') *c = static_cast<char>(*c - 'A' + 'a');
        }
    }
    if (json.warning()[0] != '\0') {
        copy(error, sizeof(error), "app.json: ");
        append(error, sizeof(error), json.warning());
    }
    return true;
}

bool is_bundle(const char* path) {
    char file[300];
    copy(file, sizeof(file), path);
    append(file, sizeof(file), "/app.json");
    std::Stat stat = {};
    return std::stat(file, &stat) != kFail;
}

bool find_app(const char* name, AppManifest& out, const char* locale) {
    char dir[256];
    copy(dir, sizeof(dir), "/Apps/");
    append(dir, sizeof(dir), name);
    if (is_bundle(dir) && out.load(dir, locale)) {
        return true;
    }
    char user[256];
    copy(user, sizeof(user), home_dir());
    append(user, sizeof(user), "/Apps/");
    append(user, sizeof(user), name);
    if (!equal(user, dir) && is_bundle(user)) {
        return out.load(user, locale);
    }
    return false;
}

const char* user_locale() {
    static char locale[32];
    const char* lang = getenv("LANG");
    if (!lang || lang[0] == '\0' || equal(lang, "C") || equal(lang, "POSIX")) {
        return nullptr;
    }
    std::size_t n = 0;
    for (; lang[n] != '\0' && lang[n] != '.' && lang[n] != '@' && n + 1 < sizeof(locale); ++n) {
        locale[n] = lang[n] == '_' ? '-' : lang[n];
    }
    locale[n] = '\0';
    return locale;
}

}  // namespace ui
