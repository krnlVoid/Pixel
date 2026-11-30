#pragma once

// Text input/output primitives shared by the shell front end and its views.
// This header deliberately has no dependency on Shell so it can be used by
// framebuffer, SDL and script front ends alike.

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <iostream>
#include <mutex>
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

        if (::tcgetattr(STDIN_FILENO, &state.original) != 0)
            return;

        termios raw = state.original;
        raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO | ISIG));
        // Ctrl-S (0x13) must reach InputDecoder instead of being swallowed by
        // the tty's software flow control (U20 follow-up).
        raw.c_iflag &= static_cast<tcflag_t>(~IXON);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;

        state.active = ::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }

    ~RawTerminal() {
        if (state.active)
            ::tcsetattr(STDIN_FILENO, TCSANOW, &state.original);
    }

    RawTerminal(const RawTerminal&) = delete;
    RawTerminal& operator=(const RawTerminal&) = delete;

private:
    struct State {
        termios original {};
        bool active = false;
    } state;
};

inline int readByte() {
    unsigned char byte = 0;

    for (;;) {
        const ssize_t count = ::read(STDIN_FILENO, &byte, 1);

        if (count == 1)
            return static_cast<int>(byte);

        // A signal (e.g. SIGWINCH) interrupts read(); retry instead of
        // reporting a spurious EOF and ending the shell loop.
        if (count < 0 && errno == EINTR)
            continue;

        return -1; // EOF or a real read error.
    }
}

inline std::string readLine() {
    std::string line;
    if (!std::getline(std::cin, line)) {
        // EOF without a trailing newline still leaves a complete final line
        // in `line`; only a truly empty read has nothing to deliver.
        return !line.empty() ? line : std::string{};
    }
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
    struct Identity {
        KeyCode code = KeyCode::None;
        int raw = -1;
    } identity;

    struct Content {
        std::string text;
        bool eof = false;
    } content;
};

inline InputEvent makeKeyEvent(KeyCode key, int raw = -1) {
    InputEvent event;
    event.identity.code = key;
    event.identity.raw = raw;
    return event;
}

inline InputEvent makeTextEvent(std::string text, int raw = -1) {
    InputEvent event;
    event.identity.code = KeyCode::Text;
    event.content.text = std::move(text);
    event.identity.raw = raw;
    return event;
}

inline InputEvent makeEofEvent(int raw = -1) {
    InputEvent event;
    event.content.eof = true;
    event.identity.raw = raw;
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
    if (lead < 0x80u)
        return 1;
    // C0/C1 are overlong 2-byte leads; F5..FF are beyond Unicode's range.
    if (lead >= 0xC2u && lead <= 0xDFu)
        return 2;
    if (lead >= 0xE0u && lead <= 0xEFu)
        return 3;
    if (lead >= 0xF0u && lead <= 0xF4u)
        return 4;
    return 0; // continuation byte or otherwise invalid lead
}

inline InputEvent makeReplacementEvent(int raw = -1) {
    return makeTextEvent("\xEF\xBF\xBD", raw); // U+FFFD
}

// Turns a byte stream into logical input events. The reader/ready pair makes
// the decoder testable without a terminal: a test can feed ESC [ A directly
// and verify that IO reports KeyCode::Up before any Shell code is involved.
class InputDecoder {
public:
    using ByteReader = std::function<int()>;
    using ByteReady = std::function<bool()>;

    struct Source {
        ByteReader reader;
        ByteReady ready;
        std::deque<int> buffered;
    } source;

    InputDecoder()
        : source{&readByte, [] { return stdinByteReady(); }, {}} {}

    InputDecoder(ByteReader reader, ByteReady ready = [] {
        return stdinByteReady();
    })
        : source{std::move(reader), std::move(ready), {}} {}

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

        const int length = utf8SequenceLength(lead);

        if (length == 0) {
            InputEvent invalid = makeReplacementEvent(first);
            invalid.identity.code = KeyCode::Unknown;
            return invalid;
        }

        std::string bytes(1, static_cast<char>(lead));
        bool valid = true;

        for (int i = 1; i < length; ++i) {
            const int continuation = readOptional();

            if (continuation < 0) {
                valid = false; // truncated sequence
                break;
            }

            const unsigned char byte =
                static_cast<unsigned char>(continuation);

            if ((byte & 0xC0u) != 0x80u) {
                pushBack(continuation); // let the next event decode this byte
                valid = false;
                break;
            }

            // Reject overlong forms, UTF-16 surrogates and values above
            // U+10FFFF by constraining the first continuation byte.
            if (i == 1 &&
                ((lead == 0xE0u && byte < 0xA0u) ||
                 (lead == 0xEDu && byte > 0x9Fu) ||
                 (lead == 0xF0u && byte < 0x90u) ||
                 (lead == 0xF4u && byte > 0x8Fu))) {
                valid = false;
                break;
            }

            bytes.push_back(static_cast<char>(byte));
        }

        if (!valid)
            return makeReplacementEvent(first);

        return makeTextEvent(std::move(bytes), first);
    }

private:
    static constexpr int timeoutMarker = -2;

    bool hasBuffered() const {
        return !source.buffered.empty();
    }

    bool ready() {
        return hasBuffered() || source.ready;
    }

    int read() {
        if (hasBuffered()) {
            const int value = source.buffered.front();
            source.buffered.pop_front();
            return value;
        }

        return source.reader ? source.reader() : -1;
    }

    int readOptional() {
        if (!ready())
            return timeoutMarker;

        return read();
    }

    void pushBack(int value) {
        source.buffered.push_front(value);
    }

    InputEvent readEscape() {
        const int second = readOptional();

        if (second < 0)
            return makeKeyEvent(KeyCode::Escape, 27);

        if (second != '[' && second != 'O') {
            // A lone ESC followed by a printable key must not swallow that
            // key: hand it back to the decoder as the next event.
            pushBack(second);
            return makeKeyEvent(KeyCode::Unknown, 27);
        }

        const bool csi = second == '[';
        std::string sequence;

        if (!csi) {
            // SS3 normally carries a single final byte (ESC O A), but some
            // terminals send parameters before the final byte (ESC O 5 ~).
            for (;;) {
                const int value = readOptional();

                if (value < 0)
                    return makeKeyEvent(KeyCode::Unknown, 27);

                const unsigned char byte =
                    static_cast<unsigned char>(value);

                if (byte >= 0x40u && byte <= 0x7Eu) {
                    sequence.push_back(static_cast<char>(byte));
                    break;
                }

                if (byte < 0x30u || byte > 0x3Fu) {
                    pushBack(value);
                    return makeKeyEvent(KeyCode::Unknown, 27);
                }

                sequence.push_back(static_cast<char>(byte));
            }
        } else {
            // Consume the complete CSI: parameter bytes (0x30-0x3F),
            // intermediate bytes (0x20-0x2F) and the final byte (0x40-0x7E).
            // Stopping after the first parameter misclassifies ESC [ 1 ; 5 A
            // as Home.
            for (;;) {
                const int value = readOptional();

                if (value < 0)
                    return makeKeyEvent(KeyCode::Unknown, 27);

                const unsigned char byte =
                    static_cast<unsigned char>(value);

                if (byte >= 0x40u && byte <= 0x7Eu) {
                    sequence.push_back(static_cast<char>(byte));
                    break;
                }

                if (byte < 0x20u || byte > 0x3Fu) {
                    pushBack(value);
                    return makeKeyEvent(KeyCode::Unknown, 27);
                }

                sequence.push_back(static_cast<char>(byte));
            }
        }

        // Only unmodified sequences are mapped; anything with parameters or
        // an unrecognised final byte stays Unknown.
        if (sequence == "A" || sequence == "OA")
            return makeKeyEvent(KeyCode::Up, 27);
        if (sequence == "B" || sequence == "OB")
            return makeKeyEvent(KeyCode::Down, 27);
        if (sequence == "C" || sequence == "OC")
            return makeKeyEvent(KeyCode::Right, 27);
        if (sequence == "D" || sequence == "OD")
            return makeKeyEvent(KeyCode::Left, 27);
        if (sequence == "H" || sequence == "OH" || sequence == "1~" ||
            sequence == "7~")
            return makeKeyEvent(KeyCode::Home, 27);
        if (sequence == "F" || sequence == "OF" || sequence == "4~" ||
            sequence == "8~")
            return makeKeyEvent(KeyCode::End, 27);
        if (sequence == "5~")
            return makeKeyEvent(KeyCode::PageUp, 27);
        if (sequence == "6~")
            return makeKeyEvent(KeyCode::PageDown, 27);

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
//
// SIGPIPE disposition is process-wide, so installation and restoration are
// serialised and reference counted across all instances/threads.
inline std::mutex& sigPipeMutex() {
    static std::mutex mutex;
    return mutex;
}

inline int& sigPipeUsers() {
    static int users = 0;
    return users;
}

inline struct sigaction& sigPipeOriginal() {
    static struct sigaction original {};
    return original;
}

inline bool& sigPipeInstalled() {
    static bool installed = false;
    return installed;
}

class IgnoreSigPipe {
public:
    IgnoreSigPipe() {
        std::lock_guard<std::mutex> lock(sigPipeMutex());

        if (sigPipeUsers() == 0 && !sigPipeInstalled()) {
            struct sigaction ignore {};
            ignore.sa_handler = SIG_IGN;
            sigemptyset(&ignore.sa_mask);

            if (::sigaction(SIGPIPE, &ignore, &sigPipeOriginal()) == 0)
                sigPipeInstalled() = true;
        }

        ++sigPipeUsers();
    }

    ~IgnoreSigPipe() {
        std::lock_guard<std::mutex> lock(sigPipeMutex());

        if (sigPipeUsers() > 0)
            --sigPipeUsers();

        if (sigPipeUsers() == 0 && sigPipeInstalled()) {
            ::sigaction(SIGPIPE, &sigPipeOriginal(), nullptr);
            sigPipeInstalled() = false;
        }
    }

    IgnoreSigPipe(const IgnoreSigPipe&) = delete;
    IgnoreSigPipe& operator=(const IgnoreSigPipe&) = delete;
    IgnoreSigPipe(IgnoreSigPipe&&) = delete;
    IgnoreSigPipe& operator=(IgnoreSigPipe&&) = delete;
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
    struct Buffer {
        std::string value;
    } buffer;

    struct History {
        std::vector<std::string> entries;
        std::size_t position = 0;
    } history;

    void insertText(const std::string& text) {
        Pixel::IO::insertText(buffer.value, text);
    }

    void backspace() {
        Pixel::IO::backspace(buffer.value);
    }

    void clear() {
        buffer.value.clear();
    }

    void remember() {
        if (!buffer.value.empty())
            history.entries.push_back(buffer.value);

        history.position = history.entries.size();
    }

    void historyBack() {
        if (history.entries.empty())
            return;

        if (history.position > 0)
            --history.position;

        buffer.value = history.entries[history.position];
    }

    void historyForward() {
        if (history.entries.empty())
            return;

        if (history.position + 1 < history.entries.size()) {
            ++history.position;
            buffer.value = history.entries[history.position];
        } else {
            history.position = history.entries.size();
            buffer.value.clear();
        }
    }
};

class TextOutput {
public:
    static constexpr std::size_t maxLines = 200;

    struct Buffer {
        std::deque<std::string> lines;
        std::size_t scrollOffset = 0;
    } buffer;

    void print(std::string line) {
        Pixel::IO::appendLine(buffer.lines, std::move(line), maxLines);
    }

    void error(const std::string& message) {
        print("error: " + message);
    }

    void clear() {
        buffer.lines.clear();
        buffer.scrollOffset = 0;
    }

    void scrollBack(std::size_t count = 1) {
        Pixel::IO::scrollBack(buffer.scrollOffset, count);
    }

    void scrollForward(std::size_t count = 1) {
        Pixel::IO::scrollForward(buffer.scrollOffset, count);
    }

    void scrollToBottom() {
        Pixel::IO::scrollToBottom(buffer.scrollOffset);
    }

    void scrollToTop(std::size_t visibleLinesCount = 1) {
        Pixel::IO::scrollToTop(
            buffer.scrollOffset,
            buffer.lines.size(),
            std::max<std::size_t>(1, visibleLinesCount)
        );
    }

    std::vector<std::string> visibleLines(std::size_t count) const {
        return Pixel::IO::visibleLines(buffer.lines, count, buffer.scrollOffset);
    }
};

template <typename Screen, typename View>
void renderTTY(Screen& screen, View& view, std::uint32_t background) {
    screen.clear(background);
    view.drawTo(screen);
}

} // namespace Pixel::IO
