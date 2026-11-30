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

// A quoted token remembers which quote character enclosed it: single quotes
// suppress variable expansion, double quotes do not.
enum class QuoteKind {
    None,
    Single,
    Double
};

struct Token {
    struct Identity {
        TokenKind kind = TokenKind::End;
        int line = 1;
    } identity;

    struct Content {
        std::string text;
        QuoteKind quote = QuoteKind::None;
    } content;

    // Source offsets let the parser distinguish "grep -i" from "a - b".
    struct Location {
        std::size_t start = 0;
        std::size_t end = 0;
    } location;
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

// When `unterminatedQuote` is provided it is set if the input ends while a
// quoted string is still open. Callers can then ask for another line instead
// of silently running a truncated command.
inline std::vector<Token> tokenize(
    const std::string& input,
    bool* unterminatedQuote = nullptr
) {
    std::vector<Token> tokens;
    tokens.reserve(input.size() / 4 + 8);

    if (unterminatedQuote)
        *unterminatedQuote = false;

    std::size_t i = 0;
    int line = 1;

    const auto push = [&](
        TokenKind kind,
        std::string text,
        std::size_t start,
        std::size_t end,
        QuoteKind quote = QuoteKind::None
    ) {
        tokens.push_back(Token {
            {kind, line},
            {std::move(text), quote},
            {start, end}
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

        // Keep an escaped character with its backslash so the word stays
        // contiguous ("file\#1"). The interpreter unescapes builtin words,
        // while the original source is still handed to /bin/sh unchanged.
        if (c == '\\' && i + 1 < input.size() && input[i + 1] != '\n') {
            const std::size_t start = i;
            push(
                TokenKind::Symbol,
                input.substr(i, 2),
                start,
                i + 2
            );
            i += 2;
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
            const char quoteChar = c;
            const QuoteKind quote = quoteChar == '\''
                ? QuoteKind::Single
                : QuoteKind::Double;
            ++i;

            std::string value;
            bool closed = false;

            while (i < input.size()) {
                if (input[i] == quoteChar) {
                    closed = true;
                    ++i;
                    break;
                }

                if (input[i] == '\\') {
                    if (i + 1 >= input.size()) {
                        if (unterminatedQuote)
                            *unterminatedQuote = true;
                        i = input.size();
                        break;
                    }

                    const char escaped = input[i + 1];

                    switch (escaped) {
                        case 'n': value.push_back('\n'); break;
                        case 't': value.push_back('\t'); break;
                        case 'r': value.push_back('\r'); break;
                        default: value.push_back(escaped); break;
                    }

                    if (escaped == '\n')
                        ++line;

                    i += 2;
                    continue;
                }

                if (input[i] == '\n')
                    ++line;

                value.push_back(input[i]);
                ++i;
            }

            if (!closed && unterminatedQuote)
                *unterminatedQuote = true;

            push(
                TokenKind::String,
                std::move(value),
                start,
                i,
                quote
            );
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

        // Keep "${NAME}" as one identifier token. Otherwise '}' would look
        // like the end of an if-block to the parser, even in a command word
        // such as "echo ${HOME}/bin".
        if (c == '$' && i + 1 < input.size() && input[i + 1] == '{') {
            const std::size_t start = i;
            std::size_t close = i + 2;

            while (close < input.size() && input[close] != '}')
                ++close;

            if (close < input.size()) {
                ++close;
                push(
                    TokenKind::Identifier,
                    input.substr(start, close - start),
                    start,
                    close
                );
                i = close;
                continue;
            }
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
