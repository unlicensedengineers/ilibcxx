#pragma once

#include <cstddef.hpp>
#include <cstdint.hpp>
#include <cstdarg.hpp>
#include <cstring.hpp>

namespace std {
inline int vsnprintf(char* buffer, size_t size, const char* format, std::va_list args) noexcept {
    if (format == nullptr) {
        return -1;
    }

    size_t written = 0;
    char temp[32];

    auto append_char = [&](char c) {
        if (written + 1 < size) {
            buffer[written] = c;
        }
        ++written;
    };

    auto append_buffer = [&](const char* data, size_t length) {
        for (size_t i = 0; i < length; ++i) {
            append_char(data[i]);
        }
    };

    const char* current = format;
    while (*current != '\0') {
        if (*current != '%') {
            append_char(*current);
            ++current;
            continue;
        }

        ++current;
        if (*current == '%') {
            append_char('%');
            ++current;
            continue;
        }

        // Flags and a width: "%02d", "%-8s", "%4u".
        bool zero_pad = false;
        bool left = false;
        while (*current == '0' || *current == '-') {
            if (*current == '0') zero_pad = true;
            else left = true;
            ++current;
        }
        size_t width = 0;
        while (*current >= '0' && *current <= '9') {
            width = width * 10 + static_cast<size_t>(*current - '0');
            ++current;
        }
        if (left) zero_pad = false;
        // What a conversion made, padded to the width (zeros after a sign).
        auto append_padded = [&](const char* data, size_t length, bool numeric) {
            const size_t fill = width > length ? width - length : 0;
            if (left) {
                append_buffer(data, length);
                for (size_t i = 0; i < fill; ++i) append_char(' ');
                return;
            }
            if (zero_pad && numeric) {
                size_t start = 0;
                if (length > 0 && data[0] == '-') {
                    append_char('-');
                    start = 1;
                }
                for (size_t i = 0; i < fill; ++i) append_char('0');
                append_buffer(data + start, length - start);
                return;
            }
            for (size_t i = 0; i < fill; ++i) append_char(' ');
            append_buffer(data, length);
        };

        bool long_long = false;
        if (*current == 'l') {
            ++current;
            if (*current == 'l') {
                long_long = true;
                ++current;
            }
        }

        char specifier = *current;
        if (specifier == '\0') {
            break;
        }

        if (specifier == 's') {
            const char* string = va_arg(args, const char*);
            if (string == nullptr) {
                string = "(null)";
            }
            append_padded(string, std::strlen(string), false);
        } else if (specifier == 'c') {
            char value = static_cast<char>(va_arg(args, int));
            append_padded(&value, 1, false);
        } else if (specifier == 'd' || specifier == 'i') {
            long long value = long_long ? va_arg(args, long long) : va_arg(args, int);
            bool negative = value < 0;
            unsigned long long unsigned_value = negative ? static_cast<unsigned long long>(-value) : static_cast<unsigned long long>(value);
            size_t index = 0;
            if (unsigned_value == 0) {
                temp[index++] = '0';
            } else {
                while (unsigned_value != 0 && index < sizeof(temp) - 1) {
                    temp[index++] = static_cast<char>('0' + (unsigned_value % 10));
                    unsigned_value /= 10;
                }
            }
            if (negative) {
                temp[index++] = '-';
            }
            for (size_t i = 0; i < index / 2; ++i) {
                char swap = temp[i];
                temp[i] = temp[index - i - 1];
                temp[index - i - 1] = swap;
            }
            append_padded(temp, index, true);
        } else if (specifier == 'u') {
            unsigned long long value = long_long ? va_arg(args, unsigned long long) : va_arg(args, unsigned int);
            size_t index = 0;
            if (value == 0) {
                temp[index++] = '0';
            } else {
                while (value != 0 && index < sizeof(temp) - 1) {
                    temp[index++] = static_cast<char>('0' + (value % 10));
                    value /= 10;
                }
            }
            for (size_t i = 0; i < index / 2; ++i) {
                char swap = temp[i];
                temp[i] = temp[index - i - 1];
                temp[index - i - 1] = swap;
            }
            append_padded(temp, index, true);
        } else if (specifier == 'x' || specifier == 'X' || specifier == 'p') {
            unsigned long long value = specifier == 'p' ? reinterpret_cast<unsigned long long>(va_arg(args, void*)) : (long_long ? va_arg(args, unsigned long long) : va_arg(args, unsigned int));
            const char* digits = specifier == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            size_t index = 0;
            if (value == 0) {
                temp[index++] = '0';
            } else {
                while (value != 0 && index < sizeof(temp) - 1) {
                    temp[index++] = digits[value & 0xF];
                    value >>= 4;
                }
            }
            if (specifier == 'p') {
                temp[index++] = 'x';
                temp[index++] = '0';
            }
            for (size_t i = 0; i < index / 2; ++i) {
                char swap = temp[i];
                temp[i] = temp[index - i - 1];
                temp[index - i - 1] = swap;
            }
            append_padded(temp, index, true);
        } else {
            append_char('%');
            append_char(specifier);
        }

        ++current;
    }

    if (size != 0) {
        const size_t write_count = written < (size - 1) ? written : (size - 1);
        if (buffer != nullptr) {
            buffer[write_count] = '\0';
        }
    }

    return static_cast<int>(written);
}

inline int snprintf(char* buffer, size_t size, const char* format, ...) noexcept {
    std::va_list args;
    va_start(args, format);
    int result = vsnprintf(buffer, size, format, args);
    va_end(args);
    return result;
}
}
