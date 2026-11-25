#pragma once

// Syntax highlighting for TextEdit: a small tokenizer per language that
// colours one line at a time. What spans lines (a block comment, a Python
// triple-quoted string, a Markdown code fence) is carried in a state byte
// from the end of one line to the start of the next.

#include <cstddef.hpp>
#include <cstdint.hpp>

namespace ui {

enum class Language : std::uint8_t {
    Plain,
    C,
    Cpp,
    JavaScript,
    Rust,
    Go,
    Java,
    Shell,
    Python,
    Lua,
    Json,
    Markdown,
    Make,
};

enum class TokenKind : std::uint8_t {
    Plain,
    Keyword,
    Type,
    String,
    Number,
    Comment,
    Preproc,
    Function,
};

// A coloured stretch of a line; what no token covers is plain text.
struct Token {
    std::uint32_t start;
    std::uint32_t length;
    TokenKind kind;
};

// By the file name (extension, or names such as Makefile), else by a "#!"
// first line; Plain when neither tells.
Language language_for(const char* path, const char* text = nullptr, std::size_t length = 0);
// "C", "C++", "Python", ... ("Plain text" for Plain).
const char* language_name(Language language);

// Tokens of one line (`line`, without its '\n'), in order. `state` is the
// state at the line's start and is left as the state at its end; 0 at the top
// of a file. Returns how many tokens were written (at most `max`; a line with
// more ends uncoloured).
int tokenize_line(Language language, const char* line, std::size_t length, std::uint8_t& state,
                  Token* tokens, int max);

}
