// Regression tests for the header-only shell subsystem.
// Commands here are real: the test creates a scratch directory and exercises
// file IO, PowerShell aliases, pipelines, help and the Pixel::IO text layer.
#include <shell/shell.hpp>

#include "bench.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::printf("FAIL: %s\n", message);
        ++failures;
    }
}

bool hasLine(const Pixel::Shell::Session& session, const std::string& needle) {
    for (const std::string& line : session.output) {
        // Echoed input contains command text too, so only command output
        // counts.
        if (line.rfind("> ", 0) == 0 || line.rfind("... ", 0) == 0)
            continue;

        if (line.find(needle) != std::string::npos)
            return true;
    }

    return false;
}

std::string makeScratchDirectory() {
    char name[] = "/tmp/pixel_shell_test_XXXXXX";

    if (::mkdtemp(name) == nullptr)
        return {};

    return name;
}

void testParserWordsAndIo() {
    using Pixel::Shell::Detail::Parser;
    using Pixel::Shell::Detail::tokenize;

    const std::string source = "echo \"hello world\" -i";
    Parser parser(tokenize(source), source);
    const auto block = parser.parse();

    expect(block.statements.size() == 1, "one parsed command");
    expect(
        block.statements.front()->pipeline.front().words.size() == 3,
        "quoted argument stays one word"
    );
    expect(
        block.statements.front()->pipeline.front().words[1].quoted,
        "quoted flag is recorded by the parser"
    );
    expect(
        block.statements.front()->pipeline.front().words[2].text == "-i",
        "option word is preserved"
    );
    expect(
        block.statements.front()->pipeline.front().source == source,
        "parser keeps the original command source"
    );

    expect(
        Pixel::IO::splitLines("a\n\nb\n").size() == 3,
        "splitLines keeps interior blank lines"
    );
    expect(
        Pixel::IO::quoteArgument("a b") == "'a b'",
        "quoteArgument escapes spaces"
    );
    expect(
        Pixel::IO::hasShellMetacharacters("echo x > y"),
        "redirection is detected"
    );

    Pixel::IO::TextInput input;
    input.insertText("abc");
    input.backspace();
    expect(input.value == "ab", "TextInput insert and backspace");
    input.remember();
    input.value.clear();
    input.historyBack();
    expect(input.value == "ab", "TextInput history recall");

    Pixel::IO::TextOutput output;
    for (int i = 0; i < 250; ++i)
        output.print("line " + std::to_string(i));

    expect(output.lines.size() == 200, "TextOutput bounds scrollback");
    expect(
        output.visibleLines(3).front() == "line 247",
        "TextOutput returns the last lines"
    );
}

void testRealCommands(const std::string& scratch) {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    if (scratch.empty()) {
        expect(false, "scratch directory was created");
        return;
    }

    Session session;

    expect(
        session.submit("cd " + Pixel::IO::quoteArgument(scratch)) ==
            SubmitResult::Executed,
        "cd into the scratch directory"
    );
    expect(
        session.submit("pwd") == SubmitResult::Executed &&
            hasLine(session, scratch),
        "pwd reports the session directory"
    );

    expect(
        session.submit("echo \"hello world\" > greeting.txt") ==
            SubmitResult::Executed,
        "redirect through the real shell"
    );
    expect(
        session.submit("cat greeting.txt") == SubmitResult::Executed &&
            hasLine(session, "hello world"),
        "cat reads the real file"
    );
    expect(
        session.submit("ls -la | grep greeting.txt") ==
            SubmitResult::Executed &&
            hasLine(session, "greeting.txt"),
        "Bash pipeline with grep"
    );
    expect(
        session.submit("Get-ChildItem | grep greeting.txt") ==
            SubmitResult::Executed &&
            hasLine(session, "greeting.txt"),
        "PowerShell alias in a pipeline"
    );

    expect(
        session.submit("echo LINE_A > lines.txt") == SubmitResult::Executed &&
            session.submit("echo LINE_B >> lines.txt") ==
                SubmitResult::Executed,
        "append redirection"
    );
    expect(
        session.submit("Select-String -Pattern line_a lines.txt") ==
            SubmitResult::Executed && hasLine(session, "LINE_A"),
        "Select-String maps to case-insensitive grep"
    );
    expect(
        session.submit("Get-Content lines.txt -Tail 1") ==
            SubmitResult::Executed && hasLine(session, "LINE_B"),
        "Get-Content -Tail maps to tail -n"
    );

    expect(
        session.submit("New-Item -ItemType Directory -Path sub") ==
            SubmitResult::Executed &&
            std::filesystem::is_directory(scratch + "/sub"),
        "New-Item creates a real directory"
    );
    expect(
        session.submit("Test-Path sub") == SubmitResult::Executed &&
            hasLine(session, "True"),
        "Test-Path reports True"
    );
    expect(
        session.submit("Copy-Item lines.txt -Destination copy.txt") ==
            SubmitResult::Executed &&
            std::filesystem::exists(scratch + "/copy.txt"),
        "Copy-Item creates a real copy"
    );
    expect(
        session.submit("Remove-Item copy.txt") == SubmitResult::Executed &&
            !std::filesystem::exists(scratch + "/copy.txt"),
        "Remove-Item deletes the real copy"
    );

    expect(
        session.submit("Get-Date") == SubmitResult::Executed,
        "Get-Date runs the real date command"
    );
    expect(
        session.submit("Get-Process | head -n 2") ==
            SubmitResult::Executed,
        "Get-Process alias runs ps"
    );
    expect(
        session.submit("echo done && echo chained") ==
            SubmitResult::Executed && hasLine(session, "chained"),
        "logical AND is handled by /bin/sh"
    );
    expect(
        session.submit("echo red > colors.txt") == SubmitResult::Executed &&
            session.submit("grep red colors.txt | wc -l") ==
                SubmitResult::Executed && hasLine(session, "1"),
        "pipeline result is captured"
    );
}

void testMixedSyntaxAndHelp() {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    Session session;

    expect(
        session.submit("$speed = 60") == SubmitResult::Executed,
        "PowerShell-style assignment"
    );
    expect(
        session.submit(
            "if ($speed >= 60 && $speed < 120) "
            "{ echo \"fast\" } else { echo \"slow\" }"
        ) == SubmitResult::Executed,
        "C-style if with PowerShell variables"
    );
    expect(hasLine(session, "fast"), "true branch output");
    expect(!hasLine(session, "slow"), "false branch not executed");

    expect(
        session.submit("$total = (2 + 3) * 4") == SubmitResult::Executed &&
            session.submit("if ($total == 20) { echo \"math-ok\" }") ==
                SubmitResult::Executed,
        "arithmetic assignment and comparison"
    );
    expect(hasLine(session, "math-ok"), "arithmetic branch output");

    expect(
        session.submit("set name=Pixel") == SubmitResult::Executed &&
            session.submit("echo $name") == SubmitResult::Executed,
        "set and variable expansion"
    );
    expect(hasLine(session, "Pixel"), "expanded variable output");

    expect(
        session.submit("help") == SubmitResult::Executed &&
            hasLine(session, "help security"),
        "help index"
    );
    expect(
        session.submit("help security") == SubmitResult::Executed &&
            hasLine(session, "/bin/sh -c"),
        "security topic"
    );
    expect(
        session.submit("help commands") == SubmitResult::Executed &&
            session.output.size() > 30,
        "large command reference"
    );
    expect(
        session.submit("help search process") == SubmitResult::Executed &&
            hasLine(session, "[processes]"),
        "help search"
    );
    expect(
        session.submit("Get-Help Get-ChildItem") == SubmitResult::Executed &&
            hasLine(session, "Get-ChildItem"),
        "Get-Help resolves a command name"
    );
}

void testMultilineAndLifecycle() {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    Session session;

    expect(
        session.submit("if (true) {") == SubmitResult::NeedMore,
        "open brace requests another line"
    );
    expect(
        session.submit("echo \"block-ok\"") == SubmitResult::NeedMore,
        "body line requests closing brace"
    );
    expect(
        session.submit("}") == SubmitResult::Executed,
        "closing brace executes the block"
    );
    expect(hasLine(session, "block-ok"), "multi-line block output");

    session.historyBack();
    expect(session.input == "}", "history recall fills the input buffer");

    session.historyForward();
    expect(session.input.empty(), "history forward clears the input buffer");

    expect(
        session.submit("exit") == SubmitResult::Done,
        "exit finishes the session"
    );
    expect(session.done, "session done flag");
}

Pixel::IO::InputEvent decodeInput(const std::string& bytes) {
    std::size_t position = 0;

    Pixel::IO::InputDecoder decoder(
        [&]() -> int {
            if (position >= bytes.size())
                return -1;

            return static_cast<unsigned char>(bytes[position++]);
        },
        [&]() { return position < bytes.size(); }
    );

    return decoder.next();
}

void testIoInputBridge() {
    using Pixel::IO::KeyCode;

    expect(
        decodeInput("\x1b[A").key == KeyCode::Up,
        "IO decodes ESC [ A as Up"
    );
    expect(
        decodeInput("\x1b[B").key == KeyCode::Down,
        "IO decodes ESC [ B as Down"
    );
    expect(
        decodeInput("\x1bOA").key == KeyCode::Up,
        "IO decodes ESC O A as Up"
    );
    expect(
        decodeInput("\x1bOB").key == KeyCode::Down,
        "IO decodes ESC O B as Down"
    );
    expect(
        decodeInput("\x1b[5~").key == KeyCode::PageUp,
        "IO decodes ESC [ 5 ~ as PageUp"
    );
    expect(
        decodeInput("\x1b[6~").key == KeyCode::PageDown,
        "IO decodes ESC [ 6 ~ as PageDown"
    );
    expect(
        decodeInput("\x1b[H").key == KeyCode::Home,
        "IO decodes ESC [ H as Home"
    );
    expect(
        decodeInput("\x1b[F").key == KeyCode::End,
        "IO decodes ESC [ F as End"
    );
    expect(
        decodeInput("\r").key == KeyCode::Enter,
        "IO decodes carriage return as Enter"
    );
    expect(
        decodeInput("\x7f").key == KeyCode::Backspace,
        "IO decodes DEL as Backspace"
    );
    expect(
        decodeInput("\x03").key == KeyCode::CtrlC,
        "IO decodes Ctrl-C"
    );
    expect(
        decodeInput("\x13").key == KeyCode::CtrlS,
        "IO decodes Ctrl-S"
    );
    expect(
        decodeInput("\xc3\xa4").text == "\xc3\xa4",
        "IO keeps a UTF-8 code point as text"
    );

    std::size_t position = 0;
    const std::string pageAndText = "\x1b[5~X";
    Pixel::IO::InputDecoder decoder(
        [&]() -> int {
            if (position >= pageAndText.size())
                return -1;

            return static_cast<unsigned char>(pageAndText[position++]);
        },
        [&]() { return position < pageAndText.size(); }
    );
    expect(
        decoder.next().key == KeyCode::PageUp &&
            decoder.next().text == "X",
        "IO consumes the page-sequence terminator without eating text"
    );

    Pixel::Shell::Session session;
    session.submit("echo alpha", false);
    session.submit("echo beta", false);

    Pixel::Shell::ShellView view(session);

    view.onInput(decodeInput("\x1b[A"));
    expect(
        session.input == "echo beta",
        "an IO Up event is written into Session::input by ShellView"
    );

    view.onInput(decodeInput("\x1b[A"));
    expect(
        session.input == "echo alpha",
        "a second IO Up event walks further back"
    );

    view.onInput(decodeInput("\x1b[B"));
    expect(
        session.input == "echo beta",
        "an IO Down event walks forward in Session::input"
    );

    view.onInput(decodeInput("\x1b[B"));
    expect(
        session.input.empty(),
        "an IO Down event past the newest entry clears Session::input"
    );

    view.onInput(decodeInput("\x1b[A"));
    view.onInput(decodeInput("\r"));
    expect(
        session.input.empty() && hasLine(session, "beta"),
        "an IO Enter event submits the recalled input line"
    );
}

void testChainsAndHistory() {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    Session session;

    expect(
        session.submit("cls && help") == SubmitResult::Executed &&
            hasLine(session, "help syntax"),
        "cls && help runs the builtin chain"
    );

    expect(
        session.submit("false || help") == SubmitResult::Executed &&
            hasLine(session, "help syntax"),
        "false || help short-circuits on failure"
    );

    Session shortCircuit;
    shortCircuit.submit("echo first && false && echo nope");
    expect(
        hasLine(shortCircuit, "first") &&
            !hasLine(shortCircuit, "nope"),
        "&& short-circuits after a failure"
    );

    shortCircuit.submit("true || echo nope");
    expect(
        !hasLine(shortCircuit, "nope"),
        "|| short-circuits after a success"
    );

    Session precedence;
    precedence.submit("false && echo BAD || echo GOOD");
    expect(
        hasLine(precedence, "GOOD") && !hasLine(precedence, "BAD"),
        "&& binds tighter than ||"
    );

    Session clearOrder;
    clearOrder.submit("help && cls");
    expect(
        clearOrder.output.empty(),
        "cls also clears queued output from earlier chain links"
    );

    Session historySession;
    historySession.submit("echo alpha", false);
    historySession.submit("echo beta", false);

    Pixel::Shell::ShellView historyView(historySession);

    auto keyEvent = [](SDL_Keycode key, SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN) {
        SDL_Event event {};
        event.type = SDL_KEYDOWN;
        event.key.keysym.sym = key;
        event.key.keysym.scancode = scancode;
        return event;
    };

    historyView.onEvent(keyEvent(SDLK_UP));
    expect(historySession.input == "echo beta", "Up recalls the newest command");

    historyView.onEvent(keyEvent(SDLK_UP));
    expect(historySession.input == "echo alpha", "Up walks further back");

    historyView.onEvent(keyEvent(SDLK_DOWN));
    expect(historySession.input == "echo beta", "Down walks forward");

    historyView.onEvent(keyEvent(SDLK_DOWN));
    expect(historySession.input.empty(), "Down returns to a blank input");

    historyView.onEvent(keyEvent(SDLK_UNKNOWN, SDL_SCANCODE_UP));
    expect(
        historySession.input == "echo beta",
        "Up works through the physical scancode too"
    );

    historyView.onEvent(keyEvent(SDLK_UNKNOWN, SDL_SCANCODE_DOWN));
    expect(historySession.input.empty(), "Down works through the scancode too");

    // Up must land in the editable line, and Enter must submit that exact
    // recalled text instead of an empty or unrelated buffer.
    historyView.onEvent(keyEvent(SDLK_UP));
    expect(
        historySession.input == "echo beta",
        "Up writes the recalled command into the input line"
    );

    historyView.submitLine();
    expect(
        historySession.input.empty() &&
            hasLine(historySession, "beta"),
        "submitting recalled input executes the recalled command"
    );

    // Also exercise the real Window event path. Direct onEvent tests would not
    // catch a view that was never registered with window.addObject().
    if (SDL_Init(SDL_INIT_EVENTS) == 0) {
        Session windowSession;
        windowSession.submit("echo one", false);
        windowSession.submit("echo two", false);

        Pixel::Shell::ShellView windowView(windowSession);
        Pixel::UI::Window window(800, 500);
        window.addObject(&windowView);
        expect(window.objects.size() == 1, "history view is registered");

        auto pushKey = [](SDL_Keycode key, SDL_Scancode scancode) {
            SDL_Event event {};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = key;
            event.key.keysym.scancode = scancode;
            return SDL_PushEvent(&event) == 1;
        };

        expect(
            pushKey(SDLK_UP, SDL_SCANCODE_UP),
            "Up key event reaches the SDL queue"
        );
        window.update();
        expect(
            windowSession.input == "echo two",
            "Window::update forwards Up into the input line"
        );

        expect(
            pushKey(SDLK_DOWN, SDL_SCANCODE_DOWN),
            "Down key event reaches the SDL queue"
        );
        window.update();
        expect(
            windowSession.input.empty(),
            "Window::update forwards Down into the input line"
        );

        SDL_Quit();
    } else {
        expect(false, "SDL event subsystem initializes for history tests");
    }
}

void testViewAndApi() {
    using Pixel::Shell::Session;

    PixelBench::Buffer buffer;
    buffer.clear();

    Session session;
    session.print("render-check");

    for (int i = 0; i < 60; ++i)
        session.print("scroll line " + std::to_string(i));

    Pixel::Shell::ShellView view(session);

    // Must be safe without SDL_Init(SDL_INIT_VIDEO) (script/TTY usage).
    view.startInput();
    view.stopInput();

    view.insertText("ls | grep src");
    expect(
        session.input == "ls | grep src",
        "view inserts printable input"
    );

    view.backspace();
    expect(session.input == "ls | grep sr", "view backspace removes a byte");

    view.drawTo(buffer);

    std::uint64_t changed = 0;
    for (std::uint32_t pixel : buffer.pixels) {
        if (pixel != buffer.bgColor)
            ++changed;
    }

    expect(changed > 0, "shell view draws text into the target");

    expect(view.scrollOffset() == 0, "shell starts at the newest line");
    expect(view.atBottom(), "shell reports bottom position");

    view.scrollBack(4);
    expect(view.scrollOffset() == 4, "Pixel::IO scrollback moves up");
    expect(!view.atBottom(), "scrolled view is not at the bottom");

    view.scrollPageDown();
    expect(view.scrollOffset() == 0, "page down returns to newest lines");

    view.scrollToTop();
    expect(view.scrollOffset() > 0, "home reaches older scrollback");

    view.scrollToBottom();
    expect(view.scrollOffset() == 0, "end returns to newest lines");

    Pixel::IO::TextOutput ioOutput;
    for (int i = 0; i < 10; ++i)
        ioOutput.print("line " + std::to_string(i));

    expect(
        ioOutput.visibleLines(3).front() == "line 7",
        "TextOutput shows newest lines by default"
    );

    ioOutput.scrollBack(1);
    expect(
        ioOutput.visibleLines(3).front() == "line 6",
        "TextOutput uses the Pixel::IO scroll offset"
    );

    std::size_t offset = 8;
    expect(
        Pixel::IO::clampScrollOffset(offset, 10, 4) == 6,
        "scroll offset is clamped to the available scrollback"
    );

    const auto blink = Pixel::Shell::makeCursorBlinkAnimation();
    expect(
        blink.color.enabled && blink.loop && blink.duration > 0,
        "cursor blink uses Pixel::Animation"
    );

    const std::uint32_t cursorBefore = view.cursorColor();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    view.tick();
    expect(
        view.cursorColor() != cursorBefore,
        "Pixel::Animation changes the cursor colour"
    );

    expect(
        view.currentPath() == session.workingDirectory,
        "view shows the session pwd"
    );

    Pixel::UI::ShellView uiView(session);
    uiView.drawTo(buffer); // establishes the visible row count for PageDown
    uiView.scrollBack(2);
    expect(
        uiView.scrollOffset() == 2,
        "Pixel::UI::ShellView alias works"
    );

    SDL_Event wheel {};
    wheel.type = SDL_MOUSEWHEEL;
    wheel.wheel.y = 1;
    uiView.onEvent(wheel);
    expect(
        uiView.scrollOffset() == 5,
        "SDL wheel event scrolls through Pixel::IO"
    );

    SDL_Event pageDown {};
    pageDown.type = SDL_KEYDOWN;
    pageDown.key.keysym.sym = SDLK_PAGEDOWN;
    uiView.onEvent(pageDown);
    expect(
        uiView.scrollOffset() == 0,
        "PageDown scrolls back to the newest lines"
    );

    auto brightness = [](std::uint32_t color) {
        return static_cast<int>((color >> 16) & 0xFFu) +
               static_cast<int>((color >> 8) & 0xFFu) +
               static_cast<int>(color & 0xFFu);
    };

    buffer.clear();
    uiView.drawTo(buffer);
    std::uint32_t buttonPixel = 0;
    expect(
        buffer.getPixel(700, 10, buttonPixel) &&
            buttonPixel == uiView.palette().button,
        "settings button is gray at the top right"
    );

    const int buttonBrightness = brightness(buttonPixel);

    Pixel::UI::Window inputWindow(800, 600);
    inputWindow.mouseX = 700;
    inputWindow.mouseY = 10;
    uiView.update(inputWindow);

    buffer.clear();
    uiView.drawTo(buffer);
    expect(
        buffer.getPixel(700, 10, buttonPixel) &&
            brightness(buttonPixel) > buttonBrightness,
        "settings button brightens on hover"
    );

    inputWindow.mousePressed = true;
    uiView.update(inputWindow);
    inputWindow.mousePressed = false;
    inputWindow.mouseReleased = true;
    uiView.update(inputWindow);
    inputWindow.mouseReleased = false;
    expect(uiView.settingsVisible(), "settings button opens the overlay");

    buffer.clear();
    uiView.drawTo(buffer);
    std::uint32_t panelPixel = 0;
    expect(
        buffer.getPixel(120, 300, panelPixel) &&
            panelPixel == uiView.palette().settingsBackground,
        "settings overlay is drawn inside the same buffer"
    );

    SDL_Event escape {};
    escape.type = SDL_KEYDOWN;
    escape.key.keysym.sym = SDLK_ESCAPE;
    uiView.onEvent(escape);
    expect(!uiView.settingsVisible(), "Esc closes the settings overlay");

    buffer.clear();
    uiView.drawTo(buffer);
    bool sunFound = false;
    for (unsigned int y = 500; y < static_cast<unsigned int>(buffer.height); ++y) {
        std::uint32_t pixel = 0;
        if (buffer.getPixel(754, y, pixel) &&
            pixel == uiView.palette().sunCore)
            sunFound = true;
    }
    expect(!sunFound, "no sun indicator is drawn at the bottom right");

    Pixel::UI::Window window(800, 500);
    window.addObject(&view);
    expect(window.objects.size() == 1, "view can be added to a window");

    expect(window.removeObject(&view), "view can be removed from a window");
    expect(window.objects.empty(), "removed view is no longer drawn");

    // Compile-time API checks: the view belongs to Shell, UI only aliases it,
    // and IO stays a pure I/O namespace.
    static_assert(
        std::is_same_v<Pixel::UI::ShellView, Pixel::Shell::ShellView>
    );
    static_assert(std::is_same_v<Pixel::Animation, Pixel::UI::Animation>);

    // Compile-time API checks for the documented entry points. main.cpp only
    // needs these calls; no shell.cpp is involved.
    bool (*desktopEntry)(Pixel::UI::Window&) = &Pixel::Shell::sh;
    bool (*autoEntry)() = &Pixel::Shell::sh;
    bool (*ttyScreenEntry)(_Screen::Screen_&) = &Pixel::shell::_sh;
    bool (*ttyEntry)() = &Pixel::shell::_sh;
    (void)desktopEntry;
    (void)autoEntry;
    (void)ttyScreenEntry;
    (void)ttyEntry;

    Pixel::Shell::ShellView shellView(session);
    shellView.insertText("x");
    expect(session.input == "ls | grep srx", "Shell namespace view works");
}

} // namespace

int main() {
    const std::string scratch = makeScratchDirectory();

    testParserWordsAndIo();
    testRealCommands(scratch);
    testMixedSyntaxAndHelp();
    testIoInputBridge();
    testChainsAndHistory();
    testMultilineAndLifecycle();
    testViewAndApi();

    if (!scratch.empty()) {
        std::error_code error;
        std::filesystem::remove_all(scratch, error);
    }

    if (failures != 0) {
        std::printf("FAILED: %d shell test(s)\n", failures);
        return 1;
    }

    std::printf(
        "OK: shell parser, chains, history, IO input bridge, real commands, "
        "help, scroll, animation and API\n"
    );
    return 0;
}
