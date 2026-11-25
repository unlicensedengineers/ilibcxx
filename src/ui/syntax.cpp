#include <ui/syntax.hpp>

#include <cstring.hpp>

namespace ui {

namespace {

// What a line can leave open for the next one.
enum State : std::uint8_t {
    kNormal = 0,
    kBlockComment,     // /* ... */
    kTripleDouble,     // """ ... """ (Python)
    kTripleSingle,     // ''' ... '''
    kBacktick,         // ` ... ` (JavaScript templates, Go raw strings)
    kFence,            // ``` ... ``` (Markdown)
    kLuaComment,       // --[[ ... ]]
    kLuaString,        // [[ ... ]]
};

struct Rules {
    const char* const* keywords;
    const char* const* types;
    const char* lineComment;   // "//", "--", or null
    bool hashComment;          // '#' starts a comment
    bool hashAtBoundary;       // ... only at the start or after a space (shell: $#, ${#x})
    bool blockComment;         // /* */
    bool preproc;              // a line starting with '#' is a directive (C, C++)
    bool singleQuote;          // '...' is a string or character
    bool backtick;             // `...` is a string that may span lines
    bool triple;               // """...""" and '''...''' (Python)
    bool dollarVars;           // $name, ${...}, $(...)
    bool capitalTypes;         // Name with a lowercase letter in it: a type
    bool luaBlocks;            // --[[ ]] and [[ ]]
    bool jsonKeys;             // "key": is a key
    bool lifetimes;            // 'a is a lifetime, not an open character (Rust)
};

const char* const kCKeywords[] = {
    "auto", "break", "case", "const", "continue", "default", "do", "else", "enum", "extern", "for", "goto", "if",
    "inline", "register", "restrict", "return", "sizeof", "static", "struct", "switch", "typedef", "union",
    "volatile", "while", "_Alignas", "_Alignof", "_Atomic", "_Bool", "_Generic", "_Noreturn", "_Static_assert",
    "_Thread_local", "true", "false", "NULL", "nullptr", nullptr };
const char* const kCTypes[] = {
    "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool", "size_t", "ssize_t",
    "ptrdiff_t", "intptr_t", "uintptr_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t",
    "uint32_t", "uint64_t", "FILE", "wchar_t", "off_t", "pid_t", "va_list", nullptr };
const char* const kCppKeywords[] = {
    "auto", "break", "case", "const", "continue", "default", "do", "else", "enum", "extern", "for", "goto", "if",
    "inline", "register", "return", "sizeof", "static", "struct", "switch", "typedef", "union", "volatile",
    "while", "alignas", "alignof", "asm", "catch", "class", "concept", "consteval", "constexpr", "constinit",
    "const_cast", "co_await", "co_return", "co_yield", "decltype", "delete", "dynamic_cast", "explicit",
    "export", "friend", "mutable", "namespace", "new", "noexcept", "operator", "override", "final", "private",
    "protected", "public", "reinterpret_cast", "requires", "static_assert", "static_cast", "template", "this",
    "thread_local", "throw", "try", "typeid", "typename", "using", "virtual", "nullptr", "true", "false", "NULL",
    nullptr };
const char* const kCppTypes[] = {
    "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool", "size_t", "ssize_t",
    "ptrdiff_t", "intptr_t", "uintptr_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t",
    "uint32_t", "uint64_t", "char8_t", "char16_t", "char32_t", "wchar_t", "FILE", nullptr };
const char* const kJsKeywords[] = {
    "break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do", "else",
    "export", "extends", "finally", "for", "function", "if", "import", "in", "instanceof", "let", "new", "return",
    "super", "switch", "this", "throw", "try", "typeof", "var", "void", "while", "with", "yield", "async",
    "await", "of", "static", "get", "set", "from", "true", "false", "null", "undefined", "interface", "type",
    "enum", "implements", "readonly", nullptr };
const char* const kJsTypes[] = { "number", "string", "boolean", "any", "unknown", "never", "object", "bigint",
                                 nullptr };
const char* const kRustKeywords[] = {
    "as", "async", "await", "break", "const", "continue", "crate", "dyn", "else", "enum", "extern", "false", "fn",
    "for", "if", "impl", "in", "let", "loop", "match", "mod", "move", "mut", "pub", "ref", "return", "self",
    "Self", "static", "struct", "super", "trait", "true", "type", "unsafe", "use", "where", "while", nullptr };
const char* const kRustTypes[] = { "i8", "i16", "i32", "i64", "i128", "isize", "u8", "u16", "u32", "u64",
                                   "u128", "usize", "f32", "f64", "bool", "char", "str", nullptr };
const char* const kGoKeywords[] = {
    "break", "case", "chan", "const", "continue", "default", "defer", "else", "fallthrough", "for", "func", "go",
    "goto", "if", "import", "interface", "map", "package", "range", "return", "select", "struct", "switch",
    "type", "var", "true", "false", "nil", "iota", nullptr };
const char* const kGoTypes[] = {
    "bool", "byte", "complex64", "complex128", "error", "float32", "float64", "int", "int8", "int16", "int32",
    "int64", "rune", "string", "uint", "uint8", "uint16", "uint32", "uint64", "uintptr", "any", nullptr };
const char* const kJavaKeywords[] = {
    "abstract", "assert", "break", "case", "catch", "class", "const", "continue", "default", "do", "else", "enum",
    "extends", "final", "finally", "for", "goto", "if", "implements", "import", "instanceof", "interface",
    "native", "new", "package", "private", "protected", "public", "return", "static", "strictfp", "super",
    "switch", "synchronized", "this", "throw", "throws", "transient", "try", "volatile", "while", "var",
    "record", "true", "false", "null", nullptr };
const char* const kJavaTypes[] = { "boolean", "byte", "char", "double", "float", "int", "long", "short", "void",
                                   nullptr };
const char* const kShellKeywords[] = {
    "if", "then", "else", "elif", "fi", "for", "while", "until", "do", "done", "case", "esac", "function", "in",
    "return", "local", "export", "readonly", "declare", "unset", "shift", "break", "continue", "exit", "select",
    "source", "alias", "set", "trap", "eval", "exec", nullptr };
const char* const kPythonKeywords[] = {
    "False", "None", "True", "and", "as", "assert", "async", "await", "break", "class", "continue", "def", "del",
    "elif", "else", "except", "finally", "for", "from", "global", "if", "import", "in", "is", "lambda",
    "nonlocal", "not", "or", "pass", "raise", "return", "try", "while", "with", "yield", "match", "case", "self",
    nullptr };
const char* const kPythonTypes[] = { "int", "float", "str", "bytes", "bool", "list", "dict", "set", "tuple",
                                     "object", "type", "complex", "frozenset", "bytearray", nullptr };
const char* const kLuaKeywords[] = {
    "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in", "local",
    "nil", "not", "or", "repeat", "return", "then", "true", "until", "while", "self", nullptr };
const char* const kJsonKeywords[] = { "true", "false", "null", nullptr };
const char* const kMakeKeywords[] = {
    "ifeq", "ifneq", "ifdef", "ifndef", "else", "endif", "include", "-include", "sinclude", "define", "endef",
    "export", "unexport", "override", "vpath", nullptr };
const char* const kNone[] = { nullptr };

constexpr Rules kCRules = { kCKeywords, kCTypes, "//", false, false, true, true, true, false, false, false,
                            false, false, false, false };
constexpr Rules kCppRules = { kCppKeywords, kCppTypes, "//", false, false, true, true, true, false, false, false,
                              true, false, false, false };
constexpr Rules kJsRules = { kJsKeywords, kJsTypes, "//", false, false, true, false, true, true, false, false,
                             true, false, false, false };
constexpr Rules kRustRules = { kRustKeywords, kRustTypes, "//", false, false, true, false, true, false, false,
                               false, true, false, false, true };
constexpr Rules kGoRules = { kGoKeywords, kGoTypes, "//", false, false, true, false, true, true, false, false,
                             true, false, false, false };
constexpr Rules kJavaRules = { kJavaKeywords, kJavaTypes, "//", false, false, true, false, true, false, false,
                               false, true, false, false, false };
constexpr Rules kShellRules = { kShellKeywords, kNone, nullptr, true, true, false, false, true, true, false, true,
                                false, false, false, false };
constexpr Rules kPythonRules = { kPythonKeywords, kPythonTypes, nullptr, true, false, false, false, true, false,
                                 true, false, true, false, false, false };
constexpr Rules kLuaRules = { kLuaKeywords, kNone, "--", false, false, false, false, true, false, false, false,
                              false, true, false, false };
constexpr Rules kJsonRules = { kJsonKeywords, kNone, nullptr, false, false, false, false, false, false, false,
                               false, false, false, true, false };

bool is_space(char c) { return c == ' ' || c == '\t'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_ident_start(char c) { return is_upper(c) || is_lower(c) || c == '_'; }
bool is_ident(char c) { return is_ident_start(c) || is_digit(c); }

bool starts_with(const char* s, std::size_t n, const char* prefix) {
    for (std::size_t i = 0; prefix[i] != '\0'; ++i) {
        if (i >= n || s[i] != prefix[i]) {
            return false;
        }
    }
    return true;
}

bool word_is(const char* s, std::size_t n, const char* word) {
    return std::strlen(word) == n && std::strncmp(s, word, n) == 0;
}

bool in_list(const char* const* list, const char* s, std::size_t n) {
    for (; list && *list; ++list) {
        if (word_is(s, n, *list)) {
            return true;
        }
    }
    return false;
}

// Where `close` next starts at or after `from` (n when it does not).
std::size_t find(const char* s, std::size_t n, std::size_t from, const char* close) {
    const std::size_t len = std::strlen(close);
    for (std::size_t i = from; i + len <= n; ++i) {
        if (std::strncmp(s + i, close, len) == 0) {
            return i;
        }
    }
    return n;
}

class Emitter {
public:
    Emitter(Token* tokens, int max) : tokens_(tokens), max_(max) {}
    void emit(std::size_t start, std::size_t length, TokenKind kind) {
        if (length > 0 && count_ < max_) {
            tokens_[count_++] = { static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(length), kind };
        }
    }
    int count() const { return count_; }

private:
    Token* tokens_;
    int max_;
    int count_ = 0;
};

// A string from the quote at s[i]; returns the index after it (or n) and
// whether it closed.
std::size_t scan_string(const char* s, std::size_t n, std::size_t i, char quote, bool& closed) {
    std::size_t j = i + 1;
    closed = false;
    while (j < n) {
        if (s[j] == '\\') {
            j += 2;
            continue;
        }
        if (s[j] == quote) {
            closed = true;
            return j + 1;
        }
        ++j;
    }
    return n;
}

// Finishes what an earlier line left open; returns where normal text resumes
// (n when the line is all inside it).
std::size_t resume(const Rules& rules, const char* s, std::size_t n, std::uint8_t& state, Emitter& out) {
    const char* close = nullptr;
    TokenKind kind = TokenKind::String;
    switch (state) {
    case kBlockComment: close = "*/"; kind = TokenKind::Comment; break;
    case kTripleDouble: close = "\"\"\""; break;
    case kTripleSingle: close = "'''"; break;
    case kLuaComment: close = "]]"; kind = TokenKind::Comment; break;
    case kLuaString: close = "]]"; break;
    case kBacktick: {
        bool closed = false;
        // The opening quote is on an earlier line: scan as if one stood at -1.
        std::size_t j = 0;
        while (j < n) {
            if (s[j] == '\\') { j += 2; continue; }
            if (s[j] == '`') { closed = true; ++j; break; }
            ++j;
        }
        if (j > n) j = n;
        out.emit(0, j, TokenKind::String);
        if (closed) state = kNormal;
        return j;
    }
    default:
        return 0;
    }
    (void)rules;
    const std::size_t at = find(s, n, 0, close);
    if (at >= n) {
        out.emit(0, n, kind);
        return n;
    }
    const std::size_t end = at + std::strlen(close);
    out.emit(0, end, kind);
    state = kNormal;
    return end;
}

void tokenize_code(Language language, const Rules& r, const char* s, std::size_t n, std::uint8_t& state,
                   Emitter& out) {
    std::size_t i = resume(r, s, n, state, out);
    bool lineStart = i == 0;
    // The keyword before the current word: `def name` names a function,
    // `class Name` a type.
    enum class Before { None, Function, Type } before = Before::None;

    while (i < n) {
        const char c = s[i];
        if (is_space(c)) {
            ++i;
            continue;
        }

        if (r.preproc && lineStart && c == '#') {
            std::size_t j = i + 1;
            while (j < n && is_space(s[j])) ++j;
            const std::size_t word = j;
            while (j < n && is_ident(s[j])) ++j;
            out.emit(i, j - i, TokenKind::Preproc);
            const bool include = word_is(s + word, j - word, "include") || word_is(s + word, j - word, "import");
            i = j;
            lineStart = false;
            if (include) {
                while (i < n && is_space(s[i])) ++i;
                if (i < n && s[i] == '<') {
                    const std::size_t close = find(s, n, i, ">");
                    const std::size_t end = close < n ? close + 1 : n;
                    out.emit(i, end - i, TokenKind::String);
                    i = end;
                }
            }
            continue;
        }
        lineStart = false;

        if (r.lineComment && starts_with(s + i, n - i, r.lineComment)) {
            if (r.luaBlocks && starts_with(s + i, n - i, "--[[")) {
                const std::size_t at = find(s, n, i + 4, "]]");
                if (at >= n) {
                    out.emit(i, n - i, TokenKind::Comment);
                    state = kLuaComment;
                    return;
                }
                out.emit(i, at + 2 - i, TokenKind::Comment);
                i = at + 2;
                continue;
            }
            out.emit(i, n - i, TokenKind::Comment);
            return;
        }
        if (r.hashComment && c == '#' && (!r.hashAtBoundary || i == 0 || is_space(s[i - 1]) || s[i - 1] == ';')) {
            out.emit(i, n - i, TokenKind::Comment);
            return;
        }
        if (r.blockComment && c == '/' && i + 1 < n && s[i + 1] == '*') {
            const std::size_t at = find(s, n, i + 2, "*/");
            if (at >= n) {
                out.emit(i, n - i, TokenKind::Comment);
                state = kBlockComment;
                return;
            }
            out.emit(i, at + 2 - i, TokenKind::Comment);
            i = at + 2;
            continue;
        }
        if (r.luaBlocks && c == '[' && i + 1 < n && s[i + 1] == '[') {
            const std::size_t at = find(s, n, i + 2, "]]");
            if (at >= n) {
                out.emit(i, n - i, TokenKind::String);
                state = kLuaString;
                return;
            }
            out.emit(i, at + 2 - i, TokenKind::String);
            i = at + 2;
            continue;
        }

        if (r.triple && (c == '"' || c == '\'') && i + 2 < n && s[i + 1] == c && s[i + 2] == c) {
            const char* close = c == '"' ? "\"\"\"" : "'''";
            const std::size_t at = find(s, n, i + 3, close);
            if (at >= n) {
                out.emit(i, n - i, TokenKind::String);
                state = c == '"' ? kTripleDouble : kTripleSingle;
                return;
            }
            out.emit(i, at + 3 - i, TokenKind::String);
            i = at + 3;
            continue;
        }
        if (r.lifetimes && c == '\'' && !(i + 2 < n && s[i + 2] == '\'') && !(i + 1 < n && s[i + 1] == '\\')) {
            std::size_t j = i + 1;
            while (j < n && is_ident(s[j])) ++j;
            out.emit(i, j - i, TokenKind::Type);
            i = j;
            continue;
        }
        if (c == '"' || (c == '\'' && r.singleQuote) || (c == '`' && r.backtick)) {
            bool closed = false;
            const std::size_t end = scan_string(s, n, i, c, closed);
            TokenKind kind = TokenKind::String;
            if (r.jsonKeys && c == '"') {
                std::size_t k = end;
                while (k < n && is_space(s[k])) ++k;
                if (k < n && s[k] == ':') {
                    kind = TokenKind::Keyword;
                }
            }
            out.emit(i, end - i, kind);
            if (!closed && c == '`') {
                state = kBacktick;
                return;
            }
            i = end;
            continue;
        }

        if (r.dollarVars && c == '$' && i + 1 < n) {
            std::size_t j = i + 1;
            if (s[j] == '{' || s[j] == '(') {
                const std::size_t close = find(s, n, j, s[j] == '{' ? "}" : ")");
                j = close < n ? close + 1 : n;
            } else if (is_ident_start(s[j])) {
                while (j < n && is_ident(s[j])) ++j;
            } else {
                ++j;   // $1, $@, $?, ...
            }
            out.emit(i, j - i, TokenKind::Preproc);
            i = j;
            continue;
        }

        if ((is_digit(c) || (c == '.' && i + 1 < n && is_digit(s[i + 1]))) && (i == 0 || !is_ident(s[i - 1]))) {
            std::size_t j = i + 1;
            while (j < n) {
                const char d = s[j];
                const char p = s[j - 1];
                if (is_ident(d) || d == '.' || d == '\'' ||
                    ((d == '+' || d == '-') && (p == 'e' || p == 'E' || p == 'p' || p == 'P') &&
                     !(s[i] == '0' && i + 1 < n && (s[i + 1] == 'x' || s[i + 1] == 'X')))) {
                    ++j;
                } else {
                    break;
                }
            }
            out.emit(i, j - i, TokenKind::Number);
            i = j;
            continue;
        }

        if (is_ident_start(c)) {
            std::size_t j = i;
            while (j < n && is_ident(s[j])) ++j;
            const std::size_t length = j - i;
            const char* word = s + i;
            Before next = Before::None;
            if (in_list(r.keywords, word, length)) {
                out.emit(i, length, TokenKind::Keyword);
                if (word_is(word, length, "def") || word_is(word, length, "fn") || word_is(word, length, "func") ||
                    word_is(word, length, "function")) {
                    next = Before::Function;
                } else if (word_is(word, length, "class") || word_is(word, length, "struct") ||
                           word_is(word, length, "enum") || word_is(word, length, "trait") ||
                           word_is(word, length, "interface") || word_is(word, length, "union")) {
                    next = Before::Type;
                }
            } else if (in_list(r.types, word, length)) {
                out.emit(i, length, TokenKind::Type);
            } else {
                std::size_t k = j;
                while (k < n && is_space(s[k])) ++k;
                bool hasLower = false;
                for (std::size_t m = 1; m < length; ++m) {
                    hasLower = hasLower || is_lower(word[m]);
                }
                if (before == Before::Function || (k < n && s[k] == '(' && language != Language::Shell)) {
                    out.emit(i, length, TokenKind::Function);
                } else if (before == Before::Type || (r.capitalTypes && is_upper(c) && hasLower)) {
                    out.emit(i, length, TokenKind::Type);
                }
            }
            before = next;
            i = j;
            continue;
        }

        if (language == Language::Python && c == '@') {
            std::size_t j = i + 1;
            while (j < n && (is_ident(s[j]) || s[j] == '.')) ++j;
            out.emit(i, j - i, TokenKind::Preproc);
            i = j;
            continue;
        }
        before = Before::None;
        ++i;
    }
}

void tokenize_markdown(const char* s, std::size_t n, std::uint8_t& state, Emitter& out) {
    std::size_t i = 0;
    while (i < n && i < 3 && s[i] == ' ') ++i;
    const bool fence = starts_with(s + i, n - i, "```") || starts_with(s + i, n - i, "~~~");
    if (state == kFence) {
        out.emit(0, n, fence ? TokenKind::Preproc : TokenKind::String);
        if (fence) state = kNormal;
        return;
    }
    if (fence) {
        out.emit(0, n, TokenKind::Preproc);
        state = kFence;
        return;
    }
    if (i < n && s[i] == '#') {
        out.emit(0, n, TokenKind::Preproc);
        return;
    }
    if (i < n && s[i] == '>') {
        out.emit(0, n, TokenKind::Comment);
        return;
    }
    if (i + 1 < n && (s[i] == '-' || s[i] == '*' || s[i] == '+') && s[i + 1] == ' ') {
        out.emit(i, 1, TokenKind::Keyword);
        i += 2;
    } else {
        std::size_t j = i;
        while (j < n && is_digit(s[j])) ++j;
        if (j > i && j + 1 < n && (s[j] == '.' || s[j] == ')') && s[j + 1] == ' ') {
            out.emit(i, j + 1 - i, TokenKind::Keyword);
            i = j + 2;
        }
    }
    while (i < n) {
        if (s[i] == '`') {
            const std::size_t close = find(s, n, i + 1, "`");
            const std::size_t end = close < n ? close + 1 : n;
            out.emit(i, end - i, TokenKind::String);
            i = end;
            continue;
        }
        if (s[i] == '[') {
            const std::size_t close = find(s, n, i + 1, "]");
            if (close < n && close + 1 < n && s[close + 1] == '(') {
                const std::size_t paren = find(s, n, close + 2, ")");
                const std::size_t end = paren < n ? paren + 1 : n;
                out.emit(i, close + 1 - i, TokenKind::Keyword);
                out.emit(close + 1, end - close - 1, TokenKind::Comment);
                i = end;
                continue;
            }
        }
        if ((s[i] == '*' || s[i] == '_') && i + 1 < n && s[i + 1] == s[i]) {
            const char mark[3] = { s[i], s[i], '\0' };
            const std::size_t close = find(s, n, i + 2, mark);
            if (close < n) {
                out.emit(i, close + 2 - i, TokenKind::Type);
                i = close + 2;
                continue;
            }
        }
        ++i;
    }
}

void tokenize_make(const char* s, std::size_t n, std::uint8_t& state, Emitter& out) {
    if (n > 0 && s[0] == '\t') {
        // A recipe: shell, with make's $(VAR) as well.
        tokenize_code(Language::Shell, kShellRules, s, n, state, out);
        return;
    }
    std::size_t i = 0;
    while (i < n && is_space(s[i])) ++i;
    std::size_t word = i;
    while (word < n && (is_ident(s[word]) || s[word] == '-')) ++word;
    if (in_list(kMakeKeywords, s + i, word - i)) {
        out.emit(i, word - i, TokenKind::Keyword);
        i = word;
    } else {
        // A rule: "target ...:" (not "name := value").
        std::size_t colon = i;
        while (colon < n && s[colon] != ':' && s[colon] != '=' && s[colon] != '#') ++colon;
        if (colon < n && s[colon] == ':' && !(colon + 1 < n && s[colon + 1] == '=') && colon > i) {
            out.emit(i, colon - i, TokenKind::Function);
            i = colon + 1;
        }
    }
    while (i < n) {
        const char c = s[i];
        if (c == '#') {
            out.emit(i, n - i, TokenKind::Comment);
            return;
        }
        if (c == '$' && i + 1 < n) {
            std::size_t j = i + 1;
            if (s[j] == '(' || s[j] == '{') {
                const std::size_t close = find(s, n, j, s[j] == '(' ? ")" : "}");
                j = close < n ? close + 1 : n;
            } else {
                ++j;
            }
            out.emit(i, j - i, TokenKind::Preproc);
            i = j;
            continue;
        }
        ++i;
    }
}

char lower(char c) {
    return is_upper(c) ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equals_folded(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        if (lower(*a) != lower(*b)) {
            return false;
        }
    }
    return *a == *b;
}

bool contains(const char* s, std::size_t n, const char* needle) {
    return find(s, n, 0, needle) < n;
}

}  // namespace

Language language_for(const char* path, const char* text, std::size_t length) {
    if (path) {
        const char* base = path;
        for (const char* c = path; *c; ++c) {
            if (*c == '/') base = c + 1;
        }
        static const char* const kMakeNames[] = { "Makefile", "makefile", "GNUmakefile", nullptr };
        static const char* const kShellNames[] = { ".bashrc", ".bash_profile", ".profile", "bashrc", "profile",
                                                   "inputrc", nullptr };
        for (const char* const* name = kMakeNames; *name; ++name) {
            if (std::strcmp(base, *name) == 0) return Language::Make;
        }
        for (const char* const* name = kShellNames; *name; ++name) {
            if (std::strcmp(base, *name) == 0) return Language::Shell;
        }
        const char* dot = nullptr;
        for (const char* c = base; *c; ++c) {
            if (*c == '.') dot = c;
        }
        if (dot && dot != base) {
            const char* ext = dot + 1;
            struct Ext { const char* ext; Language language; };
            static const Ext kExts[] = {
                { "c", Language::C }, { "h", Language::C },
                { "cpp", Language::Cpp }, { "cc", Language::Cpp }, { "cxx", Language::Cpp },
                { "c++", Language::Cpp }, { "hpp", Language::Cpp }, { "hh", Language::Cpp },
                { "hxx", Language::Cpp }, { "ipp", Language::Cpp }, { "inl", Language::Cpp },
                { "js", Language::JavaScript }, { "mjs", Language::JavaScript }, { "cjs", Language::JavaScript },
                { "ts", Language::JavaScript }, { "tsx", Language::JavaScript }, { "jsx", Language::JavaScript },
                { "rs", Language::Rust }, { "go", Language::Go }, { "java", Language::Java },
                { "sh", Language::Shell }, { "bash", Language::Shell }, { "zsh", Language::Shell },
                { "py", Language::Python }, { "pyw", Language::Python }, { "lua", Language::Lua },
                { "json", Language::Json }, { "md", Language::Markdown }, { "markdown", Language::Markdown },
                { "mk", Language::Make }, { "mak", Language::Make },
            };
            for (const Ext& e : kExts) {
                if (equals_folded(ext, e.ext)) return e.language;
            }
        }
    }
    if (text && length > 2 && text[0] == '#' && text[1] == '!') {
        std::size_t end = 0;
        while (end < length && text[end] != '\n') ++end;
        if (contains(text, end, "python")) return Language::Python;
        if (contains(text, end, "lua")) return Language::Lua;
        if (contains(text, end, "node")) return Language::JavaScript;
        if (contains(text, end, "sh")) return Language::Shell;
    }
    return Language::Plain;
}

const char* language_name(Language language) {
    switch (language) {
    case Language::C: return "C";
    case Language::Cpp: return "C++";
    case Language::JavaScript: return "JavaScript";
    case Language::Rust: return "Rust";
    case Language::Go: return "Go";
    case Language::Java: return "Java";
    case Language::Shell: return "Shell";
    case Language::Python: return "Python";
    case Language::Lua: return "Lua";
    case Language::Json: return "JSON";
    case Language::Markdown: return "Markdown";
    case Language::Make: return "Makefile";
    case Language::Plain: break;
    }
    return "Plain text";
}

int tokenize_line(Language language, const char* line, std::size_t length, std::uint8_t& state, Token* tokens,
                  int max) {
    Emitter out(tokens, max);
    switch (language) {
    case Language::C: tokenize_code(language, kCRules, line, length, state, out); break;
    case Language::Cpp: tokenize_code(language, kCppRules, line, length, state, out); break;
    case Language::JavaScript: tokenize_code(language, kJsRules, line, length, state, out); break;
    case Language::Rust: tokenize_code(language, kRustRules, line, length, state, out); break;
    case Language::Go: tokenize_code(language, kGoRules, line, length, state, out); break;
    case Language::Java: tokenize_code(language, kJavaRules, line, length, state, out); break;
    case Language::Shell: tokenize_code(language, kShellRules, line, length, state, out); break;
    case Language::Python: tokenize_code(language, kPythonRules, line, length, state, out); break;
    case Language::Lua: tokenize_code(language, kLuaRules, line, length, state, out); break;
    case Language::Json: tokenize_code(language, kJsonRules, line, length, state, out); break;
    case Language::Markdown: tokenize_markdown(line, length, state, out); break;
    case Language::Make: tokenize_make(line, length, state, out); break;
    case Language::Plain: state = 0; break;
    }
    return out.count();
}

}
