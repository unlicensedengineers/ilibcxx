#pragma once

// A multi-line text editor control: the body of a notepad or a code view.
// Monospaced (theme().fontMono()), with line numbers, the caret's line
// marked, syntax colours (ui/syntax.hpp), selection by keys and mouse,
// undo/redo, cut/copy/paste (ui/clipboard.hpp) and search.
//
// Keys: arrows (Ctrl: by word), Home (first non-blank, then column 0), End,
// Ctrl+Home/End, Page Up/Down, Shift with any of them selects; Backspace and
// Delete (Ctrl: a word); Enter keeps the line's indent; Tab and Shift+Tab
// indent or outdent (every selected line when the selection spans lines);
// Ctrl+A, Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z, Ctrl+X/C/V, Ctrl+D duplicates the
// line. Mouse: click, drag, double click a word, triple click a line, wheel.
//
// The text is UTF-8 with '\n' lines; "\r\n" is read as '\n' and remembered
// (crlf()) so a file can be written back the way it came. Every character is
// drawn (from the font or its fallbacks); a wide one (Chinese, Japanese,
// Korean, emoji) takes two columns, a combining mark none.

#include <cstddef.hpp>
#include <cstdint.hpp>
#include <ui/controls.hpp>
#include <ui/syntax.hpp>

namespace ui {

class TextEdit : public Control {
public:
    explicit TextEdit(Window* window);
    explicit TextEdit(Control* parent);
    ~TextEdit() override;

    // Replaces the text (copied), clears undo and the modified mark, puts the
    // caret at the start and guesses use_tabs(). False when out of memory.
    bool set_text(const char* text, std::size_t length);
    bool set_text(const char* text);
    // The whole text, NUL-terminated ('\n' lines).
    const char* text() const { return text_ ? text_ : ""; }
    std::size_t length() const { return length_; }
    // Whether the text came with "\r\n" lines (set_text); kept for saving.
    bool crlf() const { return crlf_; }
    void set_crlf(bool crlf) { crlf_ = crlf; }

    TextEdit& set_language(Language language);
    Language language() const { return language_; }
    TextEdit& set_line_numbers(bool show);
    TextEdit& set_read_only(bool readOnly) { readOnly_ = readOnly; return *this; }
    bool read_only() const { return readOnly_; }
    // Columns per tab stop (1-16; 4 by default).
    TextEdit& set_tab_width(int columns);
    // Tab inserts a tab character (true) or spaces up to the next stop.
    TextEdit& set_use_tabs(bool useTabs) { useTabs_ = useTabs; return *this; }
    bool use_tabs() const { return useTabs_; }

    // Changed since set_text or the last set_saved (undo back to it: not).
    bool modified() const { return editPos_ != savedPos_; }
    void set_saved();

    int line_count() const { return lineCount_; }
    // The caret's line and column (0-based; tabs count to their stop).
    int caret_line() const;
    int caret_column() const;
    std::size_t caret() const { return caret_; }
    bool has_selection() const { return caret_ != anchor_; }
    std::size_t selection_start() const { return caret_ < anchor_ ? caret_ : anchor_; }
    std::size_t selection_end() const { return caret_ < anchor_ ? anchor_ : caret_; }
    // Selects from `anchor` to `caret` (byte offsets) and scrolls to the caret.
    void select(std::size_t anchor, std::size_t caret);
    void select_all();
    // Puts the caret at the start of `line` (0-based) and scrolls to it.
    void go_to_line(int line);
    // Replaces the selection (or inserts at the caret); one undo step.
    void replace_selection(const char* text, std::size_t length);

    // Selects the next match of `needle` after the selection (before it when
    // !forward), wrapping around. False when there is none.
    bool find(const char* needle, bool forward = true, bool matchCase = false);
    // Marks every match of `needle` (null or "" clears). Returns how many.
    int set_find_highlight(const char* needle, bool matchCase = false);

    bool can_undo() const { return editPos_ > 0; }
    bool can_redo() const { return editPos_ < editCount_; }
    bool undo();
    bool redo();
    void cut();
    void copy() const;
    void paste();

    // The text changed (typing, undo, paste, ...; not set_text).
    Callback<void()> on_change;
    // The caret or the selection moved.
    Callback<void()> on_caret;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    bool char_typed(const char* text) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_move(const MouseEvent& mouse) override;
    void mouse_up(const MouseEvent& mouse) override;
    bool wheel(int delta) override;
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    void resized() override;

private:
    // One undo record: `length` bytes at `at` were inserted or deleted.
    struct Edit {
        std::size_t at;
        std::size_t length;
        char* text;
        bool insert;
        std::uint32_t group;
        std::size_t caretBefore;
        std::size_t anchorBefore;
    };
    // What the last edit was, for merging typing into one undo step.
    enum class Typing : std::uint8_t { None, Insert, Backspace, Delete };

    void init();
    bool reserve(std::size_t length);
    void rebuild_lines();
    void states_upto(int line);
    int line_of(std::size_t offset) const;
    std::size_t line_start(int line) const { return lineStarts_[line]; }
    std::size_t line_end(int line) const;
    int column_of(std::size_t offset) const;
    std::size_t offset_at(int line, int column) const;
    std::size_t next_char(std::size_t offset) const;
    std::size_t previous_char(std::size_t offset) const;
    std::size_t word_left(std::size_t offset) const;
    std::size_t word_right(std::size_t offset) const;

    // Edits that go to undo: delete [from, to) and insert `text` there.
    void replace(std::size_t from, std::size_t to, const char* text, std::size_t length, Typing typing);
    bool raw_insert(std::size_t at, const char* text, std::size_t length);
    void raw_delete(std::size_t at, std::size_t length);
    bool record(std::size_t at, const char* text, std::size_t length, bool insert, bool merge);
    void drop_redo();
    void text_changed();
    void indent_lines(bool outdent);
    void newline();

    void move_caret(std::size_t to, bool extend, bool keepColumn = false);
    void caret_moved();
    void ensure_caret_visible();
    void update_scroll_bars();
    void set_top(int line);
    void set_scroll_x(int x);
    std::size_t offset_at_point(int x, int y) const;
    bool match_at(std::size_t at, const char* needle, std::size_t length, bool matchCase) const;

    int char_width() const;
    int line_height() const;
    int gutter_width() const;
    int text_left() const { return gutter_width() + 8; }
    int view_width() const;
    int view_height() const;
    int visible_lines() const;

    ScrollBar vbar_;
    ScrollBar hbar_;

    char* text_ = nullptr;          // length_ bytes and a NUL
    std::size_t length_ = 0;
    std::size_t capacity_ = 0;
    std::size_t* lineStarts_ = nullptr;
    std::uint8_t* lineStates_ = nullptr;   // the tokenizer's state at each line's start
    int lineCount_ = 0;
    int lineCapacity_ = 0;
    int statesValid_ = 0;           // lines whose start state is known
    int maxColumns_ = 0;

    std::size_t caret_ = 0;
    std::size_t anchor_ = 0;
    int wantColumn_ = -1;           // the column Up/Down aim for
    int top_ = 0;                   // first visible line
    int scrollX_ = 0;               // pixels of text hidden on the left
    int dragMode_ = 0;              // 1 char, 2 word, 3 line while the mouse is down
    std::size_t dragFrom_ = 0;      // the word or line first clicked
    std::size_t dragTo_ = 0;

    Edit* edits_ = nullptr;
    int editCount_ = 0;             // records kept (redo included)
    int editPos_ = 0;               // records applied
    int editCapacity_ = 0;
    int savedPos_ = 0;              // editPos_ when last saved (-1: unreachable)
    std::uint32_t group_ = 0;
    Typing lastTyping_ = Typing::None;

    char* findText_ = nullptr;      // set_find_highlight's needle
    std::size_t findLength_ = 0;
    bool findCase_ = false;

    Language language_ = Language::Plain;
    int tabWidth_ = 4;
    bool useTabs_ = false;
    bool lineNumbers_ = true;
    bool readOnly_ = false;
    bool crlf_ = false;
};

}
