#include <ui/shadow.hpp>
#include <ui/dialogs.hpp>

#include <cstring.hpp>
#include <instantos/paths.h>
#include <memory.hpp>

namespace ui {

namespace {

constexpr int kCardPadding = 16;
constexpr int kButtonWidth = 96;
constexpr int kMaxEntries = 1024;
constexpr std::uint64_t kFail = static_cast<std::uint64_t>(-1);

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

int compare_folded(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        const char x = lower(*a);
        const char y = lower(*b);
        if (x != y) {
            return x < y ? -1 : 1;
        }
    }
    return *a ? 1 : *b ? -1 : 0;
}

void copy_text(char* out, std::size_t size, const char* text) {
    std::size_t i = 0;
    for (; text && text[i] && i + 1 < size; ++i) {
        out[i] = text[i];
    }
    out[i] = '\0';
}

void append_text(char* out, std::size_t size, const char* text) {
    std::size_t at = std::strlen(out);
    for (std::size_t i = 0; text[i] && at + 1 < size; ++i) {
        out[at++] = text[i];
    }
    out[at] = '\0';
}

bool is_folder(const char* path) {
    std::Stat st = {};
    return std::stat(path, &st) != kFail && (st.st_mode & 0170000) == 0040000;
}

}  // namespace

// ---- Sheet -----------------------------------------------------------------------

Sheet::Sheet(Window* window) : Control(window) {
    set_visible(false);
}

void Sheet::open_sheet(Size card) {
    Window* w = window();
    cardSize_ = card;
    previousFocus_ = w->focused_control();
    previousDefault_ = w->default_button();
    previousCancel_ = w->cancel_button();
    const Size size = w->client_size();
    set_bounds({ 0, 0, size.width, size.height });
    set_anchor(AnchorAll);
    resized();
    set_visible(true);
    w->set_modal(this);
    invalidate();
}

void Sheet::close_sheet() {
    Window* w = window();
    set_visible(false);
    w->set_modal(nullptr);
    // The page under the sheet may have been built again meanwhile (a resize).
    w->set_default_button(w->holds(previousDefault_) ? previousDefault_ : nullptr);
    w->set_cancel_button(w->holds(previousCancel_) ? previousCancel_ : nullptr);
    w->focus(w->holds(previousFocus_) ? previousFocus_ : nullptr);
}

void Sheet::resized() {
    const int width = bounds().width;
    const int height = bounds().height;
    int cardWidth = cardSize_.width < width - 32 ? cardSize_.width : width - 32;
    int cardHeight = cardSize_.height < height - 32 ? cardSize_.height : height - 32;
    cardWidth = cardWidth > 0 ? cardWidth : 0;
    cardHeight = cardHeight > 0 ? cardHeight : 0;
    card_ = { (width - cardWidth) / 2, (height - cardHeight) / 2, cardWidth, cardHeight };
    place();
}

// The design's dialog (Figma "Dialog · …"): the scrim, the card on the
// overlay colours with its two shadows (56/24 at 14 %, 6/2 at 8 %), radius
// 12, and the actions' band.
void Sheet::paint(Canvas& canvas) {
    const Theme& t = theme();
    canvas.fill({ 0, 0, bounds().width, bounds().height }, t.scrim);
    const Color shadow = t.dark ? Color { 0, 0, 0, 255 } : Color { 0x17, 0x0f, 0x0b, 255 };
    draw_drop_shadow(canvas, card_, 12, 56, 24, shadow, 0.14f);
    draw_drop_shadow(canvas, card_, 12, 6, 2, shadow, 0.08f);
    canvas.fill_rounded(card_, 12, t.color("overlay/bg", t.window));
    if (footer_ > 0) {
        const Rect band = { card_.x, card_.bottom() - footer_, card_.width, footer_ };
        canvas.fill_rounded(band, 12, t.color("bg/chrome", t.canvas));
        canvas.fill({ band.x, band.y, band.width, 12 }, t.color("bg/chrome", t.canvas));
        canvas.fill({ band.x, band.y, band.width, 1 }, t.color("overlay/border", t.border));
    }
    canvas.frame(card_, t.color("overlay/border", t.border), 1, 12);
}

// ---- MessageSheet ------------------------------------------------------------------

MessageSheet::MessageSheet(Window* window)
    : Sheet(window), title_(this), message_(this), first_(this), second_(this), third_(this) {
    title_.set_font(&theme().fontTitle());
    message_.set_color(&ui::Theme::textDim);
    first_.on_click = [this] { choose(0); };
    second_.on_click = [this] { choose(1); };
    third_.on_click = [this] { choose(2); };
}

void MessageSheet::show(const char* title, const char* message, const char* first, const char* second,
                        const char* third) {
    title_.set_text(title);
    message_.set_text(message);
    const char* labels[3] = { first, second, third };
    count_ = 0;
    for (int i = 0; i < 3; ++i) {
        const bool used = labels[i] != nullptr && (i == 0 || labels[i - 1] != nullptr);
        buttons_[i]->set_visible(used);
        if (used) {
            buttons_[i]->set_text(labels[i]);
            ++count_;
        }
    }
    const Theme& t = theme();
    int width = t.font().width(message) + 2 * 24;
    const int titleWidth = t.fontTitle().width(title) + 2 * 24;
    width = titleWidth > width ? titleWidth : width;
    width = width < 380 ? 380 : width > 600 ? 600 : width;
    open_sheet({ width, 140 });
    Window* w = window();
    w->set_default_button(buttons_[0]);
    w->set_cancel_button(buttons_[count_ > 0 ? count_ - 1 : 0]);
    w->focus(buttons_[0]);
}

void MessageSheet::place() {
    const Theme& t = theme();
    const Rect c = card();
    const int pad = 20;
    title_.set_bounds({ c.x + pad, c.y + 16, c.width - 2 * pad, 22 });
    message_.set_bounds({ c.x + pad, c.y + 44, c.width - 2 * pad, 20 });
    int widths[3] = {};
    int total = 0;
    for (int i = 0; i < count_; ++i) {
        const int text = t.font().width(buttons_[i]->text()) + 32;
        widths[i] = text > 88 ? text : 88;
        total += widths[i] + (i > 0 ? t.spacing : 0);
    }
    int x = c.right() - pad - total;
    const int y = c.bottom() - pad - t.controlHeight;
    for (int i = 0; i < count_; ++i) {
        buttons_[i]->set_bounds({ x, y, widths[i], t.controlHeight });
        x += widths[i] + t.spacing;
    }
}

void MessageSheet::choose(int index) {
    close_sheet();
    if (on_choice) {
        on_choice(index);
    }
}

// ---- FileDialog ----------------------------------------------------------------------

FileDialog::FileDialog(Window* window)
    : Sheet(window), title_(this), path_(this), list_(this), name_(this), status_(this), cancel_(this, "Cancel"),
      ok_(this, "Open") {
    const Theme& t = theme();
    title_.set_font(&t.fontTitle());
    path_.set_font(&t.fontSmall()).set_color(&ui::Theme::textDim);
    status_.set_font(&t.fontSmall()).set_color(&ui::Theme::textDim);
    name_.set_placeholder("File name");
    load_icons();

    list_.row_text = [this](int row) -> const char* { return row >= 0 && row < count_ ? entries_[row].name : ""; };
    list_.draw_row = [this](Canvas& canvas, int row, const Rect& rect, bool selected) {
        const Theme& theme = ui::theme();
        const Entry& entry = entries_[row];
        const Image& icon = entry.folder ? folderIcon_ : fileIcon_;
        const int x = rect.x + 2 * theme.padding + 4;
        if (icon.valid()) {
            canvas.image(icon, Point { x, rect.y + (rect.height - icon.height()) / 2 });
        }
        const int textX = x + theme.iconSize + theme.spacing;
        canvas.text({ textX, rect.y, rect.right() - textX - theme.padding, rect.height }, entry.name,
                    selected ? theme.fontMedium() : theme.font(),
                    selected && list_.focused() ? theme.selectionText : theme.text);
    };
    list_.on_select = [this](int row) {
        // Picking a file in the list names it (not while the list is refilled).
        if (row >= 0 && row < count_ && !entries_[row].folder && list_.focused()) {
            name_.set_text(entries_[row].name);
        }
    };
    list_.on_activate = [this](int row) { activate(row); };
    name_.on_enter = [this](const char*) { accept(); };
    name_.on_change = [this](const char*) {
        confirm_[0] = '\0';
        status_.set_text("");
    };
    ok_.on_click = [this] { accept(); };
    cancel_.on_click = [this] { cancel(); };
}

FileDialog::~FileDialog() {
    std::free(entries_);
    std::free(scratch_);
}

void FileDialog::show(Mode mode, const char* directory, const char* name) {
    mode_ = mode;
    title_.set_text(mode == Mode::Open ? "Open" : "Save as");
    ok_.set_text(mode == Mode::Open ? "Open" : "Save");
    name_.set_text(name ? name : "");
    status_.set_text("");
    confirm_[0] = '\0';
    if (!read_directory(directory && directory[0] ? directory : "/")) {
        read_directory("/");
    }
    open_sheet({ 600, 440 });
    Window* w = window();
    w->set_default_button(&ok_);
    w->set_cancel_button(&cancel_);
    if (mode == Mode::Save) {
        w->focus(&name_);
        name_.select_all();
    } else {
        w->focus(&list_);
    }
}

bool FileDialog::read_directory(const char* path) {
    if (!entries_) {
        entries_ = static_cast<Entry*>(std::malloc(sizeof(Entry) * kMaxEntries));
        scratch_ = static_cast<std::DirEntry*>(std::malloc(sizeof(std::DirEntry) * kMaxEntries));
        if (!entries_ || !scratch_) {
            return false;
        }
    }
    const std::uint64_t found = std::readdir(path, scratch_, kMaxEntries - 1);
    if (found == kFail) {
        return false;
    }
    count_ = 0;
    if (std::strcmp(path, "/") != 0) {
        copy_text(entries_[count_].name, sizeof(entries_[count_].name), "..");
        entries_[count_++].folder = true;
    }
    for (std::uint64_t i = 0; i < found && count_ < kMaxEntries; ++i) {
        const char* name = scratch_[i].name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) {
            continue;
        }
        Entry& entry = entries_[count_++];
        copy_text(entry.name, sizeof(entry.name), name);
        entry.folder = scratch_[i].type == std::FileType::Directory;
    }
    // ".." first, then folders, then files, each by name.
    const int first = count_ > 0 && std::strcmp(entries_[0].name, "..") == 0 ? 1 : 0;
    for (int i = first + 1; i < count_; ++i) {
        Entry moving = entries_[i];
        int j = i - 1;
        while (j >= first && (entries_[j].folder != moving.folder ? moving.folder
                                                                  : compare_folded(moving.name, entries_[j].name) < 0)) {
            entries_[j + 1] = entries_[j];
            --j;
        }
        entries_[j + 1] = moving;
    }
    copy_text(directory_, sizeof(directory_), path);
    path_.set_text(directory_);
    list_.set_count(count_);
    list_.set_selected(0);
    list_.ensure_visible(0);
    return true;
}

void FileDialog::join(const char* name, char* out, std::size_t size) const {
    if (name[0] == '/') {
        copy_text(out, size, name);
        return;
    }
    copy_text(out, size, directory_);
    if (out[0] == '\0' || out[std::strlen(out) - 1] != '/') {
        append_text(out, size, "/");
    }
    append_text(out, size, name);
}

void FileDialog::up() {
    char parent[512];
    copy_text(parent, sizeof(parent), directory_);
    std::size_t length = std::strlen(parent);
    while (length > 1 && parent[length - 1] == '/') {
        parent[--length] = '\0';
    }
    while (length > 0 && parent[length - 1] != '/') {
        parent[--length] = '\0';
    }
    if (length > 1) {
        parent[length - 1] = '\0';   // no trailing '/'
    }
    if (parent[0] == '\0') {
        copy_text(parent, sizeof(parent), "/");
    }
    read_directory(parent);
}

void FileDialog::activate(int row) {
    if (row < 0 || row >= count_) {
        return;
    }
    const Entry& entry = entries_[row];
    if (std::strcmp(entry.name, "..") == 0) {
        up();
        return;
    }
    if (entry.folder) {
        char path[512];
        join(entry.name, path, sizeof(path));
        if (!read_directory(path)) {
            status_.set_color(&ui::Theme::danger).set_text("That folder cannot be opened");
        }
        return;
    }
    name_.set_text(entry.name);
    accept();
}

void FileDialog::accept() {
    const char* name = name_.text();
    if (name[0] == '\0') {
        const int row = list_.selected();
        if (row >= 0 && row < count_ && (entries_[row].folder || mode_ == Mode::Open)) {
            activate(row);
            return;
        }
        status_.set_color(&ui::Theme::danger).set_text("Type a file name");
        return;
    }
    char full[512];
    join(name, full, sizeof(full));
    if (is_folder(full)) {
        if (read_directory(full)) {
            name_.set_text("");
        }
        return;
    }
    std::Stat st = {};
    const bool exists = std::stat(full, &st) != kFail;
    if (mode_ == Mode::Open && !exists) {
        status_.set_color(&ui::Theme::danger).set_text("There is no file by that name here");
        return;
    }
    if (mode_ == Mode::Save && exists && std::strcmp(confirm_, full) != 0) {
        copy_text(confirm_, sizeof(confirm_), full);
        status_.set_color(&ui::Theme::danger).set_text("It exists already: Save again to replace it");
        return;
    }
    close_sheet();
    if (on_accept) {
        on_accept(full);
    }
}

void FileDialog::cancel() {
    close_sheet();
    if (on_cancel) {
        on_cancel();
    }
}

void FileDialog::load_icons() {
    const Theme& t = theme();
    if (folderIcon_.load_svg(INSTANTOS_ICONS_DIR "folder.svg", t.iconSize, t.iconSize)) {
        folderIcon_.tint(t.kindFolder);
    }
    if (fileIcon_.load_svg(INSTANTOS_ICONS_DIR "file.svg", t.iconSize, t.iconSize)) {
        fileIcon_.tint(t.kindFile);
    }
}

void FileDialog::place() {
    const Theme& t = theme();
    const Rect c = card();
    const int pad = kCardPadding;
    title_.set_bounds({ c.x + pad, c.y + 12, c.width - 2 * pad, 24 });
    path_.set_bounds({ c.x + pad, c.y + 36, c.width - 2 * pad, 18 });
    const int buttonsY = c.bottom() - pad - t.controlHeight;
    const int nameY = buttonsY - t.spacing - t.controlHeight;
    const int listY = c.y + 60;
    list_.set_bounds({ c.x + 8, listY, c.width - 16, nameY - t.spacing - listY });
    name_.set_bounds({ c.x + pad, nameY, c.width - 2 * pad, t.controlHeight });
    ok_.set_bounds({ c.right() - pad - kButtonWidth, buttonsY, kButtonWidth, t.controlHeight });
    cancel_.set_bounds({ c.right() - pad - 2 * kButtonWidth - t.spacing, buttonsY, kButtonWidth, t.controlHeight });
    status_.set_bounds({ c.x + pad, buttonsY, c.width - 3 * pad - 2 * kButtonWidth - t.spacing, t.controlHeight });
}

}
