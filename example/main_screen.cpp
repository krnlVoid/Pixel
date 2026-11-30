// Setup 2: framebuffer / TTY frontend.
//
// Build:  cmake --build build --target PixelScreen
// Run:    ./build/PixelScreen   (from a real TTY with access to /dev/fb0)
//
// No SDL window and no DISPLAY are used. Shell::_sh(screen) initialises the
// framebuffer, switches stdin to raw mode and draws through
// Screen_ / renderTTY(). It returns on exit / quit / Ctrl-C / EOF.

#include <pixel.hpp>

#include <unistd.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

bool isVirtualConsoleName(const std::string& name) {
    const std::string prefix = "/dev/tty";
    if (name.compare(0, prefix.size(), prefix) != 0)
        return false;

    const std::string number = name.substr(prefix.size());
    if (number.empty() || number.size() > 3)
        return false;

    for (const char c : number)
        if (!std::isdigit(static_cast<unsigned char>(c)))
            return false;  // /dev/ttyS0, /dev/ttyUSB0, /dev/tty, ...

    const int id = std::atoi(number.c_str());
    return id >= 1 && id <= 63;
}

std::string ttyName(int fd) {
    char* name = ::ttyname(fd);
    return name != nullptr ? std::string(name) : std::string();
}

std::string parentStdinName() {
    const pid_t ppid = ::getppid();
    if (ppid <= 1)
        return {};

    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/fd/0", static_cast<int>(ppid));

    char target[256];
    const ssize_t length = ::readlink(path, target, sizeof(target) - 1);
    if (length < 0)
        return {};

    target[length] = '\0';
    return std::string(target);
}

// Refuse to touch /dev/fb0 from a desktop terminal or SSH session. A real
// Linux virtual console is /dev/ttyN. With `sudo use_pty`, sudo gives the
// child a /dev/pts/N stdin even on tty4, so also check SUDO_TTY and sudo's
// own stdin.
bool runningOnVirtualConsole() {
    if (!::isatty(STDIN_FILENO))
        return false;

    if (isVirtualConsoleName(ttyName(STDIN_FILENO)))
        return true;

    if (const char* sudoTty = std::getenv("SUDO_TTY");
        sudoTty != nullptr && isVirtualConsoleName(sudoTty))
        return true;

    return isVirtualConsoleName(parentStdinName());
}

} // namespace

int main() {
    if (!runningOnVirtualConsole()) {
        std::cerr
            << "PixelScreen needs a real Linux virtual console.\n"
            << "Switch with Ctrl+Alt+F3/F4 and run it there, not in a desktop "
               "terminal or SSH session.\n";
        return EXIT_FAILURE;
    }

    Pixel::Screen screen;

    if (!Pixel::Shell::_sh(screen))
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
