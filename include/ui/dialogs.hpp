#pragma once

// Dialogs as sheets: a card over the window (dimmed behind it) that holds the
// keyboard until it is answered (Window::set_modal). A sheet is a control of
// the window like any other; make it after the window's other controls (a
// member declared last) so it is drawn over them and gets the mouse first:
//
//     class App : public ui::Window {
//         ui::TextEdit editor_{this};
//         ui::FileDialog files_{this};     // last
//     };
//
// While a sheet is open the app's on_key_down and on_char are not called, Tab
// stays inside it, Enter presses its default button and Escape cancels it.

#include <cstddef.hpp>
#include <cstdint.hpp>
#include <syscall.hpp>
#include <ui/controls.hpp>

namespace ui {

class Sheet : public Control {
public:
    explicit Sheet(Window* window);
    bool is_open() const { return visible(); }

protected:
    // Shows the sheet with a card of `card` (shrunk to fit the window) and
    // makes it modal; close_sheet() gives the focus and the default and
    // cancel buttons back.
    void open_sheet(Size card);
    void close_sheet();
    // Where the card is, in the sheet's coordinates (the whole window).
    const Rect& card() const { return card_; }
    // A band of this height at the card's bottom (the actions, on the
    // chrome colour with a line above), 0 for none.
    void set_footer(int height) { footer_ = height; invalidate(); }
    // Places the sheet's controls in card(); called on open and on resizes.
    virtual void place() {}
    void paint(Canvas& canvas) override;
    void resized() override;

private:
    Size cardSize_ = {};
    Rect card_ = {};
    int footer_ = 0;
    Control* previousFocus_ = nullptr;
    Button* previousDefault_ = nullptr;
    Button* previousCancel_ = nullptr;
};

// A question with up to three answers: "Save changes to notes.txt?" with
// Save, Don't save, Cancel. The first button is the default (Enter), the
// last the cancel one (Escape).
class MessageSheet : public Sheet {
public:
    explicit MessageSheet(Window* window);
    void show(const char* title, const char* message, const char* first, const char* second = nullptr,
              const char* third = nullptr);
    // Another text in the open sheet (a countdown), the focus left alone.
    void set_message(const char* message) { message_.set_text(message); }
    // Closes it as if that button had been pressed (time ran out).
    void choose(int index);

    // The button pressed: 0, 1 or 2.
    Callback<void(int)> on_choice;

protected:
    void place() override;

private:
    Label title_;
    Label message_;
    Button first_;
    Button second_;
    Button third_;
    Button* buttons_[3] = { &first_, &second_, &third_ };
    int count_ = 0;
};

// Choosing a file to open or a name to save as: the folder's entries
// (folders first, ".." to go up), a name field, and Open/Save and Cancel.
// Enter or a double click on a folder opens it. Saving over a file that
// exists asks for a second press.
class FileDialog : public Sheet {
public:
    enum class Mode : std::uint8_t { Open, Save };

    explicit FileDialog(Window* window);
    ~FileDialog() override;
    // Shows `directory` (the root when it cannot be read); `name` fills the
    // name field.
    void show(Mode mode, const char* directory, const char* name = "");

    // The chosen file's absolute path.
    Callback<void(const char*)> on_accept;
    Callback<void()> on_cancel;

protected:
    void place() override;
    void theme_changed() override { load_icons(); }

private:
    void load_icons();

    struct Entry {
        char name[256];
        bool folder;
    };
    bool read_directory(const char* path);
    void activate(int row);
    void accept();
    void cancel();
    void up();
    void join(const char* name, char* out, std::size_t size) const;

    Label title_;
    Label path_;
    ListBox list_;
    TextBox name_;
    Label status_;
    Button cancel_;
    Button ok_;
    Image folderIcon_;
    Image fileIcon_;
    Entry* entries_ = nullptr;
    std::DirEntry* scratch_ = nullptr;
    int count_ = 0;
    char directory_[512] = {};
    char confirm_[512] = {};    // the file a second Save press replaces
    Mode mode_ = Mode::Open;
};

}
