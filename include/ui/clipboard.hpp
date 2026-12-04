#pragma once

// Cut, copy and paste: the system's clipboard (the kernel keeps it and its
// history, <instantos/clipboard.h>; Super+V shows the history), so text moves
// between every program. Apps use these calls for text.

#include <cstddef.hpp>

namespace ui {

// Puts `length` bytes of `text` (UTF-8) on the clipboard. False when it could
// not (out of memory, too large).
bool clipboard_set(const char* text, std::size_t length);
// The clipboard's text (NUL-terminated) and its length; "" when the clipboard
// is empty or holds no text (an image). Valid until the next call.
const char* clipboard_text(std::size_t* length = nullptr);

}
