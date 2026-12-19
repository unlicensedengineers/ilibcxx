#include <ui/controls.hpp>
#include <instantos/paths.h>

#include <cstring.hpp>
#include <ui/clipboard.hpp>

namespace ui {

// A password field's dot (TextBox::set_password).
constexpr int kPasswordDot = 10;

namespace {

void copy_text(char* dst, std::size_t size, const char* src) {
    std::size_t i = 0;
    for (; src && src[i] != '\0' && i + 1 < size; ++i) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool word_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

}  // namespace

// ---- the tree ----------------------------------------------------------------

Control::Control(Window* window) : window_(window) {
    if (window->root_) {
        attach(window->root_);
    }
}

Control::Control(Control* parent) : window_(parent->window_) {
    attach(parent);
}

Control::~Control() {
    // Children still attached (declared after their parent) are let go.
    while (firstChild_) {
        Control* child = firstChild_;
        firstChild_ = child->next_;
        child->parent_ = nullptr;
        child->next_ = nullptr;
        child->previous_ = nullptr;
    }
    lastChild_ = nullptr;
    if (parent_) {
        invalidate();
        (previous_ ? previous_->next_ : parent_->firstChild_) = next_;
        (next_ ? next_->previous_ : parent_->lastChild_) = previous_;
    }
    if (window_) {
        window_->forget(this);
    }
}

void Control::bring_to_front() {
    Control* parent = parent_;
    if (!parent || parent->lastChild_ == this) {
        return;
    }
    (previous_ ? previous_->next_ : parent->firstChild_) = next_;
    (next_ ? next_->previous_ : parent->lastChild_) = previous_;
    next_ = nullptr;
    attach(parent);
    invalidate();
}

void Control::attach(Control* parent) {
    parent_ = parent;
    previous_ = parent->lastChild_;
    (previous_ ? previous_->next_ : parent->firstChild_) = this;
    parent->lastChild_ = this;
}

Control& Control::set_bounds(const Rect& bounds) {
    invalidate();
    const bool resizedNow = bounds.width != bounds_.width || bounds.height != bounds_.height;
    bounds_ = bounds;
    record_anchor();
    if (resizedNow) {
        resized();
        layout();
    }
    invalidate();
    return *this;
}

Control& Control::set_anchor(std::uint32_t anchor) {
    anchor_ = anchor;
    record_anchor();
    return *this;
}

Control& Control::set_dock(Dock dock) {
    dock_ = dock;
    if (parent_) {
        parent_->layout();
    }
    return *this;
}

Control& Control::set_visible(bool visible) {
    if (visible != visible_) {
        visible_ = visible;
        if (!visible && window_ && window_->focus_ == this) {
            window_->focus(nullptr);
        }
        if (parent_) {
            window_->invalidate(parent_->window_rect());
            if (dock_ != Dock::None) {
                parent_->layout();
            }
        }
    }
    return *this;
}

Control& Control::set_enabled(bool enabled) {
    if (enabled != enabled_) {
        enabled_ = enabled;
        if (!enabled && window_ && window_->focus_ == this) {
            window_->focus(nullptr);
        }
        invalidate();
    }
    return *this;
}

bool Control::enabled() const {
    return enabled_ && (!parent_ || parent_->enabled());
}

bool Control::focused() const {
    return window_ && window_->focus_ == this && window_->focused();
}

void Control::focus() {
    if (window_ && focusable() && visible_ && enabled()) {
        window_->focus(this);
    }
}

bool Control::hovered() const {
    return window_ && window_->hover_ == this;
}

bool Control::pressed_capture() const {
    return window_ && window_->capture_ == this;
}

void Control::invalidate() {
    invalidate({ 0, 0, bounds_.width, bounds_.height });
}

void Control::invalidate(const Rect& rect) {
    if (window_ && (parent_ || this == window_->root_)) {
        const Rect at = window_rect();
        window_->invalidate(rect.offset(at.x, at.y));
    }
}

Rect Control::window_rect() const {
    Rect rect = bounds_;
    for (const Control* up = parent_; up; up = up->parent_) {
        rect = rect.offset(up->bounds_.x, up->bounds_.y);
    }
    return rect;
}

void Control::record_anchor() {
    if (parent_) {
        rightGap_ = parent_->bounds_.width - bounds_.right();
        bottomGap_ = parent_->bounds_.height - bounds_.bottom();
    }
}

void Control::apply_anchor(const Size& parent) {
    if ((anchor_ & AnchorLeft) && (anchor_ & AnchorRight)) {
        bounds_.width = parent.width - bounds_.x - rightGap_;
    } else if (anchor_ & AnchorRight) {
        bounds_.x = parent.width - rightGap_ - bounds_.width;
    }
    if ((anchor_ & AnchorTop) && (anchor_ & AnchorBottom)) {
        bounds_.height = parent.height - bounds_.y - bottomGap_;
    } else if (anchor_ & AnchorBottom) {
        bounds_.y = parent.height - bottomGap_ - bounds_.height;
    }
    if (bounds_.width < 0) {
        bounds_.width = 0;
    }
    if (bounds_.height < 0) {
        bounds_.height = 0;
    }
}

void Control::layout() {
    Rect free = { 0, 0, bounds_.width, bounds_.height };
    for (Control* child = firstChild_; child; child = child->next_) {
        if (!child->visible_) {
            continue;
        }
        const Rect before = child->bounds_;
        Rect& b = child->bounds_;
        switch (child->dock_) {
        case Dock::Top:
            b = { free.x, free.y, free.width, b.height };
            free.y += b.height;
            free.height -= b.height;
            break;
        case Dock::Bottom:
            b = { free.x, free.bottom() - b.height, free.width, b.height };
            free.height -= b.height;
            break;
        case Dock::Left:
            b = { free.x, free.y, b.width, free.height };
            free.x += b.width;
            free.width -= b.width;
            break;
        case Dock::Right:
            b = { free.right() - b.width, free.y, b.width, free.height };
            free.width -= b.width;
            break;
        case Dock::Fill:
            b = free;
            break;
        case Dock::None:
            child->apply_anchor({ bounds_.width, bounds_.height });
            break;
        }
        if (b.width != before.width || b.height != before.height) {
            child->resized();
        }
        child->layout();
    }
    invalidate();
}

Control* Control::hit(int x, int y) {
    if (!visible_ || !Rect { 0, 0, bounds_.width, bounds_.height }.contains(x, y)) {
        return nullptr;
    }
    for (Control* child = lastChild_; child; child = child->previous_) {
        if (Control* found = child->hit(x - child->bounds_.x, y - child->bounds_.y)) {
            return found;
        }
    }
    return this;
}

void Control::paint_tree(Canvas& canvas) {
    paint(canvas);
    for (Control* child = firstChild_; child; child = child->next_) {
        if (!child->visible_) {
            continue;
        }
        Canvas sub = canvas.sub(child->bounds_);
        if (!sub.clip().empty()) {
            child->paint_tree(sub);
        }
    }
}

void Control::paint(Canvas&) {
}

void Control::theme_changed_tree() {
    theme_changed();
    for (Control* child = firstChild_; child; child = child->next_) {
        child->theme_changed_tree();
    }
}

// ---- Panel, Label ------------------------------------------------------------

void Panel::paint(Canvas& canvas) {
    const Rect all = { 0, 0, bounds().width, bounds().height };
    if (hasBackground_) {
        canvas.fill(all, token_ ? theme().*token_ : background_);
    }
    if (border_) {
        canvas.frame(all, theme().divider);
    }
}

Label::Label(Window* window, const char* text) : Control(window) {
    copy_text(text_, sizeof(text_), text);
}

Label::Label(Control* parent, const char* text) : Control(parent) {
    copy_text(text_, sizeof(text_), text);
}

Label& Label::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    invalidate();
    return *this;
}

void Label::paint(Canvas& canvas) {
    const Color color = !enabled() ? theme().textDisabled : !hasColor_ ? theme().text : token_ ? theme().*token_ : color_;
    canvas.text({ 0, 0, bounds().width, bounds().height }, text_, font_ ? *font_ : theme().font(), color, align_);
}

// ---- Button ------------------------------------------------------------------

Button::Button(Window* window, const char* text) : Control(window) {
    copy_text(text_, sizeof(text_), text);
}

Button::Button(Control* parent, const char* text) : Control(parent) {
    copy_text(text_, sizeof(text_), text);
}

Button& Button::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    invalidate();
    return *this;
}

Button& Button::set_icon(const Image* icon, const Image* disabled) {
    icon_ = icon;
    disabledIcon_ = disabled;
    invalidate();
    return *this;
}

void Button::click() {
    if (enabled() && on_click) {
        on_click();
    }
}

void Button::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect all = { 0, 0, bounds().width, bounds().height };
    const bool isDefault = window() && window()->default_button() == this;
    const Style style = isDefault && style_ == Style::Standard ? Style::Primary : style_;
    const bool down = pressed_ && pressed_capture();
    const bool over = hovered() || down;

    Color face = {};
    Color text = t.text;
    bool fill = true;
    bool outline = false;
    switch (style) {
    case Style::Primary:
        face = down ? t.accentPressed : hovered() ? t.accentHover : t.accent;
        text = t.accentText;
        break;
    case Style::Secondary:
        face = down ? t.controlPressed : t.accentSoft;
        text = t.accent;
        break;
    case Style::Danger:
        face = over ? t.dangerSoft : t.window;
        text = t.danger;
        outline = true;
        break;
    case Style::Ghost:
        face = down ? t.controlPressed : t.controlHover;
        fill = over;
        break;
    case Style::Standard:
        // The design's secondary button: raised, a line around it.
        face = down ? t.controlPressed : hovered() ? t.controlHover : t.subtle;
        outline = true;
        break;
    case Style::Link:
        face = down ? t.controlPressed : t.controlHover;
        fill = over;
        text = t.color("accent/soft-text", t.accent);
        break;
    case Style::Crumb:
        fill = false;
        text = over ? t.text : t.textDim;
        break;
    case Style::OnAccent:
        face = down ? blend(t.accentText, t.accent, 40) : hovered() ? blend(t.accentText, t.accent, 20) : t.accentText;
        text = t.color("accent/soft-text", t.accent);
        break;
    case Style::GhostOnAccent:
        face = blend(t.color("accent/soft-text", t.accent), t.accentText, 40);
        fill = over;
        text = t.accentText;
        break;
    }
    if (!enabled() && style == Style::Primary) {
        // The design's disabled primary: the accent, faded (40 %).
        face = blend(t.window, t.accent, 102);
        text = t.accentText;
    } else if (!enabled()) {
        face = t.subtle;
        text = style == Style::Link || style == Style::Crumb ? t.textDisabled : t.textDim;
        fill = style != Style::Ghost && style != Style::Link && style != Style::Crumb;
        outline = false;
    }
    if (fill) {
        canvas.fill_rounded(all, t.radius, face);
    }
    if (outline) {
        canvas.frame(all, t.border, 1, t.radius);
    }

    const Font& font = (style == Style::Crumb ? t.fontSmallMedium() : t.fontMedium());
    const Image* icon = !enabled() && disabledIcon_ ? disabledIcon_ : icon_;
    if (icon && icon->valid() && text_[0] == '\0') {
        canvas.image(*icon, Point { (all.width - icon->width()) / 2, (all.height - icon->height()) / 2 });
        return;
    }
    if (icon && icon->valid()) {
        // Icon and text from the padding (a toolbar's "New folder"), or
        // centred when the button is wider than they need.
        // A link: the icon at its left edge, 6 to the text (Figma "Rescan").
        const int gap = style == Style::Link ? 6 : t.spacing;
        const int width = icon->width() + gap + font.width(text_);
        const int x = style == Style::Link ? (all.width - width) / 2
                      : width + 2 * t.padding + 4 >= all.width ? t.padding + 2 : (all.width - width) / 2;
        canvas.image(*icon, Point { x, (all.height - icon->height()) / 2 });
        const Rect label = { x + icon->width() + gap, 0, all.width - x - icon->width() - gap, all.height };
        canvas.text(label, text_, font, text, AlignLeft | AlignMiddle);
        return;
    }
    canvas.text(all, text_, font, text, AlignCenter | AlignMiddle);
}

Rect Button::focus_ring(int* radius) const {
    *radius = theme().radius + 4;
    return Rect { 0, 0, bounds().width, bounds().height }.inset(-4);
}

bool Button::key_down(const KeyEvent& key) {
    if (!key.ctrl() && !key.alt() &&
        (key.key == std::KeySpace || key.key == std::KeyEnter || key.key == std::KeypadEnter)) {
        click();
        return true;
    }
    return false;
}

void Button::mouse_down(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft) {
        pressed_ = true;
        invalidate();
    }
}

void Button::mouse_move(const MouseEvent& mouse) {
    if (!pressed_capture()) {
        return;
    }
    // Dragged off it, it pops up; back on, it is pressed again.
    const bool inside = Rect { 0, 0, bounds().width, bounds().height }.contains(mouse.x, mouse.y);
    if (inside != pressed_) {
        pressed_ = inside;
        invalidate();
    }
}

void Button::mouse_up(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    const bool clicked = pressed_ && Rect { 0, 0, bounds().width, bounds().height }.contains(mouse.x, mouse.y);
    pressed_ = false;
    invalidate();
    if (clicked) {
        click();
    }
}

// ---- CheckBox ----------------------------------------------------------------

CheckBox::CheckBox(Window* window, const char* text) : Control(window) {
    copy_text(text_, sizeof(text_), text);
}

CheckBox::CheckBox(Control* parent, const char* text) : Control(parent) {
    copy_text(text_, sizeof(text_), text);
}

CheckBox& CheckBox::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    invalidate();
    return *this;
}

CheckBox& CheckBox::set_checked(bool checked) {
    if (checked != checked_) {
        checked_ = checked;
        invalidate();
        if (on_change) {
            on_change(checked);
        }
    }
    return *this;
}

namespace {

// The box of a check box or the circle of a radio button.
Rect mark_box(const Rect& bounds) {
    const int size = theme().checkSize;
    return { 0, (bounds.height - size) / 2, size, size };
}

void mark_label(Canvas& canvas, const Rect& bounds, const char* text, bool enabled) {
    const Theme& t = theme();
    const int x = t.checkSize + t.padding + 2;
    canvas.text({ x, 0, bounds.width - x, bounds.height }, text, t.font(), enabled ? t.text : t.textDisabled);
}

}  // namespace

void CheckBox::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect box = mark_box(bounds());
    const int radius = 6;
    if (checked_) {
        const Color fill = !enabled() ? t.subtle : hovered() ? t.accentHover : t.accent;
        canvas.fill_rounded(box, radius, fill);
        // The check: a 16-unit glyph centred in the box.
        const Color mark = enabled() ? t.accentText : t.textDisabled;
        const int x = box.x + (box.width - 16) / 2;
        const int y = box.y + (box.height - 16) / 2;
        canvas.line({ x + 3, y + 8 }, { x + 6, y + 11 }, mark, 2);
        canvas.line({ x + 6, y + 11 }, { x + 13, y + 4 }, mark, 2);
    } else {
        canvas.fill_rounded(box, radius, hovered() && enabled() ? t.controlHover : t.window);
        canvas.frame(box, enabled() ? t.borderControl : t.border, 1, radius);
    }
    mark_label(canvas, bounds(), text_, enabled());
}

Rect CheckBox::focus_ring(int* radius) const {
    *radius = 10;
    return mark_box(bounds()).inset(-4);
}

bool CheckBox::key_down(const KeyEvent& key) {
    if (key.key == std::KeySpace && !key.ctrl() && !key.alt()) {
        set_checked(!checked_);
        return true;
    }
    return false;
}

void CheckBox::mouse_up(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft &&
        Rect { 0, 0, bounds().width, bounds().height }.contains(mouse.x, mouse.y)) {
        set_checked(!checked_);
    }
}

// ---- RadioButton -------------------------------------------------------------

RadioButton::RadioButton(Window* window, const char* text) : Control(window) {
    copy_text(text_, sizeof(text_), text);
}

RadioButton::RadioButton(Control* parent, const char* text) : Control(parent) {
    copy_text(text_, sizeof(text_), text);
}

RadioButton& RadioButton::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    invalidate();
    return *this;
}

RadioButton& RadioButton::set_checked(bool checked) {
    if (checked == checked_) {
        return *this;
    }
    checked_ = checked;
    invalidate();
    if (checked && parent()) {
        // Its siblings of the same kind let go.
        for (Control* other = parent()->first_child(); other; other = other->next_sibling()) {
            if (other != this && other->is_radio()) {
                static_cast<RadioButton*>(other)->set_checked(false);
            }
        }
    }
    if (on_change) {
        on_change(checked);
    }
    return *this;
}

void RadioButton::choose() {
    set_checked(true);
}

void RadioButton::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect box = mark_box(bounds());
    const int r = box.width / 2;
    // The design's radio: on, a filled accent circle with a 6 px on-accent
    // dot; off, the window colour with the control line.
    if (checked_) {
        canvas.fill_rounded(box, r, enabled() ? (hovered() ? t.accentHover : t.accent) : t.textDisabled);
        const int d = 6;
        const Rect dot = { box.x + (box.width - d) / 2, box.y + (box.height - d) / 2, d, d };
        canvas.fill_rounded(dot, d / 2, t.accentText);
    } else {
        canvas.fill_rounded(box, r, hovered() && enabled() ? t.controlHover : t.window);
        canvas.frame(box, enabled() ? t.borderControl : t.border, 1, r);
    }
    mark_label(canvas, bounds(), text_, enabled());
}

Rect RadioButton::focus_ring(int* radius) const {
    const Rect ring = mark_box(bounds()).inset(-4);
    *radius = ring.width / 2;
    return ring;
}

bool RadioButton::key_down(const KeyEvent& key) {
    if (key.ctrl() || key.alt()) {
        return false;
    }
    if (key.key == std::KeySpace) {
        choose();
        return true;
    }
    const bool back = key.key == std::KeyUp || key.key == std::KeyLeft;
    const bool forward = key.key == std::KeyDown || key.key == std::KeyRight;
    if ((!back && !forward) || !parent()) {
        return false;
    }
    // The next (or previous) radio button of the group, round the end.
    Control* first = nullptr;
    Control* last = nullptr;
    Control* before = nullptr;
    Control* after = nullptr;
    bool passed = false;
    for (Control* c = parent()->first_child(); c; c = c->next_sibling()) {
        if (!c->is_radio() || !c->visible() || !c->enabled()) {
            continue;
        }
        if (!first) {
            first = c;
        }
        last = c;
        if (c == this) {
            passed = true;
        } else if (!passed) {
            before = c;
        } else if (!after) {
            after = c;
        }
    }
    Control* found = forward ? (after ? after : first) : (before ? before : last);
    if (found && found != this) {
        auto* radio = static_cast<RadioButton*>(found);
        radio->focus();
        radio->choose();
    }
    return true;
}

void RadioButton::mouse_up(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft &&
        Rect { 0, 0, bounds().width, bounds().height }.contains(mouse.x, mouse.y)) {
        choose();
    }
}

// ---- Switch ------------------------------------------------------------------

Switch::Switch(Window* window, const char* text) : Control(window) {
    copy_text(text_, sizeof(text_), text);
}

Switch::Switch(Control* parent, const char* text) : Control(parent) {
    copy_text(text_, sizeof(text_), text);
}

Switch& Switch::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    invalidate();
    return *this;
}

Switch& Switch::set_on(bool on) {
    if (on != on_) {
        on_ = on;
        invalidate();
        if (on_change) {
            on_change(on);
        }
    }
    return *this;
}

Rect Switch::track() const {
    // The design's toggle, at the right edge (its word to the left).
    constexpr int kWidth = 36;
    constexpr int kHeight = 20;
    return { bounds().width - kWidth, (bounds().height - kHeight) / 2, kWidth, kHeight };
}

void Switch::paint(Canvas& canvas) {
    const Theme& t = theme();
    // The design's toggle: 36 x 20 at the right of its track; on in the
    // accent with an on-accent knob, off raised with a line and a dark knob.
    const Rect tr = track();
    const int r = 10;
    if (on_) {
        canvas.fill_rounded(tr, r, !enabled() ? t.subtle : hovered() ? t.accentHover : t.accent);
    } else {
        canvas.fill_rounded(tr, r, hovered() && enabled() ? t.controlHover : t.subtle);
        canvas.frame(tr, t.borderControl, 1, r);
    }
    constexpr int kThumb = 14;
    const Rect thumb = { on_ ? tr.right() - 3 - kThumb : tr.x + 3, tr.y + 3, kThumb, kThumb };
    canvas.fill_rounded(thumb, kThumb / 2, on_ ? t.accentText : t.color("text/strong", t.text));
    // The word beside it ("On", "Off"): Medium 12, 10 to its left.
    if (text_[0]) {
        canvas.text({ 0, 0, tr.x - 10, bounds().height }, text_, t.fontSmallMedium(),
                    enabled() ? t.color("text/strong", t.text) : t.textDisabled, AlignRight | AlignMiddle);
    }
}

Rect Switch::focus_ring(int* radius) const {
    const Rect ring = track().inset(-4);
    *radius = ring.height / 2;
    return ring;
}

bool Switch::key_down(const KeyEvent& key) {
    if (key.key == std::KeySpace && !key.ctrl() && !key.alt()) {
        set_on(!on_);
        return true;
    }
    return false;
}

void Switch::mouse_up(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft &&
        Rect { 0, 0, bounds().width, bounds().height }.contains(mouse.x, mouse.y)) {
        set_on(!on_);
    }
}

// ---- TextBox -----------------------------------------------------------------

TextBox& TextBox::set_text(const char* text) {
    copy_text(text_, sizeof(text_), text);
    length_ = std::strlen(text_);
    caret_ = length_;
    anchor_ = length_;
    scroll_ = 0;
    keep_caret_visible();
    invalidate();
    return *this;
}

TextBox& TextBox::set_placeholder(const char* text) {
    copy_text(placeholder_, sizeof(placeholder_), text);
    invalidate();
    return *this;
}

void TextBox::select_all() {
    anchor_ = 0;
    caret_ = length_;
    keep_caret_visible();
    invalidate();
}

void TextBox::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Font& font = font_ ? *font_ : t.font();
    const Rect all = { 0, 0, bounds().width, bounds().height };
    if (plain_) {
        // The text alone (Notes' lines): no fill, no frame.
        if (x_of(length_) <= all.width - 2) scroll_ = 0;
        const int top = (all.height - font.line_height()) / 2;
        const Color ink = hasTextColor_ ? textColor_ : t.text;
        Canvas text = canvas.clipped(all);
        if (length_ == 0 && !focused()) {
            text.text(-scroll_, top + font.ascent(), placeholder_, font, t.textDisabled);
        } else {
            if (focused() && caret_ != anchor_) {
                const std::size_t from = caret_ < anchor_ ? caret_ : anchor_;
                const std::size_t to = caret_ < anchor_ ? anchor_ : caret_;
                text.fill({ -scroll_ + x_of(from), top, x_of(to) - x_of(from), font.line_height() }, t.selection);
            }
            text.text(-scroll_, top + font.ascent(), text_, font, ink);
            if (strike_ && length_) text.fill({ -scroll_, top + font.line_height() / 2, x_of(length_), 1 }, ink);
        }
        if (focused()) text.fill({ -scroll_ + x_of(caret_), top, 1, font.line_height() }, t.accent);
        return;
    }
    // Aster's field: the canvas colour inside a 3:1 border, 2 px of the
    // accent while typing (the danger colour when wrong); a toolbar field
    // is the subtle fill alone until it has the focus.
    const bool typing = focused();
    canvas.fill_rounded(all, t.radius, filled_ && !typing ? t.subtle : t.field);
    if (error_) {
        canvas.frame(all, t.danger, 2, t.radius);
    } else if (typing) {
        canvas.frame(all, t.accent, 2, t.radius);   // the design: the accent while typing
    } else if (!filled_) {
        // The design's field: the line colour (Figma "Field", #d4d9e2).
        canvas.frame(all, t.border, 1, t.radius);
    }

    const int left = text_left();
    if (icon_ && icon_->valid()) {
        canvas.image(*icon_, Point { t.padding + 2, (all.height - icon_->height()) / 2 });
    }
    const Rect inner = { left, 1, all.width - left - t.padding, all.height - 2 };
    Canvas text = canvas.clipped(inner);
    const int top = (all.height - font.line_height()) / 2;
    const int x0 = left - scroll_;
    if (length_ == 0 && !focused()) {
        text.text(x0, top + font.ascent(), placeholder_, font, t.textDim);
        return;
    }
    if (focused() && caret_ != anchor_) {
        const std::size_t from = caret_ < anchor_ ? caret_ : anchor_;
        const std::size_t to = caret_ < anchor_ ? anchor_ : caret_;
        const int left = x0 + x_of(from);
        text.fill({ left, top, x_of(to) - x_of(from), font.line_height() }, t.selection);
    }
    if (password_) {
        // A dot a character (whole UTF-8 characters).
        const int cy = top + font.line_height() / 2;
        int n = 0;
        for (std::size_t i = 0; i < length_; ++i) {
            if ((static_cast<unsigned char>(text_[i]) & 0xC0) != 0x80) {
                text.fill_circle({ x0 + n * kPasswordDot + kPasswordDot / 2, cy }, 3, enabled() ? t.text : t.textDisabled);
                ++n;
            }
        }
    } else {
        text.text(x0, top + font.ascent(), text_, font, enabled() ? t.text : t.textDisabled);
    }
    if (focused()) {
        text.fill({ x0 + x_of(caret_), top, 1, font.line_height() }, t.accent);
    }
}

int TextBox::x_of(std::size_t index) const {
    if (!password_) {
        return (font_ ? *font_ : theme().font()).width(text_, index);
    }
    int n = 0;
    for (std::size_t i = 0; i < index && i < length_; ++i) {
        if ((static_cast<unsigned char>(text_[i]) & 0xC0) != 0x80) ++n;
    }
    return n * kPasswordDot;
}

int TextBox::text_left() const {
    if (plain_) return 0;
    const int padding = theme().padding;
    return icon_ && icon_->valid() ? padding + 2 + icon_->width() + padding / 2 + 2 : 13;   // the design's 13
}

std::size_t TextBox::index_at(int x) const {
    if (password_) {
        const int along = x - (text_left() - scroll_);
        int n = along > 0 ? (along + kPasswordDot / 2) / kPasswordDot : 0;
        for (std::size_t i = 0; i < length_; ++i) {
            if ((static_cast<unsigned char>(text_[i]) & 0xC0) != 0x80) {
                if (n == 0) return i;
                --n;
            }
        }
        return length_;
    }
    const Font& font = font_ ? *font_ : theme().font();
    const int left64 = (text_left() - scroll_) * 64;
    const int at64 = x * 64;
    int pen = 0;
    std::uint32_t previous = 0;
    for (std::size_t i = 0; i < length_;) {
        const std::size_t start = i;
        const std::uint32_t cp = Font::next_codepoint(text_, &i);
        pen += font.kern64(previous, cp);
        const int advance = font.advance64(cp);
        if (at64 < left64 + pen + advance / 2) {
            return start;
        }
        pen += advance;
        previous = cp;
    }
    return length_;
}

void TextBox::keep_caret_visible() {
    const int width = bounds().width - text_left() - (plain_ ? 2 : theme().padding);
    // Not laid out yet, or the text fits: no scrolling.
    if (width <= 0 || x_of(length_) <= width) {
        scroll_ = 0;
        return;
    }
    const int caretX = x_of(caret_);
    if (caretX - scroll_ > width - 1) {
        scroll_ = caretX - width + 1;
    }
    if (caretX < scroll_) {
        scroll_ = caretX;
    }
    if (scroll_ < 0) {
        scroll_ = 0;
    }
}

void TextBox::move_caret(std::size_t to, bool extend) {
    caret_ = to > length_ ? length_ : to;
    if (!extend) {
        anchor_ = caret_;
    }
    keep_caret_visible();
    invalidate();
}

void TextBox::erase_selection() {
    if (caret_ == anchor_) {
        return;
    }
    const std::size_t from = caret_ < anchor_ ? caret_ : anchor_;
    const std::size_t to = caret_ < anchor_ ? anchor_ : caret_;
    std::memmove(text_ + from, text_ + to, length_ - to + 1);
    length_ -= to - from;
    caret_ = from;
    anchor_ = from;
}

void TextBox::insert(const char* text) {
    erase_selection();
    const std::size_t add = std::strlen(text);
    if (add == 0 || length_ + add > kMaxLength) {
        return;
    }
    std::memmove(text_ + caret_ + add, text_ + caret_, length_ - caret_ + 1);
    std::memcpy(text_ + caret_, text, add);
    length_ += add;
    caret_ += add;
    anchor_ = caret_;
}

void TextBox::changed() {
    keep_caret_visible();
    invalidate();
    if (on_change) {
        on_change(text_);
    }
}

bool TextBox::key_down(const KeyEvent& key) {
    if (on_key && on_key(key)) return true;
    // Where Ctrl+Left/Right stop: the start of a word.
    auto word_left = [this](std::size_t at) {
        while (at > 0 && !word_char(text_[at - 1])) --at;
        while (at > 0 && word_char(text_[at - 1])) --at;
        return at;
    };
    auto word_right = [this](std::size_t at) {
        while (at < length_ && word_char(text_[at])) ++at;
        while (at < length_ && !word_char(text_[at])) ++at;
        return at;
    };
    const bool selecting = caret_ != anchor_;
    switch (key.key) {
    case std::KeyLeft:
        if (selecting && !key.shift()) {
            move_caret(caret_ < anchor_ ? caret_ : anchor_, false);
        } else {
            move_caret(key.ctrl() ? word_left(caret_) : (caret_ > 0 ? caret_ - 1 : 0), key.shift());
        }
        return true;
    case std::KeyRight:
        if (selecting && !key.shift()) {
            move_caret(caret_ > anchor_ ? caret_ : anchor_, false);
        } else {
            move_caret(key.ctrl() ? word_right(caret_) : caret_ + 1, key.shift());
        }
        return true;
    case std::KeyHome:
        move_caret(0, key.shift());
        return true;
    case std::KeyEnd:
        move_caret(length_, key.shift());
        return true;
    case std::KeyBackspace:
        if (!selecting && caret_ > 0) {
            anchor_ = key.ctrl() ? word_left(caret_) : caret_ - 1;
        }
        erase_selection();
        changed();
        return true;
    case std::KeyDelete:
        if (!selecting && caret_ < length_) {
            anchor_ = key.ctrl() ? word_right(caret_) : caret_ + 1;
        }
        erase_selection();
        changed();
        return true;
    case std::KeyA:
        if (key.ctrl()) {
            select_all();
            return true;
        }
        return false;
    case std::KeyC:
    case std::KeyX:
        if (key.ctrl()) {
            if (selecting && !password_) {
                const std::size_t from = caret_ < anchor_ ? caret_ : anchor_;
                const std::size_t to = caret_ < anchor_ ? anchor_ : caret_;
                clipboard_set(text_ + from, to - from);
                if (key.key == std::KeyX) {
                    erase_selection();
                    changed();
                }
            }
            return true;
        }
        return false;
    case std::KeyV:
        if (key.ctrl()) {
            // One line: what a newline or a control character stands for is a space.
            char line[kMaxLength + 1];
            std::size_t n = 0;
            for (const char* from = clipboard_text(); *from && n < kMaxLength; ++from) {
                line[n++] = static_cast<unsigned char>(*from) < 32 ? ' ' : *from;
            }
            line[n] = '\0';
            insert(line);
            changed();
            return true;
        }
        return false;
    case std::KeyEnter:
    case std::KeypadEnter:
        if (on_enter) {
            on_enter(text_);
            return true;
        }
        return false;   // the window's default button
    default:
        return false;
    }
}

bool TextBox::char_typed(const char* text) {
    justSelected_ = false;
    insert(text);
    changed();
    return true;
}

void TextBox::focus_changed(bool focused) {
    if (selectOnFocus_) {
        if (focused) {
            select_all();
        } else {
            anchor_ = caret_;
        }
        justSelected_ = focused;
    }
    invalidate();
    if (on_focus_change) {
        on_focus_change(focused);
    }
}

void TextBox::mouse_down(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    if (justSelected_) {
        justSelected_ = false;
        return;
    }
    if (mouse.clicks >= 2) {
        select_all();
        return;
    }
    move_caret(index_at(mouse.x), false);
}

void TextBox::mouse_move(const MouseEvent& mouse) {
    if ((mouse.buttons & MouseLeft) && pressed_capture()) {
        move_caret(index_at(mouse.x), true);
    }
}

// ---- ScrollBar ---------------------------------------------------------------

ScrollBar::ScrollBar(Window* window, bool vertical) : Control(window), vertical_(vertical) {
}

ScrollBar::ScrollBar(Control* parent, bool vertical) : Control(parent), vertical_(vertical) {
}

ScrollBar& ScrollBar::set_range(int total, int page) {
    total_ = total > 0 ? total : 0;
    page_ = page > 0 ? page : 1;
    if (value_ > max_value()) {
        value_ = max_value();
    }
    invalidate();
    return *this;
}

ScrollBar& ScrollBar::set_value(int value) {
    if (value > max_value()) {
        value = max_value();
    }
    if (value < 0) {
        value = 0;
    }
    if (value != value_) {
        value_ = value;
        invalidate();
    }
    return *this;
}

void ScrollBar::scroll_to(int value) {
    const int before = value_;
    set_value(value);
    if (value_ != before && on_scroll) {
        on_scroll(value_);
    }
}

int ScrollBar::length() const {
    return vertical_ ? bounds().height : bounds().width;
}

Rect ScrollBar::thumb() const {
    int size = length();
    int at = 0;
    if (total_ > page_ && total_ > 0) {
        size = length() * page_ / total_;
        if (size < 20) {
            size = 20;
        }
        if (size > length()) {
            size = length();
        }
        at = max_value() > 0 ? (length() - size) * value_ / max_value() : 0;
    }
    return vertical_ ? Rect { 2, at, bounds().width - 4, size } : Rect { at, 2, size, bounds().height - 4 };
}

void ScrollBar::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect knob = thumb();
    const int radius = (vertical_ ? knob.width : knob.height) / 2;
    canvas.fill_rounded(knob, radius, dragOffset_ >= 0 || hovered() ? t.thumbHover : t.thumb);
}

void ScrollBar::mouse_down(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    const Rect knob = thumb();
    const int at = vertical_ ? mouse.y : mouse.x;
    const int start = vertical_ ? knob.y : knob.x;
    const int size = vertical_ ? knob.height : knob.width;
    if (at >= start && at < start + size) {
        dragOffset_ = at - start;
        invalidate();
    } else {
        scroll_to(value_ + (at < start ? -page_ : page_));   // a page towards the click
    }
}

void ScrollBar::mouse_move(const MouseEvent& mouse) {
    if (dragOffset_ < 0 || !(mouse.buttons & MouseLeft)) {
        return;
    }
    const Rect knob = thumb();
    const int size = vertical_ ? knob.height : knob.width;
    const int room = length() - size;
    if (room <= 0) {
        return;
    }
    const int start = (vertical_ ? mouse.y : mouse.x) - dragOffset_;
    scroll_to((start * max_value() + room / 2) / room);
}

void ScrollBar::mouse_up(const MouseEvent&) {
    dragOffset_ = -1;
    invalidate();
}

bool ScrollBar::wheel(int delta) {
    scroll_to(value_ - delta * 3);
    return true;
}

// ---- ListBox -----------------------------------------------------------------

ListBox::ListBox(Window* window) : Control(window), scrollBar_(this) {
    scrollBar_.set_visible(false);
    scrollBar_.on_scroll = [this](int value) {
        top_ = value;
        invalidate();
    };
}

ListBox::ListBox(Control* parent) : Control(parent), scrollBar_(this) {
    scrollBar_.set_visible(false);
    scrollBar_.on_scroll = [this](int value) {
        top_ = value;
        invalidate();
    };
}

int ListBox::visible_rows() const {
    const int rows = (bounds().height - 2) / theme().rowHeight;
    return rows > 0 ? rows : 1;
}

void ListBox::resized() {
    const int width = theme().scrollBarWidth;
    scrollBar_.set_bounds({ bounds().width - width - 1, 1, width, bounds().height - 2 });
    update_scroll_bar();
}

void ListBox::update_scroll_bar() {
    scrollBar_.set_visible(count_ > visible_rows());
    scrollBar_.set_range(count_, visible_rows());
    scrollBar_.set_value(top_);
}

ListBox::~ListBox() {
    delete[] marks_;
}

ListBox& ListBox::set_multiple(bool multiple) {
    multiple_ = multiple;
    set_count(count_);
    if (multiple_ && selected_ >= 0) {
        mark_only(selected_);
    }
    invalidate();
    return *this;
}

bool ListBox::marked(int row) const {
    if (row < 0 || row >= count_) {
        return false;
    }
    if (!multiple_) {
        return row == selected_;
    }
    return marks_ && row < marksSize_ && marks_[row] != 0;
}

int ListBox::marked_count() const {
    int n = 0;
    for (int row = 0; row < count_; ++row) {
        n += marked(row) ? 1 : 0;
    }
    return n;
}

ListBox& ListBox::mark_all() {
    if (multiple_) {
        mark_range(0, count_ - 1);
        if (on_select && selected_ >= 0) {
            on_select(selected_);
        }
    }
    return *this;
}

void ListBox::mark_only(int row) {
    if (!multiple_ || !marks_) {
        return;
    }
    for (int i = 0; i < marksSize_; ++i) {
        marks_[i] = 0;
    }
    if (row >= 0 && row < marksSize_) {
        marks_[row] = 1;
    }
    invalidate();
}

void ListBox::mark_range(int from, int to) {
    if (!multiple_ || !marks_) {
        return;
    }
    if (from > to) {
        const int t = from; from = to; to = t;
    }
    for (int i = 0; i < marksSize_; ++i) {
        marks_[i] = i >= from && i <= to ? 1 : 0;
    }
    invalidate();
}

bool ListBox::shift_held() const {
    return window() && (window()->key_held(std::KeyLeftShift) || window()->key_held(std::KeyRightShift));
}

bool ListBox::ctrl_held() const {
    return window() && (window()->key_held(std::KeyLeftControl) || window()->key_held(std::KeyRightControl));
}

// The cursor to `row`; in a multiple list either the range from the anchor
// (Shift) or that row alone is marked.
void ListBox::move_cursor(int row, bool extend) {
    if (row >= count_) {
        row = count_ - 1;
    }
    if (row < 0) {
        row = count_ > 0 ? 0 : -1;
    }
    if (multiple_ && row >= 0) {
        if (extend && anchor_ >= 0) {
            mark_range(anchor_, row);
        } else {
            anchor_ = row;
            mark_only(row);
        }
    }
    const int before = selected_;
    set_selected(row);
    if (multiple_ && before == selected_ && on_select && row >= 0) {
        on_select(row);   // the marks changed even if the cursor did not
    }
}

ListBox& ListBox::set_count(int count) {
    count_ = count > 0 ? count : 0;
    if (selected_ >= count_) {
        selected_ = count_ - 1;
    }
    if (multiple_ && marksSize_ != count_) {
        delete[] marks_;
        marks_ = count_ > 0 ? new std::uint8_t[count_] : nullptr;
        marksSize_ = count_;
        for (int i = 0; i < marksSize_; ++i) {
            marks_[i] = i == selected_ ? 1 : 0;
        }
        anchor_ = selected_;
    }
    set_top(top_);
    update_scroll_bar();
    invalidate();
    return *this;
}

ListBox& ListBox::set_selected(int row) {
    if (row >= count_) {
        row = count_ - 1;
    }
    if (row < 0) {
        row = count_ > 0 ? 0 : -1;
    }
    if (row != selected_) {
        selected_ = row;
        invalidate();
        if (on_select) {
            on_select(row);
        }
    }
    if (row >= 0) {
        ensure_visible(row);
    }
    return *this;
}

ListBox& ListBox::clear_selection() {
    if (selected_ != -1) {
        selected_ = -1;
        invalidate();
    }
    return *this;
}

void ListBox::ensure_visible(int row) {
    if (row < top_) {
        set_top(row);
    } else if (row >= top_ + visible_rows()) {
        set_top(row - visible_rows() + 1);
    }
}

void ListBox::set_top(int top) {
    const int maxTop = count_ > visible_rows() ? count_ - visible_rows() : 0;
    top = top > maxTop ? maxTop : top;
    top = top < 0 ? 0 : top;
    if (top != top_) {
        top_ = top;
        invalidate();
    }
    scrollBar_.set_value(top_);
}

void ListBox::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect all = { 0, 0, bounds().width, bounds().height };
    canvas.fill(all, sidebar_ ? t.panel : t.window);

    const int rowWidth = all.width - 2 - (scrollBar_.visible() ? t.scrollBarWidth : 0);
    Canvas rows = canvas.clipped({ 1, 1, rowWidth, all.height - 2 });
    for (int r = 0; r < visible_rows() + 1; ++r) {
        const int index = top_ + r;
        if (index >= count_) {
            break;
        }
        const Rect row = { 1, 1 + r * t.rowHeight, rowWidth, t.rowHeight };
        const bool selected = marked(index);
        if (selected) {
            // The soft accent, with the marker while the list has the focus;
            // grey without it. A sidebar's item stays in the accent.
            const Rect band = { row.x + t.padding, row.y, row.width - 2 * t.padding, row.height };
            const bool active = focused() || sidebar_;
            rows.fill_rounded(band, t.rowRadius, active ? t.selection : t.subtle);
            if (focused() && !sidebar_) {
                rows.fill_rounded({ band.x, band.y + (band.height - 16) / 2, 3, 16 }, 2, t.selectionMarker);
            }
        }
        if (draw_row) {
            draw_row(rows, index, row, selected);
        } else if (row_text) {
            const int x = row.x + 2 * t.padding + 4;
            const Color colour = selected ? t.selectionText : sidebar_ ? t.color("text/strong", t.text) : t.text;
            rows.text({ x, row.y, row.right() - x - t.padding, row.height }, row_text(index),
                      selected ? t.fontMedium() : t.font(), colour);
        }
    }
}

bool ListBox::key_down(const KeyEvent& key) {
    if (multiple_ && key.ctrl() && !key.alt() && key.key == std::KeyA) {
        mark_all();
        return true;
    }
    if (key.ctrl() || key.alt()) {
        return false;
    }
    const int page = visible_rows();
    const bool extend = key.shift();
    switch (key.key) {
    case std::KeyUp: move_cursor(selected_ - 1, extend); return true;
    case std::KeyDown: move_cursor(selected_ + 1, extend); return true;
    case std::KeyPageUp: move_cursor(selected_ - page, extend); return true;
    case std::KeyPageDown: move_cursor(selected_ + page, extend); return true;
    case std::KeyHome: move_cursor(0, extend); return true;
    case std::KeyEnd: move_cursor(count_ - 1, extend); return true;
    case std::KeyEnter:
    case std::KeypadEnter:
        if (on_activate && selected_ >= 0) {
            on_activate(selected_);
            return true;
        }
        return false;
    default:
        return false;
    }
}

// A letter jumps to the next row starting with it.
bool ListBox::char_typed(const char* text) {
    if (!row_text || count_ == 0 || text[0] == ' ') {
        return false;
    }
    const char want = lower(text[0]);
    for (int step = 1; step <= count_; ++step) {
        const int index = (selected_ + step + count_) % count_;
        const char* name = row_text(index);
        if (name && lower(name[0]) == want) {
            move_cursor(index, false);
            return true;
        }
    }
    return true;
}

void ListBox::mouse_down(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    const int row = top_ + (mouse.y - 1) / theme().rowHeight;
    if (row < 0 || row >= count_) {
        return;
    }
    if (multiple_ && ctrl_held() && mouse.clicks < 2) {
        // Ctrl+click: this row in or out, the others kept.
        if (marks_ && row < marksSize_) {
            marks_[row] = marks_[row] ? 0 : 1;
        }
        anchor_ = row;
        const int before = selected_;
        set_selected(row);
        if (before == selected_ && on_select) {
            on_select(row);
        }
        invalidate();
        return;
    }
    move_cursor(row, multiple_ && shift_held());
    if (mouse.clicks == 2 && on_activate) {
        on_activate(row);
    }
}

bool ListBox::wheel(int delta) {
    set_top(top_ - delta * 3);
    return true;
}

// ---- ImageView ---------------------------------------------------------------

void ImageView::paint(Canvas& canvas) {
    if (!image_ || !image_->valid()) {
        return;
    }
    const int w = bounds().width;
    const int h = bounds().height;
    const int iw = image_->width();
    const int ih = image_->height();
    Rect dest = { 0, 0, w, h };
    if (fit_ == Fit::Center) {
        dest = { (w - iw) / 2, (h - ih) / 2, iw, ih };
    } else if (fit_ == Fit::Contain || fit_ == Fit::Cover) {
        // Scaled by the smaller (Contain) or larger (Cover) ratio, centred.
        const bool byWidth = (static_cast<long long>(w) * ih <= static_cast<long long>(h) * iw) == (fit_ == Fit::Contain);
        const int dw = byWidth ? w : static_cast<int>(static_cast<long long>(iw) * h / ih);
        const int dh = byWidth ? static_cast<int>(static_cast<long long>(ih) * w / iw) : h;
        dest = { (w - dw) / 2, (h - dh) / 2, dw, dh };
    }
    if (dest.width == iw && dest.height == ih) {
        canvas.image(*image_, Point { dest.x, dest.y });
        return;
    }
    // Scaling is slow (area averaging); it is done when the size changes.
    if (dest.width <= 0 || dest.height <= 0) {
        return;
    }
    if (scaled_.width() != dest.width || scaled_.height() != dest.height) {
        scaled_.scaled_from(*image_, dest.width, dest.height);
    }
    canvas.image(scaled_, Point { dest.x, dest.y });
}

// ---- ScrollView ----------------------------------------------------------------

namespace {
constexpr int kScrollStep = 48;       // px per wheel notch
constexpr int kScrollBarWidth = 10;
}

ScrollView::ScrollView(Window* window) : Control(window), content_(this), bar_(this, true) {
    bar_.set_visible(false);
    bar_.on_scroll = [this](int value) { scroll_to(value); };
}

ScrollView::ScrollView(Control* parent) : Control(parent), content_(this), bar_(this, true) {
    bar_.set_visible(false);
    bar_.on_scroll = [this](int value) { scroll_to(value); };
}

int ScrollView::max_scroll() const {
    const int room = contentHeight_ - bounds().height;
    return room > 0 ? room : 0;
}

ScrollView& ScrollView::set_content_height(int height) {
    contentHeight_ = height > 0 ? height : 0;
    if (scroll_ > max_scroll()) {
        scroll_ = max_scroll();
    }
    place();
    return *this;
}

ScrollView& ScrollView::scroll_to(int y) {
    if (y > max_scroll()) y = max_scroll();
    if (y < 0) y = 0;
    if (y != scroll_) {
        scroll_ = y;
        place();
        invalidate();
        if (on_scroll) {
            on_scroll(scroll_);
        }
    }
    return *this;
}

void ScrollView::ensure_visible(const Rect& rect) {
    const int height = bounds().height;
    if (rect.y < scroll_) {
        scroll_to(rect.y);
    } else if (rect.bottom() > scroll_ + height) {
        scroll_to(rect.height > height ? rect.y : rect.bottom() - height);
    }
}

void ScrollView::place() {
    const int width = bounds().width;
    const int height = bounds().height;
    const Rect content = { 0, -scroll_, width, contentHeight_ > height ? contentHeight_ : height };
    if (content.width != content_.bounds().width || content.height != content_.bounds().height ||
        content.y != content_.bounds().y) {
        content_.set_bounds(content);
    }
    const bool scrolls = contentHeight_ > height;
    bar_.set_visible(scrolls);
    if (scrolls) {
        bar_.set_bounds({ width - kScrollBarWidth - 2, 2, kScrollBarWidth, height - 4 });
        bar_.set_range(contentHeight_, height);
        bar_.set_value(scroll_);
    }
}

void ScrollView::resized() {
    if (scroll_ > max_scroll()) {
        scroll_ = max_scroll();
    }
    place();
}

bool ScrollView::wheel(int delta) {
    if (max_scroll() == 0) {
        return false;
    }
    scroll_to(scroll_ - delta * kScrollStep);
    return true;
}

void ScrollView::child_focused(Control* control) {
    // Where the control is in the content.
    Rect at = control->bounds();
    for (const Control* up = control->parent(); up && up != &content_; up = up->parent()) {
        at = at.offset(up->bounds().x, up->bounds().y);
    }
    ensure_visible({ at.x, at.y - 8, at.width, at.height + 16 });
}

// ---- Slider ----------------------------------------------------------------------

namespace {
constexpr int kSliderThumb = 18;
}

Slider::Slider(Window* window) : Control(window) {}
Slider::Slider(Control* parent) : Control(parent) {}

Slider& Slider::set_range(int minimum, int maximum) {
    minimum_ = minimum;
    maximum_ = maximum > minimum ? maximum : minimum + 1;
    return set_value(value_);
}

Slider& Slider::set_value(int value) {
    if (value < minimum_) value = minimum_;
    if (value > maximum_) value = maximum_;
    if (value != value_) {
        value_ = value;
        invalidate();
    }
    return *this;
}

int Slider::thumb_x() const {
    const int room = bounds().width - kSliderThumb;
    return kSliderThumb / 2 + (room > 0 ? room * (value_ - minimum_) / (maximum_ - minimum_) : 0);
}

int Slider::value_at(int x) const {
    const int room = bounds().width - kSliderThumb;
    if (room <= 0) {
        return minimum_;
    }
    int along = x - kSliderThumb / 2;
    if (along < 0) along = 0;
    if (along > room) along = room;
    int value = minimum_ + (along * (maximum_ - minimum_) + room / 2) / room;
    value = minimum_ + ((value - minimum_ + step_ / 2) / step_) * step_;
    return value > maximum_ ? maximum_ : value;
}

void Slider::change(int value, bool release) {
    const int before = value_;
    set_value(value);
    if (value_ != before && on_change) {
        on_change(value_);
    }
    if (release && on_release) {
        on_release(value_);
    }
}

void Slider::paint(Canvas& canvas) {
    const Theme& t = theme();
    const int h = bounds().height;
    const int cy = h / 2;
    const int x = thumb_x();
    const int left = kSliderThumb / 2;
    const int right = bounds().width - kSliderThumb / 2;
    const Color fill = !enabled() ? t.textDisabled : hovered() || dragging_ ? t.accentHover : t.accent;
    // The design's slider: a 4 px track in the strong line, the part before
    // the thumb in the accent, a 16 px thumb (on-accent, a 4 px accent ring).
    canvas.fill_rounded({ left, cy - 2, right - left, 4 }, 2, t.border);
    if (x > left) {
        canvas.fill_rounded({ left, cy - 2, x - left, 4 }, 2, fill);
    }
    canvas.fill_circle({ x, cy }, 8, fill);
    canvas.fill_circle({ x, cy }, 4, t.accentText);
}

Rect Slider::focus_ring(int* radius) const {
    *radius = (kSliderThumb + 8) / 2;
    const int x = thumb_x();
    const int cy = bounds().height / 2;
    return { x - kSliderThumb / 2 - 4, cy - kSliderThumb / 2 - 4, kSliderThumb + 8, kSliderThumb + 8 };
}

bool Slider::key_down(const KeyEvent& key) {
    if (key.ctrl() || key.alt()) {
        return false;
    }
    int to = value_;
    switch (key.key) {
    case std::KeyLeft:
    case std::KeyDown: to -= step_; break;
    case std::KeyRight:
    case std::KeyUp: to += step_; break;
    case std::KeyPageDown: to -= step_ * 10; break;
    case std::KeyPageUp: to += step_ * 10; break;
    case std::KeyHome: to = minimum_; break;
    case std::KeyEnd: to = maximum_; break;
    default: return false;
    }
    window()->invalidate(window_rect().inset(-8));   // the focus ring moves with the thumb
    change(to, true);
    window()->invalidate(window_rect().inset(-8));
    return true;
}

void Slider::mouse_down(const MouseEvent& mouse) {
    if (mouse.button != MouseLeft) {
        return;
    }
    dragging_ = true;
    change(value_at(mouse.x), false);
}

void Slider::mouse_move(const MouseEvent& mouse) {
    if (dragging_ && (mouse.buttons & MouseLeft)) {
        change(value_at(mouse.x), false);
    }
}

void Slider::mouse_up(const MouseEvent& mouse) {
    if (dragging_ && mouse.button == MouseLeft) {
        dragging_ = false;
        invalidate();
        if (on_release) {
            on_release(value_);
        }
    }
}

bool Slider::wheel(int delta) {
    if (!enabled()) {
        return false;
    }
    change(value_ + (delta > 0 ? step_ : -step_), true);
    return true;
}

// ---- Select ----------------------------------------------------------------------

namespace {
constexpr int kSelectRow = 36;
constexpr int kSelectPad = 4;
constexpr int kSelectMaxRows = 8;

const Image& chevron_down() {
    static Image image;
    static std::uint32_t made = 0;   // the theme's generation it was tinted in
    if (made != theme_generation()) {
        made = theme_generation();
        if (image.load_svg(INSTANTOS_ICONS_DIR "chevron-down.svg", 16, 16)) {
            image.tint(theme().color("text/strong", theme().text));
        }
    }
    return image;
}
}  // namespace

// The open list: a popup of the window's (Window::open_popup).
class SelectList : public Control {
public:
    SelectList(Window* window, Select* owner) : Control(window), owner_(owner) {}

    void show() {
        const Rect field = owner_->window_rect();
        const int rows = owner_->count_ < kSelectMaxRows ? owner_->count_ : kSelectMaxRows;
        const int height = rows * kSelectRow + 2 * kSelectPad;
        const Size client = window()->client_size();
        int y = field.bottom() + 4;
        if (y + height > client.height - 4 && field.y - 4 - height >= 4) {
            y = field.y - 4 - height;   // no room below: above the field
        }
        hot_ = owner_->selected_ >= 0 ? owner_->selected_ : 0;
        top_ = 0;
        keep_visible();
        set_bounds({ field.x, y, field.width, height });
        window()->open_popup(this);
    }

protected:
    void paint(Canvas& canvas) override {
        const Theme& t = theme();
        const Rect all = { 0, 0, bounds().width, bounds().height };
        canvas.fill_rounded(all, t.radius, t.window);
        canvas.frame(all, t.border, 1, t.radius);
        const int rows = visible_rows();
        for (int v = 0; v < rows; ++v) {
            const int i = top_ + v;
            if (i >= owner_->count_) break;
            const Rect row = { kSelectPad, kSelectPad + v * kSelectRow, bounds().width - 2 * kSelectPad, kSelectRow };
            if (i == owner_->selected_) {
                canvas.fill_rounded(row, t.rowRadius, t.selection);
                canvas.fill_rounded({ row.x, row.y + (row.height - 16) / 2, 3, 16 }, 2, t.selectionMarker);
            } else if (i == hot_) {
                canvas.fill_rounded(row, t.rowRadius, t.controlHover);
            }
            canvas.text({ row.x + 12, row.y, row.width - 20, row.height }, owner_->items_[i],
                        i == owner_->selected_ ? t.fontMedium() : t.font(), t.text);
        }
        if (owner_->count_ > rows) {
            const int track = bounds().height - 2 * kSelectPad;
            const int thumb = track * rows / owner_->count_;
            const int at = kSelectPad + (track - thumb) * top_ / (owner_->count_ - rows);
            canvas.fill_rounded({ bounds().width - 6, at, 3, thumb }, 2, t.thumb);
        }
    }

    bool key_down(const KeyEvent& key) override {
        switch (key.key) {
        case std::KeyEscape:
        case std::KeyTab:
            window()->close_popup();
            return true;
        case std::KeyUp: move(-1); return true;
        case std::KeyDown: move(1); return true;
        case std::KeyPageUp: move(-kSelectMaxRows); return true;
        case std::KeyPageDown: move(kSelectMaxRows); return true;
        case std::KeyHome: move(-owner_->count_); return true;
        case std::KeyEnd: move(owner_->count_); return true;
        case std::KeyEnter:
        case std::KeypadEnter:
        case std::KeySpace:
            pick(hot_);
            return true;
        default:
            break;
        }
        return false;
    }

    bool char_typed(const char* text) override {
        // A letter: the next choice starting with it.
        const char c = text[0] >= 'A' && text[0] <= 'Z' ? static_cast<char>(text[0] - 'A' + 'a') : text[0];
        for (int k = 1; k <= owner_->count_; ++k) {
            const int i = (hot_ + k) % owner_->count_;
            char first = owner_->items_[i][0];
            if (first >= 'A' && first <= 'Z') first = static_cast<char>(first - 'A' + 'a');
            if (first == c) {
                hot_ = i;
                keep_visible();
                invalidate();
                return true;
            }
        }
        return true;
    }

    void mouse_move(const MouseEvent& mouse) override {
        const int i = row_at(mouse.y);
        if (i >= 0 && i != hot_) {
            hot_ = i;
            invalidate();
        }
    }

    void mouse_up(const MouseEvent& mouse) override {
        if (mouse.button == MouseLeft) {
            const int i = row_at(mouse.y);
            if (i >= 0) pick(i);
        }
    }

    bool wheel(int delta) override {
        const int rows = visible_rows();
        int top = top_ - delta;
        if (top > owner_->count_ - rows) top = owner_->count_ - rows;
        if (top < 0) top = 0;
        if (top != top_) {
            top_ = top;
            invalidate();
        }
        return true;
    }

    bool focusable() const override { return true; }

    void popup_closed() override { owner_->invalidate(); }

private:
    int visible_rows() const {
        return owner_->count_ < kSelectMaxRows ? owner_->count_ : kSelectMaxRows;
    }
    int row_at(int y) const {
        const int v = (y - kSelectPad) / kSelectRow;
        const int i = top_ + v;
        return y >= kSelectPad && v < visible_rows() && i < owner_->count_ ? i : -1;
    }
    void keep_visible() {
        const int rows = visible_rows();
        if (hot_ < top_) top_ = hot_;
        if (hot_ >= top_ + rows) top_ = hot_ - rows + 1;
    }
    void move(int by) {
        int to = hot_ + by;
        if (to < 0) to = 0;
        if (to >= owner_->count_) to = owner_->count_ - 1;
        hot_ = to;
        keep_visible();
        invalidate();
    }
    void pick(int index) {
        Select* owner = owner_;
        window()->close_popup();
        owner->choose(index);
    }

    Select* owner_;
    int hot_ = 0;
    int top_ = 0;
};

Select::Select(Window* window) : Control(window) {}
Select::Select(Control* parent) : Control(parent) {}

Select::~Select() {
    delete list_;
}

Select& Select::clear() {
    count_ = 0;
    selected_ = -1;
    invalidate();
    return *this;
}

Select& Select::add(const char* text) {
    if (count_ < kMaxItems) {
        copy_text(items_[count_++], sizeof(items_[0]), text);
    }
    invalidate();
    return *this;
}

Select& Select::set_selected(int index) {
    selected_ = index >= 0 && index < count_ ? index : -1;
    invalidate();
    return *this;
}

Select& Select::set_placeholder(const char* text) {
    copy_text(placeholder_, sizeof(placeholder_), text);
    invalidate();
    return *this;
}

bool Select::is_open() const {
    return list_ && window() && window()->popup() == list_;
}

void Select::open() {
    if (count_ == 0 || !enabled()) {
        return;
    }
    if (!list_) {
        list_ = new SelectList(window(), this);
        list_->set_visible(false);
    }
    list_->show();
}

void Select::choose(int index) {
    if (index < 0 || index >= count_) {
        return;
    }
    const bool changed = index != selected_;
    selected_ = index;
    invalidate();
    if (changed && on_change) {
        on_change(index);
    }
}

void Select::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect all = { 0, 0, bounds().width, bounds().height };
    const bool on = enabled();
    // The design's select: raised, a line around it, the value at 13, the
    // chevron 27 from the right.
    canvas.fill_rounded(all, t.radius, on && hovered() ? t.controlHover : t.subtle);
    canvas.frame(all, is_open() ? t.accent : t.border, is_open() ? 2 : 1, t.radius);
    const char* label = selected_ >= 0 ? items_[selected_] : placeholder_;
    canvas.text({ 13, 0, bounds().width - 44, bounds().height }, label, t.font(),
                !on ? t.textDisabled : selected_ >= 0 ? t.text : t.textDim);
    const Image& chevron = chevron_down();
    if (chevron.valid()) {
        canvas.image(chevron, Point { bounds().width - 27, (bounds().height - 16) / 2 });
    }
}

Rect Select::focus_ring(int* radius) const {
    *radius = theme().radius + 4;
    return Rect { 0, 0, bounds().width, bounds().height }.inset(-4);
}

bool Select::key_down(const KeyEvent& key) {
    if (key.ctrl()) {
        return false;
    }
    if (key.key == std::KeyEnter || key.key == std::KeypadEnter || key.key == std::KeySpace ||
        (key.alt() && key.key == std::KeyDown)) {
        open();
        return true;
    }
    if (key.alt()) {
        return false;
    }
    if (key.key == std::KeyUp && selected_ > 0) {
        choose(selected_ - 1);
        return true;
    }
    if (key.key == std::KeyDown && selected_ + 1 < count_) {
        choose(selected_ + 1);
        return true;
    }
    return false;
}

void Select::mouse_down(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft) {
        if (is_open()) {
            window()->close_popup();
        } else {
            open();
        }
    }
}

}  // namespace ui
