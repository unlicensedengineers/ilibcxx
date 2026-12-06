#include <ui/textedit.hpp>

#include <cstring.hpp>
#include <memory.hpp>
#include <ui/clipboard.hpp>

namespace ui {

namespace {

constexpr int kTopPad = 4;          // above the first line
constexpr int kMaxTokens = 128;     // coloured stretches drawn per line
constexpr int kMaxEdits = 20000;    // undo records kept (the oldest go first)
constexpr int kDropEdits = 2000;

bool is_continuation(char c) {
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

// The code point that starts at text[i] (a bad or cut-off sequence is its
// first byte alone) and how many bytes it takes.
std::uint32_t decode(const char* text, std::size_t i, std::size_t end, int* bytes) {
    const auto* s = reinterpret_cast<const unsigned char*>(text);
    const unsigned char c = s[i];
    const int extra = c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC0 && c < 0xE0 ? 1 : 0;
    std::uint32_t cp = extra == 3 ? c & 0x07u : extra == 2 ? c & 0x0Fu : extra == 1 ? c & 0x1Fu : c;
    *bytes = 1;
    if (i + static_cast<std::size_t>(extra) >= end && extra > 0) {
        return c;
    }
    for (int k = 1; k <= extra; ++k) {
        if ((s[i + k] & 0xC0) != 0x80) {
            return c;
        }
        cp = cp << 6 | (s[i + k] & 0x3Fu);
    }
    *bytes = 1 + extra;
    return cp;
}

// The columns the character starting at text[i] takes: two for a wide one
// (Chinese, Japanese, Korean, emoji), none for a combining mark.
int columns_at(const char* text, std::size_t i, std::size_t end) {
    if (static_cast<unsigned char>(text[i]) < 0x80) {
        return 1;
    }
    int bytes = 0;
    const std::uint32_t cp = decode(text, i, end, &bytes);
    return bytes > 1 ? char_cells(cp) : 1;
}

bool is_word(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           static_cast<unsigned char>(c) >= 0x80;
}

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

int digits(int value) {
    int count = 1;
    while (value >= 10) {
        value /= 10;
        ++count;
    }
    return count;
}

void format_int(char* out, int value) {
    char reversed[12];
    int count = 0;
    do {
        reversed[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value > 0 && count < 11);
    for (int i = 0; i < count; ++i) {
        out[i] = reversed[count - 1 - i];
    }
    out[count] = '\0';
}

Color token_color(TokenKind kind) {
    const Theme& t = theme();
    switch (kind) {
    case TokenKind::Keyword: return t.syntaxKeyword;
    case TokenKind::Type: return t.syntaxType;
    case TokenKind::String: return t.syntaxString;
    case TokenKind::Number: return t.syntaxNumber;
    case TokenKind::Comment: return t.syntaxComment;
    case TokenKind::Preproc: return t.syntaxPreproc;
    case TokenKind::Function: return t.syntaxFunction;
    case TokenKind::Plain: break;
    }
    return t.text;
}

template <typename T>
T clamp(T value, T low, T high) {
    return value < low ? low : value > high ? high : value;
}

}  // namespace

// ---- set-up ------------------------------------------------------------------

TextEdit::TextEdit(Window* window) : Control(window), vbar_(this, true), hbar_(this, false) {
    init();
}

TextEdit::TextEdit(Control* parent) : Control(parent), vbar_(this, true), hbar_(this, false) {
    init();
}

void TextEdit::init() {
    vbar_.set_visible(false);
    hbar_.set_visible(false);
    vbar_.on_scroll = [this](int value) {
        top_ = value;
        invalidate();
    };
    hbar_.on_scroll = [this](int value) {
        scrollX_ = value;
        invalidate();
    };
    reserve(0);
    rebuild_lines();
}

TextEdit::~TextEdit() {
    for (int i = 0; i < editCount_; ++i) {
        std::free(edits_[i].text);
    }
    std::free(edits_);
    std::free(text_);
    std::free(lineStarts_);
    std::free(lineStates_);
    std::free(findText_);
}

bool TextEdit::reserve(std::size_t length) {
    if (text_ && length + 1 <= capacity_) {
        return true;
    }
    std::size_t capacity = capacity_ < 256 ? 256 : capacity_;
    while (capacity < length + 1) {
        capacity += capacity / 2;
    }
    char* grown = static_cast<char*>(std::realloc(text_, capacity));
    if (!grown) {
        return false;
    }
    if (!text_) {
        grown[0] = '\0';
    }
    text_ = grown;
    capacity_ = capacity;
    return true;
}

// Line starts and the longest line (in columns), after every change.
void TextEdit::rebuild_lines() {
    int lines = 1;
    for (std::size_t i = 0; i < length_; ++i) {
        lines += text_[i] == '\n';
    }
    if (lines > lineCapacity_) {
        int capacity = lineCapacity_ < 64 ? 64 : lineCapacity_;
        while (capacity < lines) {
            capacity += capacity / 2;
        }
        auto* starts = static_cast<std::size_t*>(std::realloc(lineStarts_, sizeof(std::size_t) * capacity));
        if (starts) {
            lineStarts_ = starts;
        }
        auto* states = static_cast<std::uint8_t*>(std::realloc(lineStates_, capacity));
        if (states) {
            lineStates_ = states;
        }
        if (!starts || !states) {
            lines = lineCapacity_;   // out of memory: keep what fits
        } else {
            lineCapacity_ = capacity;
        }
    }
    int line = 0;
    int column = 0;
    int widest = 0;
    lineStarts_[0] = 0;
    for (std::size_t i = 0; i < length_; ++i) {
        const char c = text_[i];
        if (c == '\n') {
            widest = column > widest ? column : widest;
            column = 0;
            if (line + 1 < lines) {
                lineStarts_[++line] = i + 1;
            }
        } else if (c == '\t') {
            column = (column / tabWidth_ + 1) * tabWidth_;
        } else if (!is_continuation(c)) {
            column += columns_at(text_, i, length_);
        }
    }
    widest = column > widest ? column : widest;
    lineCount_ = line + 1;
    maxColumns_ = widest;
    if (statesValid_ > lineCount_) {
        statesValid_ = lineCount_;
    }
}

// Makes the tokenizer's start state known for every line up to `line`.
void TextEdit::states_upto(int line) {
    if (language_ == Language::Plain || lineCount_ == 0) {
        return;
    }
    line = line >= lineCount_ ? lineCount_ - 1 : line;
    if (statesValid_ < 1) {
        lineStates_[0] = 0;
        statesValid_ = 1;
    }
    Token tokens[kMaxTokens];
    while (statesValid_ <= line) {
        const int previous = statesValid_ - 1;
        std::uint8_t state = lineStates_[previous];
        tokenize_line(language_, text_ + line_start(previous), line_end(previous) - line_start(previous), state,
                      tokens, kMaxTokens);
        lineStates_[statesValid_++] = state;
    }
}

bool TextEdit::set_text(const char* text) {
    return set_text(text, text ? std::strlen(text) : 0);
}

bool TextEdit::set_text(const char* text, std::size_t length) {
    if (!reserve(length)) {
        return false;
    }
    std::size_t out = 0;
    std::size_t crlfLines = 0;
    for (std::size_t i = 0; i < length; ++i) {
        if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n') {
            ++crlfLines;
            continue;
        }
        text_[out++] = text[i];
    }
    text_[out] = '\0';
    length_ = out;
    crlf_ = crlfLines > 0;

    for (int i = 0; i < editCount_; ++i) {
        std::free(edits_[i].text);
    }
    editCount_ = 0;
    editPos_ = 0;
    savedPos_ = 0;
    lastTyping_ = Typing::None;
    caret_ = 0;
    anchor_ = 0;
    wantColumn_ = -1;
    top_ = 0;
    scrollX_ = 0;
    statesValid_ = 0;

    // Indented with tabs or with spaces, by the lines' majority.
    int tabs = 0;
    int spaces = 0;
    for (std::size_t i = 0; i < length_; ++i) {
        if (i == 0 || text_[i - 1] == '\n') {
            tabs += text_[i] == '\t';
            spaces += text_[i] == ' ' && i + 1 < length_ && text_[i + 1] == ' ';
        }
    }
    useTabs_ = language_ == Language::Make || tabs > spaces;

    rebuild_lines();
    update_scroll_bars();
    invalidate();
    if (on_caret) {
        on_caret();
    }
    return true;
}

TextEdit& TextEdit::set_language(Language language) {
    language_ = language;
    statesValid_ = 0;
    if (language == Language::Make) {
        useTabs_ = true;
    }
    invalidate();
    return *this;
}

TextEdit& TextEdit::set_line_numbers(bool show) {
    lineNumbers_ = show;
    update_scroll_bars();
    invalidate();
    return *this;
}

TextEdit& TextEdit::set_tab_width(int columns) {
    tabWidth_ = clamp(columns, 1, 16);
    rebuild_lines();
    update_scroll_bars();
    invalidate();
    return *this;
}

void TextEdit::set_saved() {
    savedPos_ = editPos_;
    lastTyping_ = Typing::None;
}

// ---- positions -----------------------------------------------------------------

std::size_t TextEdit::line_end(int line) const {
    return line + 1 < lineCount_ ? lineStarts_[line + 1] - 1 : length_;
}

int TextEdit::line_of(std::size_t offset) const {
    int low = 0;
    int high = lineCount_ - 1;
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        if (lineStarts_[middle] <= offset) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    return low;
}

int TextEdit::column_of(std::size_t offset) const {
    const std::size_t start = line_start(line_of(offset));
    int column = 0;
    for (std::size_t i = start; i < offset && i < length_; ++i) {
        const char c = text_[i];
        if (c == '\t') {
            column = (column / tabWidth_ + 1) * tabWidth_;
        } else if (!is_continuation(c)) {
            column += columns_at(text_, i, length_);
        }
    }
    return column;
}

std::size_t TextEdit::offset_at(int line, int column) const {
    line = clamp(line, 0, lineCount_ - 1);
    std::size_t i = line_start(line);
    const std::size_t end = line_end(line);
    int at = 0;
    while (i < end && at < column) {
        const int next = text_[i] == '\t' ? (at / tabWidth_ + 1) * tabWidth_ : at + columns_at(text_, i, end);
        if (next > column && column - at < next - column) {
            break;   // nearer the start of this character
        }
        at = next;
        i = next_char(i);
    }
    return i;
}

int TextEdit::caret_line() const {
    return line_of(caret_);
}

int TextEdit::caret_column() const {
    return column_of(caret_);
}

std::size_t TextEdit::next_char(std::size_t offset) const {
    if (offset >= length_) {
        return length_;
    }
    ++offset;
    while (offset < length_ && is_continuation(text_[offset])) {
        ++offset;
    }
    return offset;
}

std::size_t TextEdit::previous_char(std::size_t offset) const {
    if (offset == 0) {
        return 0;
    }
    --offset;
    while (offset > 0 && is_continuation(text_[offset])) {
        --offset;
    }
    return offset;
}

// Ctrl+Left: to the start of the word (or run of punctuation) before.
std::size_t TextEdit::word_left(std::size_t at) const {
    if (at == 0) {
        return 0;
    }
    if (text_[at - 1] == '\n') {
        return at - 1;
    }
    while (at > 0 && is_blank(text_[at - 1])) --at;
    if (at > 0 && is_word(text_[at - 1])) {
        while (at > 0 && is_word(text_[at - 1])) --at;
    } else {
        while (at > 0 && !is_word(text_[at - 1]) && !is_blank(text_[at - 1]) && text_[at - 1] != '\n') --at;
    }
    return at;
}

// Ctrl+Right: past the word (or punctuation) and the blanks after it.
std::size_t TextEdit::word_right(std::size_t at) const {
    if (at >= length_) {
        return length_;
    }
    if (text_[at] == '\n') {
        return at + 1;
    }
    if (is_word(text_[at])) {
        while (at < length_ && is_word(text_[at])) ++at;
    } else {
        while (at < length_ && !is_word(text_[at]) && !is_blank(text_[at]) && text_[at] != '\n') ++at;
    }
    while (at < length_ && is_blank(text_[at])) ++at;
    return at;
}

// ---- editing -------------------------------------------------------------------

bool TextEdit::raw_insert(std::size_t at, const char* text, std::size_t length) {
    if (!reserve(length_ + length)) {
        return false;
    }
    const int line = line_of(at);
    std::memmove(text_ + at + length, text_ + at, length_ - at + 1);
    std::memcpy(text_ + at, text, length);
    length_ += length;
    statesValid_ = statesValid_ > line + 1 ? line + 1 : statesValid_;
    rebuild_lines();
    return true;
}

void TextEdit::raw_delete(std::size_t at, std::size_t length) {
    const int line = line_of(at);
    std::memmove(text_ + at, text_ + at + length, length_ - at - length + 1);
    length_ -= length;
    statesValid_ = statesValid_ > line + 1 ? line + 1 : statesValid_;
    rebuild_lines();
}

void TextEdit::drop_redo() {
    for (int i = editPos_; i < editCount_; ++i) {
        std::free(edits_[i].text);
    }
    editCount_ = editPos_;
    if (savedPos_ > editPos_) {
        savedPos_ = -1;
    }
}

// Keeps an undo record of an edit about to happen; with `merge`, typing
// joins the record before it when they touch.
bool TextEdit::record(std::size_t at, const char* text, std::size_t length, bool insert, bool merge) {
    if (merge && editPos_ == editCount_ && editPos_ > 0 && editPos_ != savedPos_) {
        Edit& last = edits_[editPos_ - 1];
        const bool append = insert && last.insert && last.at + last.length == at;
        const bool backspace = !insert && !last.insert && at + length == last.at;
        const bool forward = !insert && !last.insert && at == last.at;
        if (append || backspace || forward) {
            char* joined = static_cast<char*>(std::malloc(last.length + length));
            if (joined) {
                if (backspace) {
                    std::memcpy(joined, text, length);
                    std::memcpy(joined + length, last.text, last.length);
                    last.at = at;
                } else {
                    std::memcpy(joined, last.text, last.length);
                    std::memcpy(joined + last.length, text, length);
                }
                std::free(last.text);
                last.text = joined;
                last.length += length;
                return true;
            }
        }
    }
    if (merge) {
        ++group_;   // could not join: a step of its own
    }
    drop_redo();
    if (editCount_ >= kMaxEdits) {
        for (int i = 0; i < kDropEdits; ++i) {
            std::free(edits_[i].text);
        }
        std::memmove(edits_, edits_ + kDropEdits, sizeof(Edit) * (editCount_ - kDropEdits));
        editCount_ -= kDropEdits;
        editPos_ -= kDropEdits;
        savedPos_ = savedPos_ >= kDropEdits ? savedPos_ - kDropEdits : -1;
    }
    if (editCount_ >= editCapacity_) {
        const int capacity = editCapacity_ < 64 ? 64 : editCapacity_ * 2;
        auto* grown = static_cast<Edit*>(std::realloc(edits_, sizeof(Edit) * capacity));
        if (!grown) {
            return false;
        }
        edits_ = grown;
        editCapacity_ = capacity;
    }
    char* copy = static_cast<char*>(std::malloc(length ? length : 1));
    if (!copy) {
        return false;
    }
    std::memcpy(copy, text, length);
    edits_[editCount_++] = { at, length, copy, insert, group_, caret_, anchor_ };
    editPos_ = editCount_;
    return true;
}

void TextEdit::replace(std::size_t from, std::size_t to, const char* text, std::size_t length, Typing typing) {
    if (readOnly_ || (from == to && length == 0)) {
        return;
    }
    const bool merge = typing != Typing::None && typing == lastTyping_ && !(typing == Typing::Insert && to > from);
    if (!merge) {
        ++group_;
    }
    if (to > from) {
        record(from, text_ + from, to - from, false, merge);
        raw_delete(from, to - from);
    }
    if (length > 0) {
        record(from, text, length, true, merge && to == from);
        if (!raw_insert(from, text, length)) {
            length = 0;
        }
    }
    lastTyping_ = typing;
    caret_ = from + length;
    anchor_ = caret_;
    text_changed();
}

void TextEdit::text_changed() {
    wantColumn_ = -1;
    caret_ = caret_ > length_ ? length_ : caret_;
    anchor_ = anchor_ > length_ ? length_ : anchor_;
    ensure_caret_visible();
    invalidate();
    if (on_change) {
        on_change();
    }
    if (on_caret) {
        on_caret();
    }
}

void TextEdit::replace_selection(const char* text, std::size_t length) {
    replace(selection_start(), selection_end(), text, length, Typing::None);
}

bool TextEdit::undo() {
    if (editPos_ == 0) {
        return false;
    }
    const std::uint32_t group = edits_[editPos_ - 1].group;
    std::size_t caret = 0;
    std::size_t anchor = 0;
    while (editPos_ > 0 && edits_[editPos_ - 1].group == group) {
        const Edit& edit = edits_[--editPos_];
        if (edit.insert) {
            raw_delete(edit.at, edit.length);
        } else {
            raw_insert(edit.at, edit.text, edit.length);
        }
        caret = edit.caretBefore;
        anchor = edit.anchorBefore;
    }
    caret_ = caret;
    anchor_ = anchor;
    lastTyping_ = Typing::None;
    text_changed();
    return true;
}

bool TextEdit::redo() {
    if (editPos_ >= editCount_) {
        return false;
    }
    const std::uint32_t group = edits_[editPos_].group;
    std::size_t caret = 0;
    while (editPos_ < editCount_ && edits_[editPos_].group == group) {
        const Edit& edit = edits_[editPos_++];
        if (edit.insert) {
            raw_insert(edit.at, edit.text, edit.length);
            caret = edit.at + edit.length;
        } else {
            raw_delete(edit.at, edit.length);
            caret = edit.at;
        }
    }
    caret_ = caret;
    anchor_ = caret;
    lastTyping_ = Typing::None;
    text_changed();
    return true;
}

// Without a selection, cut and copy take the caret's whole line.
void TextEdit::copy() const {
    if (has_selection()) {
        clipboard_set(text_ + selection_start(), selection_end() - selection_start());
        return;
    }
    const int line = line_of(caret_);
    const std::size_t end = line + 1 < lineCount_ ? line_start(line + 1) : length_;
    clipboard_set(text_ + line_start(line), end - line_start(line));
}

void TextEdit::cut() {
    if (readOnly_) {
        return;
    }
    copy();
    if (has_selection()) {
        replace_selection("", 0);
        return;
    }
    const int line = line_of(caret_);
    const std::size_t end = line + 1 < lineCount_ ? line_start(line + 1) : length_;
    replace(line_start(line), end, "", 0, Typing::None);
}

void TextEdit::paste() {
    std::size_t length = 0;
    const char* text = clipboard_text(&length);
    if (length > 0) {
        replace_selection(text, length);
    }
}

// Enter: a new line with this one's indent, one more after an opening
// bracket (or a Python ':'), and a closing bracket right after the caret
// moved to a line of its own.
void TextEdit::newline() {
    const std::size_t from = selection_start();
    const std::size_t to = selection_end();
    const int line = line_of(from);
    const std::size_t start = line_start(line);
    std::size_t indentEnd = start;
    while (indentEnd < from && is_blank(text_[indentEnd])) ++indentEnd;
    const std::size_t indentLength = indentEnd - start;

    std::size_t before = from;
    while (before > start && is_blank(text_[before - 1])) --before;
    const char opener = before > start ? text_[before - 1] : '\0';
    const bool codeLike = language_ != Language::Plain && language_ != Language::Markdown;
    const bool open = codeLike && (opener == '{' || opener == '(' || opener == '[' ||
                                   (opener == ':' && language_ == Language::Python));
    const char after = to < length_ ? text_[to] : '\0';
    const bool split = open && ((opener == '{' && after == '}') || (opener == '(' && after == ')') ||
                                (opener == '[' && after == ']'));

    const std::size_t unit = useTabs_ ? 1 : static_cast<std::size_t>(tabWidth_);
    const std::size_t total = 1 + indentLength + (open ? unit : 0) + (split ? 1 + indentLength : 0);
    char* text = static_cast<char*>(std::malloc(total));
    if (!text) {
        return;
    }
    std::size_t n = 0;
    text[n++] = '\n';
    std::memcpy(text + n, text_ + start, indentLength);
    n += indentLength;
    if (open) {
        for (std::size_t i = 0; i < unit; ++i) text[n++] = useTabs_ ? '\t' : ' ';
    }
    const std::size_t caretAt = n;
    if (split) {
        text[n++] = '\n';
        std::memcpy(text + n, text_ + start, indentLength);
        n += indentLength;
    }
    replace(from, to, text, n, Typing::None);
    std::free(text);
    caret_ = from + caretAt;
    anchor_ = caret_;
    caret_moved();
}

// Tab and Shift+Tab on the lines of the selection (or the caret's line).
void TextEdit::indent_lines(bool outdent) {
    if (readOnly_) {
        return;
    }
    const int first = line_of(selection_start());
    int last = line_of(selection_end());
    if (last > first && selection_end() == line_start(last)) {
        --last;   // a selection ending at a line's start leaves that line alone
    }
    const std::size_t from = line_start(first);
    const std::size_t to = line_end(last);
    const std::size_t unit = useTabs_ ? 1 : static_cast<std::size_t>(tabWidth_);
    const std::size_t capacity = (to - from) + static_cast<std::size_t>(last - first + 1) * unit + 1;
    char* text = static_cast<char*>(std::malloc(capacity));
    if (!text) {
        return;
    }
    std::size_t n = 0;
    std::size_t removedOnCaretLine = 0;
    const int caretLine = line_of(caret_);
    for (int line = first; line <= last; ++line) {
        std::size_t i = line_start(line);
        const std::size_t end = line_end(line);
        if (outdent) {
            std::size_t removed = 0;
            if (i < end && text_[i] == '\t') {
                removed = 1;
            } else {
                while (removed < static_cast<std::size_t>(tabWidth_) && i + removed < end && text_[i + removed] == ' ') {
                    ++removed;
                }
            }
            if (line == caretLine) {
                removedOnCaretLine = removed;
            }
            i += removed;
        } else if (i < end) {
            for (std::size_t k = 0; k < unit; ++k) text[n++] = useTabs_ ? '\t' : ' ';
        }
        std::memcpy(text + n, text_ + i, end - i);
        n += end - i;
        if (line < last) {
            text[n++] = '\n';
        }
    }
    const bool selecting = has_selection();
    const std::size_t caretBefore = caret_;
    const std::size_t caretLineStart = line_start(caretLine);
    replace(from, to, text, n, Typing::None);
    std::free(text);
    if (selecting) {
        anchor_ = from;
        caret_ = from + n;
    } else {
        // The caret stays on its character.
        std::size_t column = caretBefore - caretLineStart;
        if (outdent) {
            column = column > removedOnCaretLine ? column - removedOnCaretLine : 0;
        } else if (line_end(caretLine) > caretLineStart) {
            column += unit;
        }
        caret_ = caretLineStart + column;
        anchor_ = caret_;
    }
    caret_moved();
}

// ---- caret and scrolling ---------------------------------------------------------

void TextEdit::move_caret(std::size_t to, bool extend, bool keepColumn) {
    caret_ = to > length_ ? length_ : to;
    if (!extend) {
        anchor_ = caret_;
    }
    if (!keepColumn) {
        wantColumn_ = -1;
    }
    lastTyping_ = Typing::None;
    caret_moved();
}

void TextEdit::caret_moved() {
    ensure_caret_visible();
    invalidate();
    if (on_caret) {
        on_caret();
    }
}

void TextEdit::select(std::size_t anchor, std::size_t caret) {
    anchor_ = anchor > length_ ? length_ : anchor;
    caret_ = caret > length_ ? length_ : caret;
    wantColumn_ = -1;
    lastTyping_ = Typing::None;
    caret_moved();
}

void TextEdit::select_all() {
    select(0, length_);
}

void TextEdit::go_to_line(int line) {
    const std::size_t at = line_start(clamp(line, 0, lineCount_ - 1));
    select(at, at);
}

int TextEdit::char_width() const {
    const int advance = theme().fontMono().glyph('M').advance;
    return advance > 0 ? advance : 8;
}

int TextEdit::line_height() const {
    return theme().fontMono().line_height() + 4;
}

int TextEdit::gutter_width() const {
    if (!lineNumbers_) {
        return 0;
    }
    const int count = digits(lineCount_);
    return (count < 3 ? 3 : count) * char_width() + 20;
}

int TextEdit::view_width() const {
    return bounds().width - (vbar_.visible() ? theme().scrollBarWidth : 0);
}

int TextEdit::view_height() const {
    return bounds().height - (hbar_.visible() ? theme().scrollBarWidth : 0);
}

int TextEdit::visible_lines() const {
    const int lines = (view_height() - kTopPad) / line_height();
    return lines > 0 ? lines : 1;
}

void TextEdit::update_scroll_bars() {
    const int bar = theme().scrollBarWidth;
    const int width = bounds().width;
    const int height = bounds().height;
    if (width <= 0 || height <= 0) {
        return;
    }
    const int contentWidth = (maxColumns_ + 2) * char_width();
    bool vertical = false;
    bool horizontal = false;
    for (int pass = 0; pass < 2; ++pass) {
        const int viewHeight = height - (horizontal ? bar : 0);
        const int viewWidth = width - (vertical ? bar : 0);
        const int lines = (viewHeight - kTopPad) / line_height();
        vertical = lineCount_ > (lines > 0 ? lines : 1);
        horizontal = contentWidth > viewWidth - text_left();
    }
    vbar_.set_visible(vertical);
    hbar_.set_visible(horizontal);
    if (vertical) {
        vbar_.set_bounds({ width - bar, 0, bar, height - (horizontal ? bar : 0) });
    }
    if (horizontal) {
        hbar_.set_bounds({ text_left(), height - bar, width - text_left() - (vertical ? bar : 0), bar });
    }
    const int maxTop = lineCount_ > visible_lines() ? lineCount_ - visible_lines() : 0;
    top_ = clamp(top_, 0, maxTop);
    const int textWidth = view_width() - text_left();
    const int maxX = contentWidth > textWidth ? contentWidth - textWidth : 0;
    scrollX_ = clamp(scrollX_, 0, maxX);
    vbar_.set_range(lineCount_, visible_lines());
    vbar_.set_value(top_);
    hbar_.set_range(contentWidth, textWidth > 1 ? textWidth : 1);
    hbar_.set_value(scrollX_);
}

void TextEdit::ensure_caret_visible() {
    const int line = line_of(caret_);
    const int lines = visible_lines();
    if (line < top_) {
        top_ = line;
    } else if (line >= top_ + lines) {
        top_ = line - lines + 1;
    }
    const int width = char_width();
    const int x = column_of(caret_) * width;
    const int textWidth = view_width() - text_left();
    if (x < scrollX_) {
        scrollX_ = x - 4 * width > 0 ? x - 4 * width : 0;
    } else if (x + width > scrollX_ + textWidth) {
        scrollX_ = x + width - textWidth + 4 * width;
    }
    update_scroll_bars();
}

void TextEdit::set_top(int line) {
    const int maxTop = lineCount_ > visible_lines() ? lineCount_ - visible_lines() : 0;
    line = clamp(line, 0, maxTop);
    if (line != top_) {
        top_ = line;
        invalidate();
    }
    vbar_.set_value(top_);
}

void TextEdit::set_scroll_x(int x) {
    scrollX_ = x < 0 ? 0 : x;
    update_scroll_bars();
    invalidate();
}

void TextEdit::resized() {
    update_scroll_bars();
}

std::size_t TextEdit::offset_at_point(int x, int y) const {
    const int lineHeight = line_height();
    const int row = y >= kTopPad ? (y - kTopPad) / lineHeight : -1 - (kTopPad - y) / lineHeight;
    const int line = clamp(top_ + row, 0, lineCount_ - 1);
    const int width = char_width();
    int column = (x - text_left() + scrollX_ + width / 2) / width;
    column = column < 0 ? 0 : column;
    return offset_at(line, column);
}

// ---- search ----------------------------------------------------------------------

bool TextEdit::match_at(std::size_t at, const char* needle, std::size_t length, bool matchCase) const {
    if (at + length > length_) {
        return false;
    }
    for (std::size_t i = 0; i < length; ++i) {
        const char a = text_[at + i];
        const char b = needle[i];
        if (matchCase ? a != b : lower(a) != lower(b)) {
            return false;
        }
    }
    return true;
}

bool TextEdit::find(const char* needle, bool forward, bool matchCase) {
    const std::size_t length = needle ? std::strlen(needle) : 0;
    if (length == 0 || length > length_) {
        return false;
    }
    // Forward from the selection's end, backward from just before its start,
    // wrapping around; the selection itself comes last.
    const std::size_t span = length_ - length + 1;   // where a match can start
    const std::size_t start = forward ? selection_end() : selection_start();
    for (std::size_t k = 0; k < span; ++k) {
        const std::size_t at = forward ? (start + k) % span : (start + 2 * span - 1 - k) % span;
        if (match_at(at, needle, length, matchCase)) {
            select(at, at + length);
            return true;
        }
    }
    return false;
}

int TextEdit::set_find_highlight(const char* needle, bool matchCase) {
    std::free(findText_);
    findText_ = nullptr;
    findLength_ = 0;
    const std::size_t length = needle ? std::strlen(needle) : 0;
    int count = 0;
    if (length > 0) {
        findText_ = static_cast<char*>(std::malloc(length + 1));
        if (findText_) {
            std::memcpy(findText_, needle, length + 1);
            findLength_ = length;
            findCase_ = matchCase;
            for (std::size_t i = 0; i + length <= length_; ++i) {
                if (match_at(i, needle, length, matchCase)) {
                    ++count;
                    i += length - 1;
                }
            }
        }
    }
    invalidate();
    return count;
}

// ---- painting ----------------------------------------------------------------------

void TextEdit::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Font& font = t.fontMono();
    const int width = char_width();
    const int lineHeight = line_height();
    const int viewWidth = view_width();
    const int viewHeight = view_height();
    const int gutter = gutter_width();
    const int left = text_left() - scrollX_;
    canvas.fill({ 0, 0, bounds().width, bounds().height }, t.window);

    const int last = top_ + visible_lines() + 1 < lineCount_ ? top_ + visible_lines() + 1 : lineCount_;
    states_upto(last - 1);
    const int caretLine = line_of(caret_);
    const std::size_t selFrom = selection_start();
    const std::size_t selTo = selection_end();
    const int baseline = (lineHeight - font.line_height()) / 2 + font.ascent();
    Canvas area = canvas.clipped({ gutter, 0, viewWidth - gutter, viewHeight });
    Token tokens[kMaxTokens];

    for (int line = top_; line < last; ++line) {
        const int y = kTopPad + (line - top_) * lineHeight;
        const std::size_t start = line_start(line);
        const std::size_t end = line_end(line);

        if (line == caretLine && !has_selection()) {
            canvas.fill({ 0, y, viewWidth, lineHeight }, t.lineHighlight);
        }
        if (gutter > 0) {
            char number[12];
            format_int(number, line + 1);
            canvas.text(gutter - 12 - font.width(number), y + baseline, number, font,
                        line == caretLine ? t.lineNumberCurrent : t.lineNumber);
        }
        if (findText_ && findLength_ > 0) {
            for (std::size_t i = start; i + findLength_ <= end; ++i) {
                if (match_at(i, findText_, findLength_, findCase_)) {
                    const int from = column_of(i);
                    const int to = column_of(i + findLength_);
                    area.fill_rounded({ left + from * width, y + 1, (to - from) * width, lineHeight - 2 }, 3,
                                      t.findMatch);
                    i += findLength_ - 1;
                }
            }
        }
        if (has_selection() && selTo > start && selFrom <= end) {
            const std::size_t a = selFrom > start ? selFrom : start;
            const std::size_t b = selTo < end ? selTo : end;
            const int from = column_of(a);
            const int to = column_of(b);
            const int newline = selTo > end ? width / 2 : 0;   // the line break is selected too
            area.fill({ left + from * width, y, (to - from) * width + newline, lineHeight },
                      focused() ? t.selection : t.selection);
        }

        int count = 0;
        if (language_ != Language::Plain) {
            std::uint8_t state = lineStates_[line];
            count = tokenize_line(language_, text_ + start, end - start, state, tokens, kMaxTokens);
        }
        int token = 0;
        int column = 0;
        for (std::size_t i = start; i < end;) {
            const unsigned char c = static_cast<unsigned char>(text_[i]);
            if (c == '\t') {
                column = (column / tabWidth_ + 1) * tabWidth_;
                ++i;
                continue;
            }
            const int x = left + column * width;
            if (x > viewWidth) {
                break;
            }
            if (x + width > gutter) {
                const std::size_t at = i - start;
                while (token < count && tokens[token].start + tokens[token].length <= at) ++token;
                const Color color =
                    token < count && tokens[token].start <= at ? token_color(tokens[token].kind) : t.text;
                if (c > ' ' && c < 127) {
                    const char glyph[2] = { static_cast<char>(c), '\0' };
                    area.text(x, y + baseline, glyph, font, color);
                } else if (c >= 0x80) {
                    // Any other character, from the font or its fallbacks; a
                    // combining mark takes no column, so it is drawn from where
                    // the character before it ended (its glyph reaches back
                    // over that character by itself), and
                    // bytes that are not UTF-8 show as "?".
                    int bytes = 0;
                    const std::uint32_t cp = decode(text_, i, end, &bytes);
                    char glyph[5] = {};
                    for (int k = 0; k < bytes; ++k) {
                        glyph[k] = text_[i + static_cast<std::size_t>(k)];
                    }
                    if (bytes > 1) {
                        area.text(x, y + baseline, glyph, font, color);
                    } else {
                        area.text(x, y + baseline, "?", font, t.textDisabled);
                    }
                }
            }
            column += c >= 0x80 ? columns_at(text_, i, end) : 1;
            i = next_char(i);
        }
    }

    if (focused() && caretLine >= top_ && caretLine < last) {
        const int x = left + column_of(caret_) * width;
        const int y = kTopPad + (caretLine - top_) * lineHeight;
        area.fill({ x, y + 1, 2, lineHeight - 2 }, t.accent);
    }
}

// ---- input ---------------------------------------------------------------------

bool TextEdit::key_down(const KeyEvent& key) {
    if (key.alt()) {
        return false;
    }
    const bool shift = key.shift();
    const bool ctrl = key.ctrl();
    const int line = line_of(caret_);
    switch (key.key) {
    case std::KeyLeft:
        if (has_selection() && !shift) {
            move_caret(selection_start(), false);
        } else {
            move_caret(ctrl ? word_left(caret_) : previous_char(caret_), shift);
        }
        return true;
    case std::KeyRight:
        if (has_selection() && !shift) {
            move_caret(selection_end(), false);
        } else {
            move_caret(ctrl ? word_right(caret_) : next_char(caret_), shift);
        }
        return true;
    case std::KeyUp:
    case std::KeyDown:
    case std::KeyPageUp:
    case std::KeyPageDown: {
        const bool up = key.key == std::KeyUp || key.key == std::KeyPageUp;
        const bool page = key.key == std::KeyPageUp || key.key == std::KeyPageDown;
        const int step = page ? visible_lines() : 1;
        if (ctrl && !page) {
            set_top(top_ + (up ? -1 : 1));   // Ctrl+Up/Down scroll the view
            return true;
        }
        if (wantColumn_ < 0) {
            wantColumn_ = column_of(caret_);
        }
        const int target = line + (up ? -step : step);
        if (page) {
            set_top(top_ + (up ? -step : step));
        }
        if (target < 0) {
            move_caret(0, shift, true);
        } else if (target >= lineCount_) {
            move_caret(length_, shift, true);
        } else {
            move_caret(offset_at(target, wantColumn_), shift, true);
        }
        return true;
    }
    case std::KeyHome: {
        if (ctrl) {
            move_caret(0, shift);
            return true;
        }
        const std::size_t start = line_start(line);
        std::size_t text = start;
        while (text < line_end(line) && is_blank(text_[text])) ++text;
        move_caret(caret_ == text ? start : text, shift);
        return true;
    }
    case std::KeyEnd:
        move_caret(ctrl ? length_ : line_end(line), shift);
        return true;
    case std::KeyBackspace:
        if (has_selection()) {
            replace_selection("", 0);
        } else if (caret_ > 0) {
            std::size_t from = ctrl ? word_left(caret_) : previous_char(caret_);
            // In an indent of spaces, back to the previous tab stop.
            const std::size_t start = line_start(line);
            bool allSpaces = !ctrl && !useTabs_ && caret_ > start;
            for (std::size_t i = start; allSpaces && i < caret_; ++i) {
                allSpaces = text_[i] == ' ';
            }
            if (allSpaces) {
                const int column = static_cast<int>(caret_ - start);
                from = start + static_cast<std::size_t>(((column - 1) / tabWidth_) * tabWidth_);
            }
            replace(from, caret_, "", 0, Typing::Backspace);
        }
        return true;
    case std::KeyDelete:
        if (shift && !ctrl) {
            cut();
        } else if (has_selection()) {
            replace_selection("", 0);
        } else if (caret_ < length_) {
            replace(caret_, ctrl ? word_right(caret_) : next_char(caret_), "", 0, Typing::Delete);
        }
        return true;
    case std::KeyEnter:
    case std::KeypadEnter:
        if (!readOnly_) {
            newline();
        }
        return true;
    case std::KeyTab:
        if (ctrl) {
            return false;
        }
        if (shift || line_of(selection_start()) != line_of(selection_end())) {
            indent_lines(shift);
        } else if (!readOnly_) {
            if (useTabs_) {
                replace_selection("\t", 1);
            } else {
                const int column = column_of(selection_start());
                const char spaces[] = "                ";
                replace_selection(spaces, static_cast<std::size_t>(tabWidth_ - column % tabWidth_));
            }
        }
        return true;
    case std::KeyInsert:
        if (shift) {
            paste();
            return true;
        }
        if (ctrl) {
            copy();
            return true;
        }
        return false;
    default:
        break;
    }
    if (!ctrl) {
        return false;
    }
    switch (key.key) {
    case std::KeyA: select_all(); return true;
    case std::KeyZ: shift ? redo() : undo(); return true;
    case std::KeyY: redo(); return true;
    case std::KeyX: cut(); return true;
    case std::KeyC: copy(); return true;
    case std::KeyV: paste(); return true;
    case std::KeyD: {
        if (readOnly_) {
            return true;
        }
        // Duplicate the caret's line below it.
        const std::size_t start = line_start(line);
        const std::size_t end = line_end(line);
        const std::size_t column = caret_ - start;
        char* copyText = static_cast<char*>(std::malloc(end - start + 1));
        if (copyText) {
            copyText[0] = '\n';
            std::memcpy(copyText + 1, text_ + start, end - start);
            replace(end, end, copyText, end - start + 1, Typing::None);
            std::free(copyText);
            move_caret(end + 1 + column, false);
        }
        return true;
    }
    default:
        return false;
    }
}

bool TextEdit::char_typed(const char* text) {
    if (!readOnly_) {
        replace(selection_start(), selection_end(), text, std::strlen(text), Typing::Insert);
    }
    return true;
}

void TextEdit::mouse_down(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    const std::size_t at = offset_at_point(mouse.x, mouse.y);
    if (mouse.clicks >= 3) {
        const int line = line_of(at);
        dragFrom_ = line_start(line);
        dragTo_ = line + 1 < lineCount_ ? line_start(line + 1) : length_;
        dragMode_ = 3;
        select(dragFrom_, dragTo_);
        return;
    }
    if (mouse.clicks == 2) {
        std::size_t from = at;
        std::size_t to = at;
        while (from > 0 && is_word(text_[from - 1])) --from;
        while (to < length_ && is_word(text_[to])) ++to;
        if (from == to) {
            to = next_char(at);
        }
        dragFrom_ = from;
        dragTo_ = to;
        dragMode_ = 2;
        select(from, to);
        return;
    }
    const bool shift = window() && (window()->key_held(std::KeyLeftShift) || window()->key_held(std::KeyRightShift));
    dragMode_ = 1;
    move_caret(at, shift);
}

void TextEdit::mouse_move(const MouseEvent& mouse) {
    if (dragMode_ == 0 || !(mouse.buttons & MouseLeft) || !pressed_capture()) {
        return;
    }
    if (mouse.y < 0) {
        set_top(top_ - 1);
    } else if (mouse.y > view_height()) {
        set_top(top_ + 1);
    }
    const std::size_t at = offset_at_point(mouse.x, mouse.y);
    if (dragMode_ == 1) {
        move_caret(at, true);
        return;
    }
    std::size_t from = at;
    std::size_t to = at;
    if (dragMode_ == 2) {
        while (from > 0 && is_word(text_[from - 1])) --from;
        while (to < length_ && is_word(text_[to])) ++to;
    } else {
        const int line = line_of(at);
        from = line_start(line);
        to = line + 1 < lineCount_ ? line_start(line + 1) : length_;
    }
    if (from < dragFrom_) {
        anchor_ = dragTo_;
        caret_ = from;
    } else {
        anchor_ = dragFrom_;
        caret_ = to > dragTo_ ? to : dragTo_;
    }
    caret_moved();
}

void TextEdit::mouse_up(const MouseEvent&) {
    dragMode_ = 0;
}

bool TextEdit::wheel(int delta) {
    set_top(top_ - delta * 3);
    return true;
}

}
