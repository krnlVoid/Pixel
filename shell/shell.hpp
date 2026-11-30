#pragma once

// include
#include "help.hpp"
#include "shell_interpreter.hpp"
#include "shell_view.hpp"

#include "../src/IO/text.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <ostream>
#include <string>
#include <thread>

namespace Pixel::Shell {

inline void greet(Session& session) {
    Pixel::IO::printLines(session, Help::greeting());
}

// Canonical names: FRAMEBUFFER keeps the existing Screen_/dev/fb0 surface and
// STREAMS runs a pure std::istream/std::ostream session. Neither creates or
// modifies the SDL Window owned by sh().
//
// WITH_WINDOW / WITHOUT_WINDOW are compatibility spellings of the same two
// values. They are easy to misread ("window" suggests SDL), so prefer the
// canonical names in new code.
enum class ShellMode {
    WITH_WINDOW,                // SDL
    WITHOUT_WINDOW,             // TTY
    FRAMEBUFFER = WITH_WINDOW,  
    STREAMS = WITHOUT_WINDOW    
};

} // namespace Pixel::Shell

// Compatibility wrappers for code that used the old Shell::Detail helpers.
// I/O lives in Pixel::IO; the shell only consumes it.
namespace Pixel::Shell::Detail {

using Pixel::IO::readByte;
using Pixel::IO::RawTerminal;

inline constexpr std::uint32_t ttyBackground = Pixel::IO::ttyBackground;

inline void renderTTY(_Screen::Screen_& screen, ShellView& view) {
    Pixel::IO::renderTTY(screen, view, Pixel::IO::ttyBackground);
}

inline void greet(Session& session) {
    Pixel::Shell::greet(session);
}

// Stream mode: every submitted line is printed once and removed from the
// scrollback, so piped/input-stream sessions do not accumulate 200 stale lines.
// 'cls' / 'clear' additionally emit an ANSI clear so the caller really sees the
// screen being cleared instead of only an internal buffer reset.
inline void flushSession(
    Session& session,
    std::ostream& out,
    bool clearOutput = false
) {
    if (clearOutput)
        out << "\033[2J\033[H";

    for (const std::string& line : session.io.output)
        out << line << '\n';

    session.io.output.clear();
    out.flush();
}

// The stream shell shows the working directory in its prompt, like the
// framebuffer/view shells do.
inline void writePrompt(const Session& session, std::ostream& out) {
    out << session.directory.working << " $ ";
    out.flush();
}

inline bool runStreams(std::istream& in, std::ostream& out) {
    Session session;
    Pixel::Shell::greet(session);
    flushSession(session, out);

    std::string line;
    while (!session.state.done) {
        writePrompt(session, out);

        if (!std::getline(in, line))
            break;

        session.io.input = line;
        const SubmitOutcome outcome =
            session.submitDetailed(line, false); // no "> " echo in stream mode
        flushSession(session, out, outcome.outcome.clearOutput);
    }

    return true;
}

} // namespace Pixel::Shell::Detail

namespace Pixel::Shell {

// Singleton used by the no-argument convenience entry points.
inline _Screen::Screen_& shellScreen() {
    static _Screen::Screen_ screen;
    return screen;
}

// Desktop entry point. It owns the SDL event/render loop for the shell, so it
// is intended to be called instead of a custom loop. For a custom loop create
// a Session and Pixel::Shell::ShellView (or its Pixel::UI::ShellView alias)
// directly and add the view with window.addObject().
inline bool sh(UI::Window& window) {
    if (!window.state.initialized || !window.backend.sdlWindow) {
        if (!window.create())
            return false;
    }

    window.state.running = true;

    Session session;
    greet(session);

    auto view = std::make_unique<ShellView>(session);

    window.addObject(view.get());
    view->startInput();

    // Keep the fractional part of 1/60 s (integer 16 ms would be ~62.5 fps).
    constexpr auto frameTime = std::chrono::microseconds(1000000 / 60);
    auto nextFrame = std::chrono::steady_clock::now();

    while (window.state.running && !session.state.done) {
        window.update();
        window.render();

        nextFrame += frameTime;
        const auto now = std::chrono::steady_clock::now();

        if (nextFrame > now)
            std::this_thread::sleep_for(nextFrame - now);
        else
            nextFrame = now; // a slow frame must not build up debt
    }

    view->stopInput();
    window.removeObject(view.get());
    return true;
}

// No-desktop framebuffer/TTY entry point. Keyboard input comes from stdin;
// display output goes exclusively through Screen_.
inline bool _sh(_Screen::Screen_& screen) {
    if (!screen.init() && !screen.state.initialized)
        return false;

    Session session;
    greet(session);

    ShellView view(session);
    Pixel::IO::RawTerminal terminal;
    Pixel::IO::InputDecoder input;

    Pixel::IO::renderTTY(screen, view, Pixel::IO::ttyBackground);

    while (!session.state.done) {
        // IO decodes raw bytes (including ESC [ A / ESC [ B) into logical
        // events. ShellView writes the resulting history command into
        // Session::input through the same onInput() path SDL uses.
        const Pixel::IO::InputEvent event = input.next();

        if (event.content.eof)
            break;

        view.onInput(event);
        if (session.state.done)
            break;

        view.tick();
        Pixel::IO::renderTTY(screen, view, Pixel::IO::ttyBackground);
    }

    return true;
}

// Convenience overload: framebuffer/TTY shell on the singleton screen. This is
// the no-argument entry point for main.cpp.
inline bool _sh() {
    return _sh(shellScreen());
}

// Mode switches for _sh only. sh() and sh(window) are intentionally untouched.
inline bool _sh(_Screen::Screen_& screen, ShellMode mode) {
    if (mode == ShellMode::FRAMEBUFFER)
        return _sh(screen);

    (void)screen;
    return Detail::runStreams(std::cin, std::cout);
}

// The stream overload always uses the streams it was given. A mode argument is
// accepted for source compatibility but can no longer silently discard `in`
// and `out` and open the framebuffer. Use Entry::Streams::run(in, out) for new
// code; it takes no mode at all.
inline bool _sh(
    std::istream& in,
    std::ostream& out,
    ShellMode mode = ShellMode::STREAMS
) {
    (void)mode;
    return Detail::runStreams(in, out);
}

inline bool _sh(ShellMode mode) {
    if (mode == ShellMode::FRAMEBUFFER)
        return _sh();

    return Detail::runStreams(std::cin, std::cout);
}

// Convenience overload: desktop shell when a display is available, otherwise
// framebuffer/TTY shell. This is the no-argument entry point for main.cpp.
inline bool sh() {
    if (::Help::isDISPLAY()) {
        UI::Window window(900, 490);
        window.setName("Pixel - Shell");
        return sh(window);
    }

    return _sh();
}

// --------------------------------------------------------------------------
// Session::{Submit, Output, History, Location} — object-level grouping.
// --------------------------------------------------------------------------

inline SubmitOutcome Session::Submit::detailed(
    Session& session,
    const std::string& line,
    bool echo
) {
    return session.submitDetailed(line, echo);
}

inline SubmitOutcome Session::Submit::run(
    Session& session,
    const std::string& line,
    bool echo
) {
    return session.submitDetailed(line, echo);
}

inline bool Session::Submit::done(const Session& session) {
    return session.state.done;
}

inline std::size_t Session::Output::count(const Session& session) {
    return session.io.output.size();
}

inline std::string Session::Output::last(const Session& session) {
    return session.io.output.empty() ? std::string() : session.io.output.back();
}

inline void Session::Output::clear(Session& session) {
    session.io.output.clear();
}

inline std::size_t Session::HistoryAccess::count(const Session& session) {
    return session.history.entries.size();
}

inline std::string Session::HistoryAccess::previous(const Session& session) {
    if (session.history.entries.empty())
        return {};

    const std::size_t index =
        session.history.position == 0
            ? session.history.entries.size() - 1
            : std::min(session.history.position - 1, session.history.entries.size() - 1);
    return session.history.entries[index];
}

inline std::string Session::Location::current(const Session& session) {
    return session.directory.working;
}

inline std::string Session::Location::earlier(const Session& session) {
    return session.directory.previous;
}

// Structured API: entry points, commands and cursor helpers are grouped below
// Pixel::Shell instead of appearing as one flat suggestion list.
struct Entry {
    struct Desktop {
        static bool run(UI::Window& window) {
            return sh(window);
        }
    };

    struct Framebuffer {
        static bool run() {
            return _sh();
        }

        static bool run(_Screen::Screen_& screen) {
            return _sh(screen);
        }
    };

    struct Streams {
        static bool run(std::istream& in, std::ostream& out) {
            return _sh(in, out);
        }

        // No mode parameter here on purpose: streams are always streams.
        // The _sh(in, out, mode) overload still exists for old callers but
        // ignores the mode so it cannot discard the given streams.
        static bool run(
            std::istream& in,
            std::ostream& out,
            ShellMode mode
        ) {
            return _sh(in, out, mode);
        }
    };
};

struct Commands {
    struct Help {
        static std::vector<std::string> overview() {
            return Pixel::Shell::Help::overview();
        }

        static std::vector<std::string> topic(const std::string& key) {
            return Pixel::Shell::Help::topic(key);
        }
    };

    struct Location {
        static bool pwd(Session& session) {
            return session.submitDetailed("pwd", false).outcome.result ==
                   SubmitResult::Executed;
        }

        static bool cd(Session& session, const std::string& path) {
            return session.submitDetailed(
                "cd " + Pixel::IO::quoteArgument(path),
                false
            ).outcome.result == SubmitResult::Executed;
        }
    };

    struct Display {
        static bool clear(Session& session) {
            return session.submitDetailed("clear", false).outcome.clearOutput;
        }

        static bool cls(Session& session) {
            return session.submitDetailed("cls", false).outcome.clearOutput;
        }
    };
};

struct Cursor {
    struct Blink {
        static UI::Animation animation(
            unsigned int duration = 560,
            std::uint32_t on = shellCursorColor,
            std::uint32_t off = shellCursorDimColor
        ) {
            return makeCursorBlinkAnimation(duration, on, off);
        }
    };
};

// Type aliases grouped so completion shows one "Types" entry instead of
// Value/Session/SubmitResult/SubmitOutcome/ShellMode/ShellView/... .
struct Types {
    using Mode = ShellMode;
    using Session = Pixel::Shell::Session;
    using Value = Pixel::Shell::Value;
    using Execution = Pixel::Shell::ExecutionResult;
    using SubmitResult = Pixel::Shell::SubmitResult;
    using SubmitOutcome = Pixel::Shell::SubmitOutcome;
    using View = Pixel::Shell::ShellView;
    using Palette = Pixel::Shell::ShellPalette;
};

// Runtime state and stream plumbing.
struct Runtime {
    static void greet(Session& session) {
        Pixel::Shell::greet(session);
    }

    static std::string workingDirectory() {
        return currentWorkingDirectory();
    }

    static _Screen::Screen_& screen() {
        return shellScreen();
    }

    struct Streams {
        static void flush(
            Session& session,
            std::ostream& out,
            bool clearOutput = false
        ) {
            Detail::flushSession(session, out, clearOutput);
        }

        static void prompt(const Session& session, std::ostream& out) {
            Detail::writePrompt(session, out);
        }

        static bool run(std::istream& in, std::ostream& out) {
            return Detail::runStreams(in, out);
        }
    };
};

// One submitted line and its result, grouped away from the command names.
struct Execution {
    using Result = SubmitResult;
    using Outcome = SubmitOutcome;

    static Outcome run(
        Session& session,
        const std::string& line,
        bool echo = false
    ) {
        return session.submitDetailed(line, echo);
    }

    static bool done(const Session& session) {
        return session.state.done;
    }
};

// Parser/lexer surface grouped by stage. The Detail implementations remain
// unchanged; these are human-facing entry points.
struct Syntax {
    struct Lexer {
        using Kind = Detail::TokenKind;
        using Quote = Detail::QuoteKind;
        using Token = Detail::Token;

        static std::vector<Token> run(const std::string& source) {
            return Detail::tokenize(source);
        }

        static std::vector<Token> run(
            const std::string& source,
            bool& unterminatedQuote
        ) {
            return Detail::tokenize(source, &unterminatedQuote);
        }
    };

    struct Parse {
        using Block = Detail::Block;
        using Statement = Detail::Statement;
        using Command = Detail::Command;
        using Expression = Detail::Expression;

        static Block run(const std::string& source) {
            bool unterminatedQuote = false;
            const std::vector<Detail::Token> tokens =
                Detail::tokenize(source, &unterminatedQuote);
            Detail::Parser parser(tokens, source);
            return parser.parse();
        }
    };

    struct Expressions {
        using Value = Pixel::Shell::Value;

        static Value evaluate(
            const std::vector<Detail::Token>& tokens,
            Session& session,
            std::string* error = nullptr
        ) {
            return Detail::evaluateExpression(tokens, session, error);
        }

        static std::vector<std::string> expand(
            const Detail::Command& command,
            const Session& session
        ) {
            return Detail::expandedWords(command, session);
        }
    };
};

// The help system is a namespace already; this struct gives it one grouped
// entry point next to Entry/Commands/Cursor.
struct Manual {
    static std::vector<std::string> greeting() {
        return Help::greeting();
    }

    static std::vector<std::string> overview() {
        return Help::overview();
    }

    static std::vector<std::string> all() {
        return Help::all();
    }

    static std::vector<std::string> page(const std::string& name) {
        return Help::topic(name);
    }

    static std::vector<std::string> search(const std::string& query) {
        return Help::search(query);
    }

    struct Index {
        static std::vector<std::string> topics() {
            return Help::topicList();
        }

        static const std::vector<Help::Topic>& catalog() {
            return Help::catalog();
        }

        static const std::vector<std::pair<std::string, std::string>>&
        commands() {
            return Help::commandTopics();
        }
    };

    struct Lookup {
        static std::string normalize(const std::string& name) {
            return Help::normalize(name);
        }

        static std::vector<std::string> command(const std::string& name) {
            return Help::commandHelp(name);
        }
    };
};

// View construction, themes, drawing and layout helpers.
struct View {
    using Type = ShellView;
    using Palette = ShellPalette;

    struct Create {
        static std::unique_ptr<ShellView> make(Session& session) {
            return std::make_unique<ShellView>(session);
        }
    };

    struct Theme {
        static constexpr std::uint32_t header = shellHeaderBackground;
        static constexpr std::uint32_t headerText = shellHeaderText;
        static constexpr std::uint32_t prompt = shellPromptBackground;
        static constexpr std::uint32_t divider = shellDividerColor;
        static constexpr std::uint32_t gutter = shellGutterColor;
        static constexpr std::uint32_t cwd = shellCwdColor;
        static constexpr std::uint32_t symbol = shellSymbolColor;
        static constexpr std::uint32_t input = shellInputColor;
        static constexpr std::uint32_t echo = shellEchoColor;
        static constexpr std::uint32_t error = shellErrorColor;
        static constexpr std::uint32_t boolean = shellBoolColor;
        static constexpr std::uint32_t hint = shellHintColor;
        static constexpr std::uint32_t cursor = shellCursorColor;
        static constexpr std::uint32_t cursorDim = shellCursorDimColor;

        static ShellPalette dark() {
            return darkShellPalette();
        }

        static ShellPalette sunny() {
            return sunnyShellPalette();
        }

        static ShellPalette ocean() {
            return oceanShellPalette();
        }
    };

    struct Draw {
        static std::uint32_t blend(
            std::uint32_t from,
            std::uint32_t to,
            float amount
        ) {
            return shellBlendColor(from, to, amount);
        }

        static std::uint32_t lineColor(
            const std::string& line,
            const ShellPalette& palette = darkShellPalette()
        ) {
            return shellLineColor(line, palette);
        }

        template <typename Target>
        static void fillRect(
            Target& target,
            int x, int y,
            int width, int height,
            std::uint32_t color
        ) {
            shellFillRect(target, x, y, width, height, color);
        }

        template <typename Target>
        static void fillCircle(
            Target& target,
            int centerX, int centerY,
            int radius,
            std::uint32_t color
        ) {
            shellFillCircle(target, centerX, centerY, radius, color);
        }
    };

    struct Layout {
        static int textWidth(OBJ::Text& text, const std::string& value) {
            return shellTextWidth(text, value);
        }

        static std::string ellipsizeLeft(
            OBJ::Text& measure,
            const std::string& value,
            int maxWidth
        ) {
            return shellEllipsizeLeft(measure, value, maxWidth);
        }

        static bool hit(const ShellRect& rect, int x, int y) {
            return shellHit(rect, x, y);
        }
    };
};

} // namespace Pixel::Shell

// Dont make any short-cuts with a shell 
// the name is Shell !!!
