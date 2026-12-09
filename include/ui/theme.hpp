#pragma once

// The look every window and control shares (GetSysColor/GetSystemMetrics):
// read ui::theme() instead of writing colours and sizes into an app.
//
// Every value is a variable of a theme file (plans/aster.md):
// /System/Themes/<Name>.json holds a palette of named colours and, per mode
// (light, dark), tokens that name palette colours or other tokens, plus
// geometry and type. The user's choice and overrides are
// ~/.config/theme.json ({ "theme": "Zandex", "mode": "dark", "palette": {...},
// "tokens": {...} }). Zandex is compiled in, so a system without the files
// still looks right. Each field below is the token named in its comment.

#include <ui/graphics.hpp>

namespace ui {

// One of the theme's accent colours ("accents" in the theme file).
struct ThemeAccent {
    char id[16];        // "teal": what ~/.config/theme.json's "accent" names
    char name[24];      // "Teal"
    Color swatch;       // its accent/primary in the current mode
};

struct Theme {
    // Surfaces.
    Color canvas;           // bg/canvas: behind cards, sidebars
    Color window;           // window: the whole window, title bar included
    Color subtle;           // bg/subtle: path bars, search fields, disabled buttons
    Color panel;            // panel: side panels (a sidebar)
    Color field;            // field: text boxes

    // Lines.
    Color divider;          // divider: between areas
    Color border;           // border/default: cards, outline buttons
    Color borderControl;    // border/control: the edge of a field, check box, switch (3:1)

    // Text.
    Color text;             // text/primary
    Color textDim;          // text/secondary: secondary text, placeholders, column headers
    Color textDisabled;     // text/disabled
    Color textUnfocused;    // text/unfocused: title of a window without the focus

    // Accent.
    Color accent;           // accent/primary: default buttons, selection marker, focus
    Color accentHover;      // accent/hover
    Color accentPressed;    // accent/pressed
    Color accentSoft;       // accent/soft: secondary buttons, selected rows and tiles
    Color accentText;       // accent/on-primary: text on accent

    // Status.
    Color success;          // status/success
    Color successSoft;      // status/success-bg
    Color warning;          // status/warning
    Color warningSoft;      // status/warning-bg
    Color danger;           // status/danger: destructive actions, errors
    Color dangerSoft;       // status/danger-bg
    Color info;             // status/info
    Color infoSoft;         // status/info-bg

    // Controls.
    Color controlHover;     // control/hover: ghost and icon buttons under the pointer
    Color controlPressed;   // control/pressed
    Color selection;        // selection: selected row, text selection
    Color selectionText;    // selection/text
    Color selectionMarker;  // selection/marker: the 3x16 bar of the selected row
    Color focus;            // focus: focus rings
    Color thumb;            // scrollbar/thumb
    Color thumbHover;       // scrollbar/thumb-hover
    Color tooltip;          // tooltip/bg
    Color tooltipText;      // tooltip/text
    Color scrim;            // scrim: over the window behind a dialog sheet
    Color shadow;           // shadow: the colour of drop shadows (alpha applied by the user)

    // File kinds, by icon colour.
    Color kindFolder;       // kind/folder
    Color kindProgram;      // kind/program
    Color kindFile;         // kind/file

    // Text editing (TextEdit): the caret's line, the line numbers, the
    // syntax colours (plain text is `text`) and the other matches of a search.
    Color lineHighlight;    // editor/line
    Color lineNumber;       // editor/line-number
    Color lineNumberCurrent;// editor/line-number-current
    Color findMatch;        // editor/find
    Color syntaxKeyword;    // syntax/keyword: if, return, def, ...
    Color syntaxType;       // syntax/type: int, char, bool, class names
    Color syntaxString;     // syntax/string
    Color syntaxNumber;     // syntax/number
    Color syntaxComment;    // syntax/comment
    Color syntaxPreproc;    // syntax/preproc: #include, #define; Markdown headings
    Color syntaxFunction;   // syntax/function: a name called

    // Window frames (the compositor).
    Color windowBorder;     // window/border: 1 px inside the edge
    Color closeHover;       // window/close-hover
    Color closeGlyph;       // window/close-glyph: the x on closeHover
    Color appMark;          // window/app-mark: the tile behind the title bar's icon
    Color appMarkGlyph;     // window/app-mark-glyph

    // Desktop (the compositor).
    Color taskbar;          // taskbar/bg
    Color taskbarBorder;    // taskbar/border
    Color tileActive;       // taskbar/tile-active: the focused app's tile, an open tray popup's button
    Color tileHover;        // taskbar/tile-hover
    Color running;          // taskbar/running: the dot under a running app
    Color startButton;      // start/bg
    Color startMark;        // start/mark
    Color wallpaperTop;     // wallpaper/top, /middle, /bottom: the default wallpaper's gradient
    Color wallpaperMiddle;
    Color wallpaperBottom;
    Color wallpaperArc;     // wallpaper/arc, /fold: its two shapes
    Color wallpaperFold;

    // Sizes, in pixels.
    int padding;            // space/2: inside controls
    int spacing;            // space/2: between related controls
    int gap;                // space/4: around groups
    int rowRadius;          // radius/row: rows, chips, sidebar items
    int radius;             // radius/control: buttons, fields, tooltips
    int tileRadius;         // radius/tile: app tiles, the start button
    int cardRadius;         // radius/card: cards, popups, dialogs
    int taskbarRadius;      // radius/taskbar
    int windowRadius;       // radius/window
    int controlHeight;      // size/compact: buttons and fields in toolbars and forms
    int controlHeightLarge; // size/control: buttons in dialogs, settings rows
    int touchHeight;        // size/touch
    int rowHeight;          // size/row: list rows (the selection is 2 px shorter)
    int titleBarHeight;     // size/title-bar
    int toolbarHeight;      // size/toolbar
    int statusHeight;       // size/status
    int sidebarWidth;       // size/sidebar
    int scrollBarWidth;     // size/scrollbar
    int checkSize;          // size/check: check box and radio
    int iconSize;           // size/icon: icons in content

    bool dark;              // the mode is "dark"

    // Type (the "type" section; sizes in em pixels).
    const Font& font() const;           // body: Regular 13, text and rows
    const Font& fontMedium() const;     // body-strong: Medium 13, buttons, selected items
    const Font& fontTitle() const;      // title: SemiBold 14, window titles, headings
    const Font& fontHeading() const;    // heading: SemiBold 20, a page's title
    const Font& fontSmall() const;      // small: Regular 12, status lines, captions
    const Font& fontSmallMedium() const;// small-strong: Medium 12, column headers, field labels
    const Font& fontLabel() const;      // label: SemiBold 12, section labels in sentence case
    const Font& fontMono() const;       // mono: JetBrains Mono 13, terminals, code, logs

    // Any token or palette colour of the theme by name, also the ones this
    // struct has no field for (an app's own); `fallback` when there is none.
    Color color(const char* name, Color fallback) const;
    // A "geometry" value by name, or `fallback`.
    int metric(const char* name, int fallback) const;
    // The theme's name ("Zandex") and mode ("light", "dark").
    const char* name() const;
    const char* mode() const;
    // The accent colours the theme offers, and the chosen one's id (the
    // first's when the user chose none, or one the theme lacks).
    int accent_count() const;
    const ThemeAccent* accent_at(int index) const;
    const char* accent_id() const;
};

// Loaded on first use. The reference stays valid: a reload changes the
// fields in place.
const Theme& theme();

// Reads the theme again (the files may have changed), from `home`'s
// .config/theme.json (null: $HOME). True when anything differs. Windows do
// this on their ThemeChanged event and then call theme_changed() on every
// control and on_theme_changed() on themselves; anything that copied a
// colour (a tinted icon, a colour kept in a member) makes it again there.
bool reload_theme(const char* home = nullptr);
// Moves with every reload (1 after the first load): a cache of something
// made from the theme can keep the generation it was made at.
std::uint32_t theme_generation();

// A theme colour by its field (&Theme::textDim): controls that keep one
// (Label::set_color, Panel::set_background) read it when they paint, so it
// follows a reload.
using ThemeColor = Color Theme::*;

}
