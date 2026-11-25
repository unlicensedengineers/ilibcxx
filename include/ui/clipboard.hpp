#pragma once

// The clipboard for cut, copy and paste. For now it belongs to the process
// (the system has no shared clipboard yet), so text moves between the
// controls of one app; apps use only these calls, so a system-wide one can
// replace it without changing them.

#include <cstddef.hpp>

namespace ui {

// Keeps a copy of `length` bytes of `text`. False when out of memory.
bool clipboard_set(const char* text, std::size_t length);
// The clipboard's text (NUL-terminated) and its length; "" when empty.
const char* clipboard_text(std::size_t* length = nullptr);

}
