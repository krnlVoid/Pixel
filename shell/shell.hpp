#pragma once

// include
#include "help.hpp"
#include "shell_interpreter.hpp"
#include "shell_view.hpp"

#include "../src/IO/text.hpp"

#include <memory>
#include <string>

namespace Pixel::Shell {

inline void greet(Session& session) {
    Pixel::IO::printLines(session, Help::greeting());
}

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
    if (!window.initialized || !window.sdlWindow) {
        if (!window.create())
            return false;
    }

    window.running = true;

    Session session;
    greet(session);

    auto view = std::make_unique<ShellView>(session);

    window.addObject(view.get());
    view->startInput();

    while (window.running && !session.done) {
        window.update();
        window.render();
        SDL_Delay(16);
    }

    view->stopInput();
    window.removeObject(view.get());
    return true;
}

// No-desktop framebuffer/TTY entry point. Keyboard input comes from stdin;
// display output goes exclusively through Screen_.
inline bool _sh(_Screen::Screen_& screen) {
    if (!screen.init() && !screen.initialized)
        return false;

    Session session;
    greet(session);

    ShellView view(session);
    Pixel::IO::RawTerminal terminal;
    Pixel::IO::InputDecoder input;

    Pixel::IO::renderTTY(screen, view, Pixel::IO::ttyBackground);

    while (!session.done) {
        // IO decodes raw bytes (including ESC [ A / ESC [ B) into logical
        // events. ShellView writes the resulting history command into
        // Session::input through the same onInput() path SDL uses.
        const Pixel::IO::InputEvent event = input.next();

        if (event.eof)
            break;

        view.onInput(event);
        if (session.done)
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

// Convenience overload: desktop shell when a display is available, otherwise
// framebuffer/TTY shell. This is the no-argument entry point for main.cpp.
inline bool sh() {
    if (::Help::isDISPLAY()) {
        UI::Window window(900, 490);
        return sh(window);
    }

    return _sh();
}

} // namespace Pixel::Shell

namespace Pixel {

// Lowercase alias: Pixel::shell::_sh(screen) and Pixel::shell::_sh().
namespace shell = Shell;

} // namespace Pixel

