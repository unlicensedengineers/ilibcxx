#include <ui/clipboard.hpp>

#include <cstring.hpp>
#include <memory.hpp>

namespace ui {

namespace {
char* gText = nullptr;
std::size_t gLength = 0;
}

bool clipboard_set(const char* text, std::size_t length) {
    char* copy = static_cast<char*>(std::malloc(length + 1));
    if (!copy) {
        return false;
    }
    std::memcpy(copy, text, length);
    copy[length] = '\0';
    std::free(gText);
    gText = copy;
    gLength = length;
    return true;
}

const char* clipboard_text(std::size_t* length) {
    if (length) {
        *length = gText ? gLength : 0;
    }
    return gText ? gText : "";
}

}
