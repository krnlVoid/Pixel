#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace Pixel::Shell::Detail {

enum class TokenKind {
    Identifier,
    Number,
    String,
    Symbol,
    Newline,
    End
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    int line = 1;

    // Source offsets let the parser distinguish "grep -i" from "a - b".
    std::size_t start = 0;
    std::size_t end = 0;
};

inline bool isIdentifierStart(unsigned char c) {
    return std::isalpha(c) != 0 || c == '_' || c == '$';
}

inline bool isIdentifierContinue(unsigned char c, char previous, char next) {
    if (std::isalnum(c) != 0 || c == '_' || c == '$')
        return true;

    const bool previousWord =
        std::isalnum(static_cast<unsigned char>(previous)) != 0;
    const bool nextWord =
        std::isalnum(static_cast<unsigned char>(next)) != 0;

    // "Get-Process" and "cmake-configure.sh" stay single words.
    if (c == '-' || c == '.')
        return previousWord && nextWord;

    // "set x=1" stays one word, while "a == b" still tokenises as '=='.
    if (c == '=')
        return previousWord && nextWord && next != '=';

    return false;
}

inline std::vector<Token> tokenize(const std::string& input) {
    std::vector<Token> tokens;
    tokens.reserve(input.size() / 4 + 8);

    std::size_t i = 0;
    int line = 1;

    const auto push = [&](
        TokenKind kind,
        std::string text,
        std::size_t start,
        std::size_t end
    ) {
        tokens.push_back(Token {
            kind,
            std::move(text),
            line,
            start,
            end
        });
    };

    while (i < input.size()) {
        const char c = input[i];

        if (c == '\n') {
            push(TokenKind::Newline, "\n", i, i + 1);
            ++line;
            ++i;
            continue;
        }

        if (c == '\r' || c == ' ' || c == '\t') {
            ++i;
            continue;
        }

        // A comment marker only starts a comment at the beginning of a word.
        // Real commands contain things like "file#1" and "https://host/path",
        // which must survive into the source handed to /bin/sh -c.
        const bool wordStart = i == 0 ||
            std::isspace(static_cast<unsigned char>(input[i - 1])) != 0;

        if (wordStart && c == '#') {
            while (i < input.size() && input[i] != '\n')
                ++i;
            continue;
        }

        if (wordStart && c == '/' && i + 1 < input.size() &&
            input[i + 1] == '/') {
            while (i < input.size() && input[i] != '\n')
                ++i;
            continue;
        }

        if (c == '"' || c == '\'') {
            const std::size_t start = i;
            const char quote = c;
            ++i;

            std::string value;

            while (i < input.size() && input[i] != quote) {
                if (input[i] == '\\' && i + 1 < input.size()) {
                    const char escaped = input[i + 1];

                    switch (escaped) {
                        case 'n': value.push_back('\n'); break;
                        case 't': value.push_back('\t'); break;
                        case 'r': value.push_back('\r'); break;
                        default: value.push_back(escaped); break;
                    }

                    i += 2;
                    continue;
                }

                if (input[i] == '\n')
                    ++line;

                value.push_back(input[i]);
                ++i;
            }

            if (i < input.size())
                ++i; // closing quote

            push(TokenKind::String, std::move(value), start, i);
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c)) != 0 ||
            (c == '.' && i + 1 < input.size() &&
             std::isdigit(static_cast<unsigned char>(input[i + 1])) != 0)) {

            const std::size_t start = i;

            while (i < input.size()) {
                const char d = input[i];

                if (std::isdigit(static_cast<unsigned char>(d)) == 0 &&
                    d != '.')
                    break;

                ++i;
            }

            push(
                TokenKind::Number,
                input.substr(start, i - start),
                start,
                i
            );
            continue;
        }

        if (isIdentifierStart(static_cast<unsigned char>(c))) {
            const std::size_t start = i;
            char previous = '\0';

            while (i < input.size()) {
                const char current = input[i];
                const char next = i + 1 < input.size() ? input[i + 1] : '\0';

                if (!isIdentifierContinue(
                        static_cast<unsigned char>(current),
                        previous,
                        next
                    ))
                    break;

                previous = current;
                ++i;
            }

            push(
                TokenKind::Identifier,
                input.substr(start, i - start),
                start,
                i
            );
            continue;
        }

        static constexpr char twoCharacterOps[][3] = {
            "==", "!=", "<=", ">=", "&&", "||"
        };

        bool matched = false;

        for (const auto& op : twoCharacterOps) {
            if (i + 1 < input.size() && input[i] == op[0] &&
                input[i + 1] == op[1]) {
                push(TokenKind::Symbol, std::string(op), i, i + 2);
                i += 2;
                matched = true;
                break;
            }
        }

        if (matched)
            continue;

        push(TokenKind::Symbol, std::string(1, c), i, i + 1);
        ++i;
    }

    push(TokenKind::End, "", input.size(), input.size());
    return tokens;
}

} // namespace Pixel::Shell::Detail
