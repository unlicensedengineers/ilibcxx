#include <ui/clipboard.hpp>

#include <instantos/clipboard.h>

#include <cstring.hpp>
#include <memory.hpp>

namespace ui {

namespace {
// The last text read, kept until the clipboard changes.
char* gText = nullptr;
std::size_t gLength = 0;
uint64_t gSequence = 0;
}

bool clipboard_set(const char* text, std::size_t length) {
    return ic_set_text(text, length) >= 0;
}

const char* clipboard_text(std::size_t* length) {
    const uint64_t sequence = ic_sequence();
    if (sequence != gSequence || !gText) {
        std::free(gText);
        gText = nullptr;
        gLength = 0;
        // The size first, then the text; it may change in between (another
        // program copied), so read until a whole one fits.
        for (int attempt = 0; attempt < 4; ++attempt) {
            const int64_t size = ic_get(0, "text/plain", nullptr, 0);
            if (size < 0) {
                break;
            }
            char* text = static_cast<char*>(std::malloc(static_cast<std::size_t>(size) + 1));
            if (!text) {
                break;
            }
            const int64_t got = ic_get(0, "text/plain", text, static_cast<uint64_t>(size));
            if (got == size) {
                text[size] = '\0';
                gText = text;
                gLength = static_cast<std::size_t>(size);
                break;
            }
            std::free(text);
        }
        gSequence = sequence;
    }
    if (length) {
        *length = gText ? gLength : 0;
    }
    return gText ? gText : "";
}

}
