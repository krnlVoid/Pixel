#pragma once

// Text input/output primitives shared by the shell front end and its views.
// This header deliberately has no dependency on Shell so it can be used by
// framebuffer, SDL and script front ends alike.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <csignal>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace Pixel::IO {

inline constexpr std::uint32_t ttyBackground = 0xFF101010u;

inline std::string lower(std::string value) {
    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        }
    );
    return value;
}

inline std::string upper(std::string value) {
    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        }
    );
    return value;
}

inline std::string trim(const std::string& value) {
    std::size_t first = 0;

    while (first < value.size() &&
           std::isspace(static_cast<unsigned char>(value[first])) != 0)
        ++first;

    std::size_t last = value.size();

    while (last > first &&
           std::isspace(static_cast<unsigned char>(value[last - 1])) != 0)
        --last;

    return value.substr(first, last - first);
}

inline bool containsIgnoreCase(
    const std::string& text,
    const std::string& needle
) {
    if (needle.empty())
        return true;

    return lower(text).find(lower(needle)) != std::string::npos;
}

// Split process output into shell scrollback lines. A trailing newline does
// not create an extra blank line, but deliberately empty lines inside the
// output are preserved.
inline std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;

    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);

        if (end == std::string::npos) {
            if (start < text.size())
                lines.push_back(text.substr(start));
            break;
        }

        std::string line = text.substr(start, end - start);

        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        lines.push_back(std::move(line));
        start = end + 1;
    }

    return lines;
}

inline std::string joinLines(const std::vector<std::string>& lines) {
    if (lines.empty())
        return {};

    std::string result;

    for (const std::string& line : lines) {
        result += line;
        result.push_back('\n');
    }

    return result;
}

// POSIX single-quote escaping. Used when a translated PowerShell argument is
// inserted back into a /bin/sh -c command line.
inline std::string quoteArgument(const std::string& value) {
    if (value.empty())
        return "''";

    bool safe = true;

    for (const char c : value) {
        const unsigned char byte = static_cast<unsigned char>(c);
        const bool plain =
            std::isalnum(byte) != 0 ||
            c == '_' || c == '@' || c == '%' || c == '+' ||
            c == '=' || c == ',' || c == ':' || c == '.' ||
            c == '/' || c == '-';

        if (!plain) {
            safe = false;
            break;
        }
    }

    if (safe)
        return value;

    std::string quoted = "'";

    for (const char c : value) {
        if (c == '\'')
            quoted += "'\\''";
        else
            quoted.push_back(c);
    }

    quoted.push_back('\'');
    return quoted;
}

inline bool hasShellMetacharacters(const std::string& text) {
    for (const char c : text) {
        switch (c) {
            case '>':
            case '<':
            case '&':
            case ';':
            case '`':
            case '*':
            case '?':
            case '[':
            case '(':
            case ')':
                return true;
            default:
                break;
        }
    }

    return text.find("$(") != std::string::npos;
}

inline void appendLine(
    std::deque<std::string>& lines,
    std::string line,
    std::size_t maxLines = 200
) {
    lines.push_back(std::move(line));

    while (lines.size() > maxLines)
        lines.pop_front();
}

inline std::vector<std::string> visibleLines(
    const std::deque<std::string>& lines,
    std::size_t count
) {
    if (count >= lines.size())
        return std::vector<std::string>(lines.begin(), lines.end());

    return std::vector<std::string>(
        lines.end() - static_cast<std::ptrdiff_t>(count),
        lines.end()
    );
}

// Scroll offset 0 means "newest line at the bottom". A positive offset hides
// that many of the newest lines and shows older scrollback instead.
inline std::size_t scrollLimit(
    std::size_t totalLines,
    std::size_t visibleLinesCount
) {
    return totalLines > visibleLinesCount
        ? totalLines - visibleLinesCount
        : 0;
}

inline std::size_t clampScrollOffset(
    std::size_t offset,
    std::size_t totalLines,
    std::size_t visibleLinesCount
) {
    return std::min(offset, scrollLimit(totalLines, visibleLinesCount));
}

inline void scrollBack(std::size_t& offset, std::size_t lines = 1) {
    offset += lines;
}

inline void scrollForward(std::size_t& offset, std::size_t lines = 1) {
    offset = lines >= offset ? 0 : offset - lines;
}

inline void scrollToBottom(std::size_t& offset) {
    offset = 0;
}

inline void scrollToTop(
    std::size_t& offset,
    std::size_t totalLines,
    std::size_t visibleLinesCount
) {
    offset = scrollLimit(totalLines, visibleLinesCount);
}

inline std::vector<std::string> visibleLines(
    const std::deque<std::string>& lines,
    std::size_t count,
    std::size_t scrollOffset
) {
    const std::size_t offset =
        clampScrollOffset(scrollOffset, lines.size(), count);

    const std::size_t end = lines.size() - offset;
    const std::size_t begin = end > count ? end - count : 0;

    return std::vector<std::string>(
        lines.begin() + static_cast<std::ptrdiff_t>(begin),
        lines.begin() + static_cast<std::ptrdiff_t>(end)
    );
}

template <typename Sink>
void printLines(Sink& sink, const std::vector<std::string>& lines) {
    for (const std::string& line : lines)
        sink.print(line);
}

// Raw mode is only needed when stdin is a real terminal. In a pipe the
// canonical reader still works line by line, which is useful for tests.
class RawTerminal {
public:
    RawTerminal() {
        if (!::isatty(STDIN_FILENO))
            return;

        if (::tcgetattr(STDIN_FILENO, &original_) != 0)
            return;

        termios raw = original_;
        raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO | ISIG));
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;

        active_ = ::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }

    ~RawTerminal() {
        if (active_)
            ::tcsetattr(STDIN_FILENO, TCSANOW, &original_);
    }

    RawTerminal(const RawTerminal&) = delete;
    RawTerminal& operator=(const RawTerminal&) = delete;

private:
    termios original_ {};
    bool active_ = false;
};

inline int readByte() {
    unsigned char byte = 0;
    const ssize_t count = ::read(STDIN_FILENO, &byte, 1);

    if (count == 1)
        return static_cast<int>(byte);

    return -1; // EOF or read error: both end the shell loop.
}

inline std::string readLine() {
    std::string line;
    if (!std::getline(std::cin, line))
        return {};
    return line;
}

// Logical keys produced by the terminal input decoder. The shell consumes
// these events; IO never depends on Shell and never touches Session::input.
enum class KeyCode {
    None,
    Text,
    Up,
    Down,
    Left,
    Right,
    PageUp,
    PageDown,
    Home,
    End,
    Enter,
    Backspace,
    Escape,
    CtrlC,
    CtrlD,
    CtrlS,
    Unknown
};

struct InputEvent {
    KeyCode key = KeyCode::None;
    std::string text;
    bool eof = false;
    int raw = -1;
};

inline InputEvent makeKeyEvent(KeyCode key, int raw = -1) {
    InputEvent event;
    event.key = key;
    event.raw = raw;
    return event;
}

inline InputEvent makeTextEvent(std::string text, int raw = -1) {
    InputEvent event;
    event.key = KeyCode::Text;
    event.text = std::move(text);
    event.raw = raw;
    return event;
}

inline InputEvent makeEofEvent(int raw = -1) {
    InputEvent event;
    event.eof = true;
    event.raw = raw;
    return event;
}

// Escape sequences are not delivered atomically by every terminal. Poll for a
// short moment before deciding that ESC was a lone key press.
inline bool stdinByteReady(int timeoutMs = 25) {
    ::pollfd descriptor {STDIN_FILENO, POLLIN, 0};
    const int result = ::poll(&descriptor, 1, timeoutMs);

    return result > 0 &&
        (descriptor.revents & (POLLIN | POLLHUP)) != 0;
}

inline int utf8SequenceLength(unsigned char lead) {
    if ((lead & 0xE0u) == 0xC0u)
        return 2;
    if ((lead & 0xF0u) == 0xE0u)
        return 3;
    if ((lead & 0xF8u) == 0xF0u)
        return 4;
    return 1;
}

// Turns a byte stream into logical input events. The reader/ready pair makes
// the decoder testable without a terminal: a test can feed ESC [ A directly
// and verify that IO reports KeyCode::Up before any Shell code is involved.
class InputDecoder {
public:
    using ByteReader = std::function<int()>;
    using ByteReady = std::function<bool()>;

    InputDecoder()
        : reader_(&readByte),
          ready_([] { return stdinByteReady(); }) {}

    InputDecoder(ByteReader reader, ByteReady ready = [] {
        return stdinByteReady();
    })
        : reader_(std::move(reader)),
          ready_(std::move(ready)) {}

    InputEvent next() {
        const int first = read();

        if (first < 0)
            return makeEofEvent(first);

        const unsigned char lead = static_cast<unsigned char>(first);

        if (lead == 27)
            return readEscape();

        if (lead == '\r' || lead == '\n')
            return makeKeyEvent(KeyCode::Enter, first);

        switch (lead) {
            case 3:  return makeKeyEvent(KeyCode::CtrlC, first);
            case 4:  return makeKeyEvent(KeyCode::CtrlD, first);
            case 19: return makeKeyEvent(KeyCode::CtrlS, first);
            case 8:
            case 127: return makeKeyEvent(KeyCode::Backspace, first);
            default: break;
        }

        if (lead < 32)
            return makeKeyEvent(KeyCode::Unknown, first);

        if (lead < 128)
            return makeTextEvent(
                std::string(1, static_cast<char>(lead)),
                first
            );

        int length = utf8SequenceLength(lead);
        std::string bytes(1, static_cast<char>(lead));

        for (int i = 1; i < length; ++i) {
            const int continuation = readOptional();

            if (continuation < 0)
                break;

            bytes.push_back(
                static_cast<char>(static_cast<unsigned char>(continuation))
            );
        }

        return makeTextEvent(std::move(bytes), first);
    }

private:
    static constexpr int timeoutMarker = -2;

    std::deque<int> buffered_;
    ByteReader reader_;
    ByteReady ready_;

    bool hasBuffered() const {
        return !buffered_.empty();
    }

    bool ready() {
        return hasBuffered() || (ready_ && ready_());
    }

    int read() {
        if (hasBuffered()) {
            const int value = buffered_.front();
            buffered_.pop_front();
            return value;
        }

        return reader_ ? reader_() : -1;
    }

    int readOptional() {
        if (!ready())
            return timeoutMarker;

        return read();
    }

    void pushBack(int value) {
        buffered_.push_front(value);
    }

    void consumeExpected(int expected) {
        const int value = readOptional();

        if (value >= 0 && value != expected)
            pushBack(value);
    }

    InputEvent readEscape() {
        const int second = readOptional();

        if (second < 0)
            return makeKeyEvent(KeyCode::Escape, 27);

        if (second != '[' && second != 'O')
            return makeKeyEvent(KeyCode::Unknown, 27);

        const int code = readOptional();

        if (code < 0)
            return makeKeyEvent(KeyCode::Escape, 27);

        switch (code) {
            case 'A': return makeKeyEvent(KeyCode::Up, 27);
            case 'B': return makeKeyEvent(KeyCode::Down, 27);
            case 'C': return makeKeyEvent(KeyCode::Right, 27);
            case 'D': return makeKeyEvent(KeyCode::Left, 27);
            case 'H': return makeKeyEvent(KeyCode::Home, 27);
            case 'F': return makeKeyEvent(KeyCode::End, 27);
            case '1':
                consumeExpected('~');
                return makeKeyEvent(KeyCode::Home, 27);
            case '4':
                consumeExpected('~');
                return makeKeyEvent(KeyCode::End, 27);
            case '5':
                consumeExpected('~');
                return makeKeyEvent(KeyCode::PageUp, 27);
            case '6':
                consumeExpected('~');
                return makeKeyEvent(KeyCode::PageDown, 27);
            case '7': return makeKeyEvent(KeyCode::Home, 27);
            case '8': return makeKeyEvent(KeyCode::End, 27);
            default: break;
        }

        return makeKeyEvent(KeyCode::Unknown, 27);
    }
};

inline InputEvent readInput() {
    static InputDecoder decoder;
    return decoder.next();
}

inline InputEvent readInput(
    InputDecoder::ByteReader reader,
    InputDecoder::ByteReady ready
) {
    InputDecoder decoder(std::move(reader), std::move(ready));
    return decoder.next();
}

inline InputEvent readInput(InputDecoder::ByteReader reader) {
    return readInput(std::move(reader), [] {
        return stdinByteReady();
    });
}

// Prevents the host process from dying when a child exits before all of its
// piped stdin has been written. The previous handler is restored on scope
// exit; interpreter command execution uses one instance per child.
class IgnoreSigPipe {
public:
    IgnoreSigPipe() {
        struct sigaction ignore {};
        ignore.sa_handler = SIG_IGN;
        sigemptyset(&ignore.sa_mask);

        if (::sigaction(SIGPIPE, &ignore, &original_) == 0)
            active_ = true;
    }

    ~IgnoreSigPipe() {
        if (active_)
            ::sigaction(SIGPIPE, &original_, nullptr);
    }

    IgnoreSigPipe(const IgnoreSigPipe&) = delete;
    IgnoreSigPipe& operator=(const IgnoreSigPipe&) = delete;

private:
    struct sigaction original_ {};
    bool active_ = false;
};

inline void insertText(std::string& input, const std::string& text) {
    for (const char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);

        // ASCII controls are handled as keys; UTF-8 bytes pass through.
        if (byte >= 32 && byte != 127)
            input.push_back(c);
    }
}

inline void backspace(std::string& input) {
    while (!input.empty() &&
           (static_cast<unsigned char>(input.back()) & 0xC0u) == 0x80u)
        input.pop_back();

    if (!input.empty())
        input.pop_back();
}

class TextInput {
public:
    std::string value;
    std::vector<std::string> history;
    std::size_t historyPosition = 0;

    void insertText(const std::string& text) {
        Pixel::IO::insertText(value, text);
    }

    void backspace() {
        Pixel::IO::backspace(value);
    }

    void clear() {
        value.clear();
    }

    void remember() {
        if (!value.empty())
            history.push_back(value);

        historyPosition = history.size();
    }

    void historyBack() {
        if (history.empty())
            return;

        if (historyPosition > 0)
            --historyPosition;

        value = history[historyPosition];
    }

    void historyForward() {
        if (history.empty())
            return;

        if (historyPosition + 1 < history.size()) {
            ++historyPosition;
            value = history[historyPosition];
        } else {
            historyPosition = history.size();
            value.clear();
        }
    }
};

class TextOutput {
public:
    static constexpr std::size_t maxLines = 200;

    std::deque<std::string> lines;
    std::size_t scrollOffset = 0;

    void print(std::string line) {
        Pixel::IO::appendLine(lines, std::move(line), maxLines);
    }

    void error(const std::string& message) {
        print("error: " + message);
    }

    void clear() {
        lines.clear();
        scrollOffset = 0;
    }

    void scrollBack(std::size_t count = 1) {
        Pixel::IO::scrollBack(scrollOffset, count);
    }

    void scrollForward(std::size_t count = 1) {
        Pixel::IO::scrollForward(scrollOffset, count);
    }

    void scrollToBottom() {
        Pixel::IO::scrollToBottom(scrollOffset);
    }

    void scrollToTop(std::size_t visibleLinesCount = 1) {
        Pixel::IO::scrollToTop(
            scrollOffset,
            lines.size(),
            std::max<std::size_t>(1, visibleLinesCount)
        );
    }

    std::vector<std::string> visibleLines(std::size_t count) const {
        return Pixel::IO::visibleLines(lines, count, scrollOffset);
    }
};

template <typename Screen, typename View>
void renderTTY(Screen& screen, View& view, std::uint32_t background) {
    screen.clear(background);
    view.drawTo(screen);
}

} // namespace Pixel::IO
