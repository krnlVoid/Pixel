// Regression tests for the header-only shell subsystem.
// Commands here are real: the test creates a scratch directory and exercises
// file IO, PowerShell aliases, pipelines, help and the Pixel::IO text layer.
#include <shell/shell.hpp>

#include "bench.hpp"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <signal.h>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <type_traits>
#include <unistd.h>
#include <vector>

namespace {

int failures = 0;

volatile sig_atomic_t controlChildStop = 0;

void stopControlChild(int) {
    controlChildStop = 1;
}

void expect(bool condition, const char* message) {
    if (!condition) {
        std::printf("FAIL: %s\n", message);
        ++failures;
    }
}

bool hasLine(const Pixel::Shell::Session& session, const std::string& needle) {
    for (const std::string& line : session.io.output) {
        // Echoed input contains command text too, so only command output
        // counts.
        if (line.rfind("> ", 0) == 0 || line.rfind("... ", 0) == 0)
            continue;

        if (line.find(needle) != std::string::npos)
            return true;
    }

    return false;
}

bool decodedHasLine(
    const Pixel::Shell::Session& session,
    const std::string& needle
) {
    for (const std::string& line : session.io.output) {
        if (line.rfind("> ", 0) == 0 || line.rfind("... ", 0) == 0)
            continue;

        if (Pixel::Control::decode(line).find(needle) != std::string::npos)
            return true;
    }

    return false;
}

std::string lastCommandLine(const Pixel::Shell::Session& session) {
    for (auto it = session.io.output.rbegin(); it != session.io.output.rend(); ++it) {
        if (it->rfind("> ", 0) == 0 || it->rfind("... ", 0) == 0)
            continue;

        return *it;
    }

    return {};
}

std::string objectIdOfType(
    const Pixel::Shell::Session& session,
    const std::string& type
) {
    std::string result;

    for (const std::string& line : session.io.output) {
        if (line.rfind("OBJECT ", 0) != 0)
            continue;

        std::istringstream stream(line);
        std::string keyword;
        std::string id;
        std::string objectType;

        if (stream >> keyword >> id >> objectType && objectType == type)
            result = id;
    }

    return result;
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

    expect(block.content.statements.size() == 1, "one parsed command");
    expect(
        block.content.statements.front()->pipeline.commands.front().content.words.size() == 3,
        "quoted argument stays one word"
    );
    expect(
        block.content.statements.front()->pipeline.commands.front().content.words[1].content.quoted,
        "quoted flag is recorded by the parser"
    );
    expect(
        block.content.statements.front()->pipeline.commands.front().content.words[2].content.text == "-i",
        "option word is preserved"
    );
    expect(
        block.content.statements.front()->pipeline.commands.front().content.source == source,
        "parser keeps the original command source"
    );

    const std::string separated = "echo one; echo two";
    Parser separatedParser(tokenize(separated), separated);
    const auto separatedBlock = separatedParser.parse();
    expect(
        separatedBlock.content.statements.size() == 2,
        "semicolon separates statements"
    );
    expect(
        separatedBlock.content.statements.back()->pipeline.commands.front().content.words[1].content.text ==
            "two",
        "semicolon-separated statement keeps its own words"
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
    expect(input.buffer.value == "ab", "TextInput insert and backspace");
    input.remember();
    input.buffer.value.clear();
    input.historyBack();
    expect(input.buffer.value == "ab", "TextInput history recall");

    Pixel::IO::TextOutput output;
    for (int i = 0; i < 250; ++i)
        output.print("line " + std::to_string(i));

    expect(output.buffer.lines.size() == 200, "TextOutput bounds scrollback");
    expect(
        output.visibleLines(3).front() == "line 247",
        "TextOutput returns the last lines"
    );
}

void testShellRegressions() {
    using Pixel::Shell::Detail::Parser;
    using Pixel::Shell::Detail::QuoteKind;
    using Pixel::Shell::Detail::expandWord;
    using Pixel::Shell::Detail::shellOperatorStart;
    using Pixel::Shell::Detail::tokenize;
    using Pixel::Shell::Detail::translateCommandLine;
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;
    using Pixel::Shell::Value;

    {
        Session session;
        session.variables.values["ROOT"] = Value::stringValue("/opt/root");

        expect(
            expandWord("$ROOT/bin", session) == "/opt/root/bin",
            "S01: $VAR keeps a path suffix"
        );
        expect(
            expandWord("${ROOT}/cfg", session) == "/opt/root/cfg",
            "S01: ${VAR} keeps a path suffix"
        );

        session.submit("echo $ROOT/bin", false);
        expect(
            lastCommandLine(session) == "/opt/root/bin",
            "S01: builtin echo expands a variable with a suffix"
        );

        session.submit("echo ${ROOT}/cfg", false);
        expect(
            lastCommandLine(session) == "/opt/root/cfg",
            "S01: braced variable expansion keeps a suffix"
        );
    }

    {
        Session session;
        session.variables.values["ROOT"] = Value::stringValue("/opt/root");
        const std::string source = "echo '$ROOT/bin' \"$ROOT/bin\"";
        Parser parser(tokenize(source), source);
        const Pixel::Shell::Detail::Block block = parser.parse();

        const auto& words = block.content.statements.front()->pipeline.commands.front().content.words;
        expect(
            words.size() == 3 &&
                words[1].content.quote == QuoteKind::Single &&
                words[2].content.quote == QuoteKind::Double,
            "S02: parser keeps single vs double quote kind"
        );

        session.submit("echo '$ROOT/bin'", false);
        expect(
            lastCommandLine(session) == "$ROOT/bin",
            "S02: single quotes suppress variable expansion"
        );

        session.submit("echo \"$ROOT/bin\"", false);
        expect(
            lastCommandLine(session) == "/opt/root/bin",
            "S02: double quotes still expand variables"
        );
    }

    {
        Session session;
        session.submit("echo file\\#1", false);
        expect(
            lastCommandLine(session) == "file#1",
            "S03: escaped '#' is unescaped for builtin words"
        );
    }

    {
        Session session;
        const std::string quoted = "Select-String -Pattern 'a;b' lines.txt";
        Parser parser(tokenize(quoted), quoted);
        const Pixel::Shell::Detail::Block block = parser.parse();
        const auto& command = block.content.statements.front()->pipeline.commands.front();

        expect(
            shellOperatorStart(command.content.source) == std::string::npos,
            "S04: an operator inside quotes is not an operator"
        );
        expect(
            translateCommandLine(command, session) ==
                "grep -i -- 'a;b' lines.txt",
            "S04: alias translation keeps quoted operator text as data"
        );

        const std::string redirection = "Get-ChildItem > out.txt";
        Parser redirectParser(tokenize(redirection), redirection);
        const auto redirectBlock = redirectParser.parse();
        expect(
            translateCommandLine(
                redirectBlock.content.statements.front()->pipeline.commands.front(),
                session
            ) == "ls -la > out.txt",
            "S04: real redirections are still handed to the shell"
        );

        const std::string data = "echo \"hello > world\"";
        Parser dataParser(tokenize(data), data);
        const auto dataBlock = dataParser.parse();
        expect(
            !Pixel::Shell::Detail::needsRealShell(
                dataBlock.content.statements.front()->pipeline.commands.front()
            ),
            "S04: quoted '>' does not force a real shell"
        );
    }

    {
        bool unterminated = false;
        tokenize("echo \"oops", &unterminated);
        expect(unterminated, "S05: lexer detects an unterminated quote");

        Session session;
        expect(
            session.submit("echo \"oops") == SubmitResult::NeedMore,
            "S05: an open quote asks for another line"
        );
        expect(!hasLine(session, "oops"), "S05: truncated quote is not run");

        expect(
            session.submit("done\"") == SubmitResult::Executed,
            "S05: the command runs once the quote is closed"
        );
        expect(hasLine(session, "done"), "S05: completed quote produces output");
    }

    {
        const std::string trailing = "echo hi |";
        Parser parser(tokenize(trailing), trailing);
        const Pixel::Shell::Detail::Block block = parser.parse();
        expect(
            block.content.statements.empty() && !parser.error().empty(),
            "S06: trailing empty pipeline stage is rejected"
        );

        Session session;
        expect(
            session.submit(trailing) == SubmitResult::Executed &&
                hasLine(session, "empty pipeline stage") &&
                !hasLine(session, "hi"),
            "S06: a bad pipeline reports an error instead of running"
        );

        Session leading;
        leading.submit("| echo hi", false);
        expect(
            hasLine(leading, "empty pipeline stage") &&
                !hasLine(leading, "hi"),
            "S06: leading empty pipeline stage is rejected"
        );
    }

    {
        Session session;
        expect(
            session.submit("set stream=STREAMED") == SubmitResult::Executed &&
                session.submit("echo $stream | grep STREAMED") ==
                    SubmitResult::Executed &&
                hasLine(session, "STREAMED"),
            "S07: variables stay available to streamed pipeline stages"
        );
        expect(
            session.submit("yes | head -n 1") == SubmitResult::Executed &&
                hasLine(session, "y"),
            "S07: an infinite producer streams through head without hanging"
        );
        expect(
            session.submit("Get-Process | grep -i pixel") ==
                    SubmitResult::Executed &&
                hasLine(session, "ixel"),
            "S07: aliased cmdlet stages stream into grep"
        );
    }

    {
        Session session;
        Pixel::Shell::ShellView view(session);
        const Pixel::Shell::ShellPalette ocean =
            Pixel::Shell::oceanShellPalette();

        expect(
            Pixel::Shell::shellLineColor("plain", ocean) == ocean.semantic.input,
            "S08: free function colours normal lines with the palette"
        );
        expect(
            view.lineColor("plain") == view.palette().semantic.input,
            "S08: view colours normal lines with its active palette"
        );

        view.toggleSettings();
        view.onInput(Pixel::IO::makeTextEvent("3")); // Ocean theme
        expect(
            view.palette().chrome.headerBackground == ocean.chrome.headerBackground &&
                view.lineColor("plain") == ocean.semantic.input,
            "S08: switching themes recolours normal output lines"
        );
    }

    static_assert(
        !std::is_copy_constructible_v<Session>,
        "S10: Session cannot be copied"
    );
    static_assert(
        !std::is_copy_assignable_v<Session>,
        "S10: Session cannot be copy-assigned"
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
        "logical AND is parsed and short-circuited in-process"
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
        session.submit("set good=OK \"broken\"") == SubmitResult::Executed &&
            session.submit("echo $good") == SubmitResult::Executed &&
            hasLine(session, "OK"),
        "set keeps valid assignments even when one argument is malformed"
    );
    expect(
        session.submit("echo [$broken]") == SubmitResult::Executed &&
            hasLine(session, "[]") && hasLine(session, "use set name=value"),
        "set reports the malformed argument without inventing a variable"
    );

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
        session.submit("help control") == SubmitResult::Executed &&
            hasLine(session, "Pixel-Control-Plane"),
        "control plane topic"
    );
    expect(
        session.submit("help commands") == SubmitResult::Executed &&
            session.io.output.size() > 30,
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
    expect(session.io.input == "}", "history recall fills the input buffer");

    session.historyForward();
    expect(session.io.input.empty(), "history forward clears the input buffer");

    expect(
        session.submit("exit") == SubmitResult::Done,
        "exit finishes the session"
    );
    expect(session.state.done, "session done flag");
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
        decodeInput("\x1b[A").identity.code == KeyCode::Up,
        "IO decodes ESC [ A as Up"
    );
    expect(
        decodeInput("\x1b[B").identity.code == KeyCode::Down,
        "IO decodes ESC [ B as Down"
    );
    expect(
        decodeInput("\x1bOA").identity.code == KeyCode::Up,
        "IO decodes ESC O A as Up"
    );
    expect(
        decodeInput("\x1bOB").identity.code == KeyCode::Down,
        "IO decodes ESC O B as Down"
    );
    expect(
        decodeInput("\x1b[5~").identity.code == KeyCode::PageUp,
        "IO decodes ESC [ 5 ~ as PageUp"
    );
    expect(
        decodeInput("\x1b[6~").identity.code == KeyCode::PageDown,
        "IO decodes ESC [ 6 ~ as PageDown"
    );
    expect(
        decodeInput("\x1bO5~").identity.code == KeyCode::PageUp,
        "IO decodes ESC O 5 ~ as PageUp"
    );
    expect(
        decodeInput("\x1bO6~").identity.code == KeyCode::PageDown,
        "IO decodes ESC O 6 ~ as PageDown"
    );
    expect(
        decodeInput("\x1b[H").identity.code == KeyCode::Home,
        "IO decodes ESC [ H as Home"
    );
    expect(
        decodeInput("\x1b[F").identity.code == KeyCode::End,
        "IO decodes ESC [ F as End"
    );
    expect(
        decodeInput("\r").identity.code == KeyCode::Enter,
        "IO decodes carriage return as Enter"
    );
    expect(
        decodeInput("\x7f").identity.code == KeyCode::Backspace,
        "IO decodes DEL as Backspace"
    );
    expect(
        decodeInput("\x03").identity.code == KeyCode::CtrlC,
        "IO decodes Ctrl-C"
    );
    expect(
        decodeInput("\x13").identity.code == KeyCode::CtrlS,
        "IO decodes Ctrl-S"
    );
    expect(
        decodeInput("\xc3\xa4").content.text == "\xc3\xa4",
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
        decoder.next().identity.code == KeyCode::PageUp &&
            decoder.next().content.text == "X",
        "IO consumes the page-sequence terminator without eating text"
    );

    Pixel::Shell::Session session;
    session.submit("echo alpha", false);
    session.submit("echo beta", false);

    Pixel::Shell::ShellView view(session);

    view.onInput(decodeInput("\x1b[A"));
    expect(
        session.io.input == "echo beta",
        "an IO Up event is written into Session::input by ShellView"
    );

    view.onInput(decodeInput("\x1b[A"));
    expect(
        session.io.input == "echo alpha",
        "a second IO Up event walks further back"
    );

    view.onInput(decodeInput("\x1b[B"));
    expect(
        session.io.input == "echo beta",
        "an IO Down event walks forward in Session::input"
    );

    view.onInput(decodeInput("\x1b[B"));
    expect(
        session.io.input.empty(),
        "an IO Down event past the newest entry clears Session::input"
    );

    view.onInput(decodeInput("\x1b[A"));
    view.onInput(decodeInput("\r"));
    expect(
        session.io.input.empty() && hasLine(session, "beta"),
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
        clearOrder.io.output.empty(),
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
    expect(historySession.io.input == "echo beta", "Up recalls the newest command");

    historyView.onEvent(keyEvent(SDLK_UP));
    expect(historySession.io.input == "echo alpha", "Up walks further back");

    historyView.onEvent(keyEvent(SDLK_DOWN));
    expect(historySession.io.input == "echo beta", "Down walks forward");

    historyView.onEvent(keyEvent(SDLK_DOWN));
    expect(historySession.io.input.empty(), "Down returns to a blank input");

    historyView.onEvent(keyEvent(SDLK_UNKNOWN, SDL_SCANCODE_UP));
    expect(
        historySession.io.input == "echo beta",
        "Up works through the physical scancode too"
    );

    historyView.onEvent(keyEvent(SDLK_UNKNOWN, SDL_SCANCODE_DOWN));
    expect(historySession.io.input.empty(), "Down works through the scancode too");

    // Up must land in the editable line, and Enter must submit that exact
    // recalled text instead of an empty or unrelated buffer.
    historyView.onEvent(keyEvent(SDLK_UP));
    expect(
        historySession.io.input == "echo beta",
        "Up writes the recalled command into the input line"
    );

    historyView.submitLine();
    expect(
        historySession.io.input.empty() &&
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
        expect(window.scene.objects.size() == 1, "history view is registered");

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
            windowSession.io.input == "echo two",
            "Window::update forwards Up into the input line"
        );

        expect(
            pushKey(SDLK_DOWN, SDL_SCANCODE_DOWN),
            "Down key event reaches the SDL queue"
        );
        window.update();
        expect(
            windowSession.io.input.empty(),
            "Window::update forwards Down into the input line"
        );

        SDL_Quit();
    } else {
        expect(false, "SDL event subsystem initializes for history tests");
    }
}

int runControlChild(const std::string& name) {
    std::signal(SIGTERM, stopControlChild);

    Pixel::Shell::Session session;
    Pixel::UI::Window window(64, 64);
    window.setName(name);
    Pixel::Control::registry().log("child ready");

    (void)session;

    while (controlChildStop == 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(25));

    return 0;
}

bool waitForControlTarget(long pid) {
    for (int i = 0; i < 80; ++i) {
        for (const Pixel::Control::Target& target :
             Pixel::Control::discoverTargets()) {
            if (target.identity.pid == pid)
                return true;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    return false;
}

void testControlPlane() {
    using Pixel::Shell::Session;
    using Pixel::Shell::SubmitResult;

    Session shellSession;
    Pixel::Shell::ShellView shellView(shellSession);
    Pixel::UI::Window localWindow(320, 200);
    _Screen::Screen_ localScreen;

    (void)localWindow;
    (void)localScreen;

    // ShellView is a full attachment host, not a Drawable special case.
    static_assert(
        std::is_base_of_v<
            Pixel::Bindable<Pixel::Shell::ShellView>,
            Pixel::Shell::ShellView
        >,
        "ShellView must participate in the Bind graph"
    );

    Pixel::OBJ::Shape shellChild;
    shellChild.bounds.width = 4;
    shellChild.bounds.height = 4;

    Pixel::Bind::Placement shellPlace;
    shellPlace.anchorX = 0;
    shellPlace.anchorY = 0;
    shellPlace.offsetX = 3;
    shellPlace.offsetY = 5;

    expect(
        shellView.attach(shellChild, shellPlace),
        "ShellView.attach(shape) failed"
    );
    expect(
        shellChild.bounds.x == 3 && shellChild.bounds.y == 5,
        "shell attachment was not synced"
    );
    expect(
        shellView.detach(shellChild),
        "ShellView.detach(shape) failed"
    );

    std::string label = "initial";
    const std::string inspected = Pixel::Control::registry().add("inspect");

    Pixel::Control::registry().expose(
        inspected, "label",
        [&label] { return label; },
        [&label](const std::string& value) {
            label = value;
            return true;
        }
    );
    Pixel::Control::registry().action(
        inspected, "echo",
        [](const std::vector<std::string>& args) {
            std::string joined;
            for (const std::string& arg : args) {
                if (!joined.empty())
                    joined.push_back('|');
                joined += arg;
            }
            return "echo:" + joined;
        }
    );
    Pixel::Control::registry().action(
        inspected, "literal",
        [](const std::vector<std::string>&) {
            return std::string("error: still a value");
        }
    );
    Pixel::Control::registry().log("control test log line");

    const std::string pid = std::to_string(static_cast<long>(::getpid()));

    expect(
        shellSession.submit("pixel targets") == SubmitResult::Executed &&
            hasLine(shellSession, pid),
        "pixel targets discovers the running Pixel process"
    );
    expect(
        shellSession.submit("pixel attach " + pid) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "attached "),
        "pixel attach connects a shell session to a target"
    );
    expect(
        shellSession.control.target.find("pixel-") != std::string::npos,
        "attach stores the Unix socket path"
    );
    expect(
        shellSession.submit("pixel status") == SubmitResult::Executed &&
            hasLine(shellSession, shellSession.control.target),
        "pixel status reports the attached target"
    );
    expect(
        shellSession.submit("pixel info") == SubmitResult::Executed &&
            hasLine(shellSession, "PROCESS ") &&
            hasLine(shellSession, "OBJECTS "),
        "pixel info reports process metadata and object count"
    );
    expect(
        shellSession.submit("pixel raw PING") == SubmitResult::Executed &&
            decodedHasLine(shellSession, "PONG Pixel " + pid),
        "pixel raw speaks the control protocol directly"
    );

    expect(
        shellSession.submit("pixel objects") == SubmitResult::Executed &&
            hasLine(shellSession, "OBJECT session."),
        "pixel objects lists registry objects"
    );

    const std::string windowId = objectIdOfType(shellSession, "window");
    const std::string screenId = objectIdOfType(shellSession, "screen");
    const std::string sessionId = objectIdOfType(shellSession, "session");
    const std::string viewId = objectIdOfType(shellSession, "shellview");

    expect(
        !windowId.empty() && !screenId.empty() && !sessionId.empty() &&
            !viewId.empty(),
        "Window, Screen_, Session and ShellView auto-register"
    );

    expect(
        shellSession.submit("pixel fields " + windowId) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "FIELD " + windowId + " name rw") &&
            hasLine(shellSession, "FIELD " + windowId + " width rw") &&
            hasLine(shellSession, "FIELD " + windowId + " height rw"),
        "window fields are readable and writable as registered"
    );
    expect(
        shellSession.submit("pixel set " + windowId + ".width 640") ==
                SubmitResult::Executed &&
            localWindow.geometry.width == 640 && localWindow.geometry.height == 200,
        "pixel set resizes the window framebuffer"
    );
    expect(
        shellSession.submit("pixel fields " + screenId) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "FIELD " + screenId + " width ro") &&
            hasLine(shellSession, "FIELD " + screenId + " frames ro"),
        "framebuffer screen fields are exposed"
    );
    expect(
        shellSession.submit("pixel fields " + sessionId) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "FIELD " + sessionId + " input rw"),
        "session input is an exposed control field"
    );
    expect(
        shellSession.submit("pixel fields " + viewId) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "FIELD " + viewId + " fontSize rw"),
        "shell view settings are exposed as control fields"
    );

    expect(
        shellSession.submit(
            "pixel set " + sessionId + ".input \"hello control plane\""
        ) == SubmitResult::Executed &&
            shellSession.io.input == "hello control plane" &&
            decodedHasLine(shellSession, "hello control plane"),
        "pixel set writes a registered field through the socket"
    );
    expect(
        shellSession.submit("pixel get " + sessionId + ".input") ==
                SubmitResult::Executed &&
            decodedHasLine(
                shellSession,
                "VALUE " + sessionId + ".input hello control plane"
            ),
        "pixel get reads the changed field back"
    );
    expect(
        shellSession.submit(
            "pixel call " + sessionId + ".submit echo via-control-plane"
        ) == SubmitResult::Executed &&
            hasLine(shellSession, "via-control-plane"),
        "pixel call invokes a registered shell action"
    );

    expect(
        shellSession.submit("pixel fields " + inspected) ==
                SubmitResult::Executed &&
            hasLine(shellSession, "FIELD " + inspected + " label rw") &&
            hasLine(shellSession, "ACTION " + inspected + " echo"),
        "user objects can expose fields and actions explicitly"
    );
    expect(
        shellSession.submit("pixel get " + inspected + ".label") ==
                SubmitResult::Executed &&
            hasLine(shellSession, "initial"),
        "pixel get reads a custom registry field"
    );
    expect(
        shellSession.submit(
            "pixel set " + inspected + ".label \"new value\""
        ) == SubmitResult::Executed &&
            label == "new value" &&
            decodedHasLine(shellSession, "new value"),
        "pixel set writes a custom registry field"
    );
    expect(
        shellSession.submit(
            "pixel set " + inspected + ".label \"error: still a value\""
        ) == SubmitResult::Executed &&
            decodedHasLine(
                shellSession,
                "VALUE " + inspected + ".label error: still a value"
            ),
        "a field value beginning with 'error:' stays a value"
    );
    expect(
        shellSession.submit(
            "pixel call " + inspected + ".echo one \"two words\""
        ) == SubmitResult::Executed &&
            decodedHasLine(shellSession, "echo:one|two words"),
        "pixel call decodes percent-encoded action arguments"
    );
    expect(
        shellSession.submit("pixel call " + inspected + ".literal") ==
                SubmitResult::Executed &&
            decodedHasLine(
                shellSession,
                "OK " + inspected + ".literal error: still a value"
            ),
        "an action result beginning with 'error:' stays a result"
    );

    expect(
        shellSession.submit("pixel logs 200") == SubmitResult::Executed &&
            decodedHasLine(shellSession, "control test log line"),
        "pixel logs returns the per-process control log"
    );
    shellSession.submit("pixel get missing.field && echo BAD");
    expect(
        hasLine(shellSession, "unknown field") &&
            !hasLine(shellSession, "BAD"),
        "unknown control fields are errors and short-circuit a chain"
    );
    expect(
        shellSession.submit("pixel detach") == SubmitResult::Executed &&
            shellSession.control.target.empty(),
        "pixel detach clears the attached target"
    );

    // Fallback: read-only pixel commands work from the local registry when
    // no target is attached; mutating commands still require an attachment.
    expect(
        shellSession.submit("pixel objects") == SubmitResult::Executed &&
            hasLine(shellSession, "OBJECT session."),
        "pixel objects falls back to the local registry without attachment"
    );
    expect(
        shellSession.submit("pixel set session.1.input hi") ==
                SubmitResult::Executed &&
            hasLine(shellSession, "attach to a Pixel process first"),
        "mutating pixel commands still require an attachment"
    );

    // A second process proves that the plane is not an in-process API only.
    char childName[] = "Pixel Control Test Child";
    char* childArgs[] = {
        const_cast<char*>("pixel_shell_test"),
        const_cast<char*>("--pixel-control-child"),
        childName,
        nullptr
    };

    const pid_t child = ::fork();

    if (child == 0) {
        ::execv("/proc/self/exe", childArgs);
        ::_exit(127);
    }

    expect(child > 0, "a separate Pixel control child process starts");

    if (child > 0) {
        const bool found = waitForControlTarget(static_cast<long>(child));
        expect(found, "the child process is discovered through its socket");

        if (found) {
            expect(
                shellSession.submit(
                    "pixel attach " + std::to_string(static_cast<long>(child))
                ) == SubmitResult::Executed &&
                    hasLine(shellSession, "attached Pixel Control Test Child"),
                "a shell attaches to a different Pixel process"
            );
            expect(
                shellSession.submit("pixel info") == SubmitResult::Executed &&
                    decodedHasLine(
                        shellSession,
                        "PROCESS Pixel Control Test Child " +
                            std::to_string(static_cast<long>(child))
                    ),
                "pixel info reads the child process identity over IPC"
            );

            const std::string childWindowId =
                objectIdOfType(shellSession, "window");
            const std::string childSessionId =
                objectIdOfType(shellSession, "session");

            expect(
                !childWindowId.empty() && !childSessionId.empty(),
                "child objects are listed through the control protocol"
            );

            if (!childWindowId.empty() && !childSessionId.empty()) {
                expect(
                    shellSession.submit("pixel fields " + childSessionId) ==
                            SubmitResult::Executed &&
                        hasLine(
                            shellSession,
                            "FIELD " + childSessionId + " input rw"
                        ),
                    "child session fields are readable from the parent shell"
                );
                expect(
                    shellSession.submit(
                        "pixel set " + childSessionId +
                        ".input \"from parent shell\""
                    ) == SubmitResult::Executed &&
                        decodedHasLine(
                            shellSession,
                            "VALUE " + childSessionId +
                                ".input from parent shell"
                        ),
                    "the parent shell writes into the child session"
                );
                expect(
                    shellSession.submit(
                        "pixel get " + childSessionId + ".input"
                    ) == SubmitResult::Executed &&
                        decodedHasLine(
                            shellSession,
                            "VALUE " + childSessionId +
                                ".input from parent shell"
                        ),
                    "the parent shell reads the changed child field back"
                );
                expect(
                    shellSession.submit(
                        "pixel set " + childWindowId + ".name Renamed Child"
                    ) == SubmitResult::Executed &&
                        shellSession.submit(
                            "pixel get " + childWindowId + ".name"
                        ) == SubmitResult::Executed &&
                        decodedHasLine(
                            shellSession,
                            "VALUE " + childWindowId + ".name Renamed Child"
                        ),
                    "the parent shell manipulates a child window"
                );
                expect(
                    shellSession.submit("pixel logs 200") ==
                            SubmitResult::Executed &&
                        decodedHasLine(shellSession, "child ready"),
                    "child logs are available to the parent shell"
                );
            }
        }

        ::kill(child, SIGTERM);
        int status = 0;
        ::waitpid(child, &status, 0);
        expect(
            WIFEXITED(status) && WEXITSTATUS(status) == 0,
            "the control child exits cleanly"
        );
        expect(
            shellSession.submit("pixel detach") == SubmitResult::Executed,
            "the parent shell detaches from the child"
        );
    }

    Pixel::Control::registry().remove(inspected);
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

    view.insertText("ls | grep src\xc3\xa4");
    expect(
        session.io.input == "ls | grep src\xc3\xa4",
        "view inserts printable UTF-8 input"
    );

    view.backspace();
    expect(
        session.io.input == "ls | grep src",
        "view backspace removes a whole UTF-8 code point"
    );

    view.backspace();
    expect(session.io.input == "ls | grep sr", "view backspace removes ASCII too");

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
        blink.color.enabled && blink.timing.loop && blink.timing.duration > 0,
        "cursor blink helper describes a looping colour animation"
    );

    view.setBlinkDuration(400); // restarts the clock at full "on"
    expect(
        view.cursorColor() == view.palette().semantic.cursorOn,
        "cursor blink starts fully on"
    );

    std::this_thread::sleep_for(std::chrono::milliseconds(240));
    view.tick();
    expect(
        view.cursorColor() == view.palette().semantic.cursorOff,
        "cursor blink switches fully off in the second half"
    );

    std::this_thread::sleep_for(std::chrono::milliseconds(240));
    view.tick();
    expect(
        view.cursorColor() == view.palette().semantic.cursorOn,
        "cursor blink returns fully on in the next period"
    );

    expect(
        view.currentPath() == session.directory.working,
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

    SDL_Event flippedWheel = wheel;
    flippedWheel.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    uiView.onEvent(flippedWheel);
    expect(
        uiView.scrollOffset() == 2,
        "S09: SDL_MOUSEWHEEL_FLIPPED reverses the scroll direction"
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
            buttonPixel == uiView.palette().settings.button,
        "settings button is gray at the top right"
    );

    const int buttonBrightness = brightness(buttonPixel);

    Pixel::UI::Window inputWindow(800, 600);
    inputWindow.input.mouseX = 700;
    inputWindow.input.mouseY = 10;
    uiView.update(inputWindow);

    buffer.clear();
    uiView.drawTo(buffer);
    expect(
        buffer.getPixel(700, 10, buttonPixel) &&
            brightness(buttonPixel) > buttonBrightness,
        "settings button brightens on hover"
    );

    inputWindow.input.mousePressed = true;
    uiView.update(inputWindow);
    inputWindow.input.mousePressed = false;
    inputWindow.input.mouseReleased = true;
    uiView.update(inputWindow);
    inputWindow.input.mouseReleased = false;
    expect(uiView.settingsVisible(), "settings button opens the overlay");

    buffer.clear();
    uiView.drawTo(buffer);
    std::uint32_t panelPixel = 0;
    expect(
        buffer.getPixel(120, 300, panelPixel) &&
            panelPixel == uiView.palette().settings.background,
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
            pixel == uiView.palette().theme.sunCore)
            sunFound = true;
    }
    expect(!sunFound, "no sun indicator is drawn at the bottom right");

    Pixel::UI::Window window(800, 500);
    window.addObject(&view);
    expect(window.scene.objects.size() == 1, "view can be added to a window");

    expect(window.removeObject(&view), "view can be removed from a window");
    expect(window.scene.objects.empty(), "removed view is no longer drawn");

    // Compile-time API checks: the view belongs to Shell, UI only aliases it,
    // and IO stays a pure I/O namespace.
    static_assert(
        std::is_same_v<Pixel::UI::ShellView, Pixel::Shell::ShellView>
    );
    static_assert(std::is_same_v<Pixel::Animation, Pixel::UI::Animation>);
    static_assert(
        !std::is_copy_constructible_v<Session>,
        "S10: Session owns its control registration"
    );
    static_assert(
        !std::is_copy_assignable_v<Session>,
        "S10: Session cannot share a control id by assignment"
    );

    // Compile-time API checks for the documented entry points. main.cpp only
    // needs these calls; no shell.cpp is involved.
    bool (*desktopEntry)(Pixel::UI::Window&) = &Pixel::Shell::sh;
    bool (*autoEntry)() = &Pixel::Shell::sh;
    bool (*ttyScreenEntry)(_Screen::Screen_&) = &Pixel::Shell::_sh;
    bool (*ttyEntry)() = &Pixel::Shell::_sh;
    (void)desktopEntry;
    (void)autoEntry;
    (void)ttyScreenEntry;
    (void)ttyEntry;

    Pixel::Shell::ShellView shellView(session);
    shellView.insertText("x");
    expect(session.io.input == "ls | grep srx", "Shell namespace view works");
}

void testShellModes() {
    static_assert(
        Pixel::Shell::ShellMode::WITH_WINDOW !=
        Pixel::Shell::ShellMode::WITHOUT_WINDOW,
        "_sh mode enum has two distinct values"
    );

    bool (*modeEntry)(Pixel::Shell::ShellMode) = &Pixel::Shell::_sh;
    bool (*streamModeEntry)(
        std::istream&, std::ostream&, Pixel::Shell::ShellMode
    ) = &Pixel::Shell::_sh;
    (void)modeEntry;
    (void)streamModeEntry;

    std::istringstream in("echo mode-ok\nexit\n");
    std::ostringstream out;

    expect(
        Pixel::Shell::_sh(in, out),
        "_sh stream mode completes"
    );
    expect(
        out.str().find("mode-ok") != std::string::npos,
        "_sh stream mode writes command output to the given ostream"
    );
    expect(
        out.str().find("> echo") == std::string::npos,
        "_sh stream mode does not echo the command"
    );

    {
        using Pixel::Shell::SubmitResult;

        Pixel::Shell::Session detail;
        const Pixel::Shell::SubmitOutcome pwd = detail.submitDetailed("pwd", false);
        expect(
            pwd.outcome.result == SubmitResult::Executed && !pwd.outcome.clearOutput &&
                !detail.io.output.empty(),
            "submitDetailed reports pwd output without a clear"
        );

        const Pixel::Shell::SubmitOutcome cls = detail.submitDetailed("cls", false);
        expect(
            cls.outcome.result == SubmitResult::Executed && cls.outcome.clearOutput &&
                detail.io.output.empty(),
            "submitDetailed reports cls and clears the scrollback"
        );

        detail.submitDetailed("echo keep", false);
        const Pixel::Shell::SubmitOutcome chained =
            detail.submitDetailed("help && cls", false);
        expect(
            chained.outcome.clearOutput && detail.io.output.empty(),
            "submitDetailed reports help && cls as a clear"
        );

        const Pixel::Shell::SubmitOutcome afterClear =
            detail.submitDetailed("cls && help", false);
        expect(
            afterClear.outcome.clearOutput && !detail.io.output.empty(),
            "submitDetailed keeps output queued after cls"
        );

        const Pixel::Shell::SubmitOutcome alias =
            detail.submitDetailed("clear", false);
        expect(
            alias.outcome.clearOutput && detail.io.output.empty(),
            "submitDetailed treats clear like cls"
        );
    }

    {
        std::istringstream cli("pwd\ncls\nhelp files\nexit\n");
        std::ostringstream cliOut;

        expect(
            Pixel::Shell::_sh(cli, cliOut),
            "_sh stream mode handles pwd, cls and help"
        );

        const std::string cliText = cliOut.str();
        Pixel::Shell::Session cwd;
        std::size_t cwdCount = 0;
        for (std::size_t pos = cliText.find(cwd.directory.working);
             pos != std::string::npos;
             pos = cliText.find(cwd.directory.working, pos + 1))
            ++cwdCount;

        expect(
            cwdCount >= 2,
            "_sh stream prompt and pwd both show the working directory"
        );

        const std::size_t clearPos = cliText.find("\033[2J\033[H");
        expect(
            clearPos != std::string::npos,
            "cls writes a visible ANSI clear in stream mode"
        );
        expect(
            clearPos != std::string::npos &&
                cliText.find("FILES - directories and paths", clearPos) !=
                    std::string::npos,
            "stream mode prints help after cls"
        );
        expect(
            cliText.find("> pwd") == std::string::npos,
            "_sh stream mode still does not echo commands"
        );
    }

    {
        std::istringstream cli("help files && cls\nexit\n");
        std::ostringstream cliOut;

        Pixel::Shell::_sh(cli, cliOut);
        const std::string cliText = cliOut.str();
        const std::size_t clearPos = cliText.find("\033[2J\033[H");

        expect(
            clearPos != std::string::npos &&
                cliText.find("FILES - directories and paths", clearPos) ==
                    std::string::npos,
            "help && cls clears queued help output in stream mode"
        );
    }

    {
        std::istringstream cli("clear\nexit\n");
        std::ostringstream cliOut;

        Pixel::Shell::_sh(cli, cliOut);
        expect(
            cliOut.str().find("\033[2J\033[H") != std::string::npos,
            "clear alias writes a visible ANSI clear in stream mode"
        );
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 &&
        std::string(argv[1]) == "--pixel-control-child") {
        return runControlChild(argv[2]);
    }

    const std::string scratch = makeScratchDirectory();

    testParserWordsAndIo();
    testShellRegressions();
    testRealCommands(scratch);
    testMixedSyntaxAndHelp();
    testIoInputBridge();
    testChainsAndHistory();
    testControlPlane();
    testMultilineAndLifecycle();
    testShellModes();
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
        "help, Pixel-Control-Plane IPC, scroll, animation and API\n"
    );
    return 0;
}
