// Regression test for the additive struct-based API layer. The old free
// functions stay valid; these checks use only the grouped entry points.
#include "../include/pixel.hpp"

#include <cstdint>
#include <deque>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (condition)
        return;

    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}

} // namespace

int main() {
    Pixel::UI::Window window(16, 16);
    window.state.initialized = true;

    Pixel::OBJ::Shape shape;
    shape.bounds.x = 1;
    shape.bounds.y = 1;
    shape.bounds.width = 4;
    shape.bounds.height = 4;
    shape.style.color = 0xFF112233u;

    check(
        Pixel::OBJ::Shape::Draw::rectangle(window, shape),
        "Shape::Draw::rectangle draws through the grouped API"
    );

    std::uint32_t pixel = 0;
    check(
        window.getPixel(1, 1, pixel) && pixel == shape.style.color,
        "grouped rectangle reaches the target"
    );

    check(
        Pixel::OBJ::Shape::Draw::line(
            window, 8, 8, 12, 12, 0xFFFFFFFFu
        ),
        "Shape::Draw::line draws through the grouped API"
    );

    check(
        Pixel::OBJ::Shape::Circle::initialize(shape),
        "Shape::Circle::initialize is grouped"
    );

    check(
        Pixel::OBJ::Shape::Polygon::regular(shape, 6) &&
            shape.geometry.polygon.size() == 6,
        "Shape::Polygon::regular is grouped"
    );

    Pixel::OBJ::Shape::Rendering::setAntialiasing(shape, true);
    Pixel::OBJ::Shape::Rendering::setResizeSmoothly(shape, true);
    check(
        Pixel::OBJ::Shape::Rendering::antialiasing(shape) &&
            Pixel::OBJ::Shape::Rendering::resizesSmoothly(shape) &&
            shape.style.smooth && shape.style.smoothResize,
        "Shape::Rendering names antialiasing and resize separately"
    );

    check(
        Pixel::OBJ::Text::Font::file(Pixel::OBJ::FontPreset::JetBrainsMono) !=
                nullptr &&
            Pixel::OBJ::Text::Font::family(
                Pixel::OBJ::FontPreset::JetBrainsMono
            ) != nullptr,
        "Text::Font groups font lookup"
    );

    Pixel::OBJ::Text text(0, 0, "x");
    Pixel::OBJ::Text::Rendering::setResizeSmoothly(text, true);
    check(
        Pixel::OBJ::Text::Rendering::resizesSmoothly(text) &&
            text.style.smoothResize,
        "Text::Rendering names smoothResize explicitly"
    );

    check(
        Pixel::IO::Text::String::trim("  hi  ") == "hi" &&
            Pixel::IO::Text::String::lower("AB") == "ab",
        "IO::Text::String groups string helpers"
    );

    check(
        Pixel::IO::Text::Lines::split("a\nb").size() == 2 &&
            Pixel::IO::Text::Lines::join({"a", "b"}) == "a\nb\n",
        "IO::Text::Lines groups line helpers"
    );

    std::deque<std::string> scrollback;
    Pixel::IO::Text::Lines::append(scrollback, "newest", 1);
    check(
        scrollback.size() == 1 &&
            Pixel::IO::Text::Lines::visible(scrollback, 1).front() ==
                "newest",
        "IO::Text::Lines::visible forwards to the deque overload"
    );

    std::size_t offset = 0;
    Pixel::IO::Text::Scroll::back(offset, 2);
    check(offset == 2, "IO::Text::Scroll::back is grouped");
    Pixel::IO::Text::Scroll::bottom(offset);
    check(offset == 0, "IO::Text::Scroll::bottom is grouped");

    const Pixel::IO::Input::Event event =
        Pixel::IO::Input::Decode::text("x");
    check(
        event.content.text == "x",
        "IO::Input::Decode groups input event factories"
    );

    std::string editing = "ab";
    Pixel::IO::Input::Edit::backspace(editing);
    check(
        editing == "a",
        "IO::Input::Edit groups text editing helpers"
    );

    window.framebuffer.bgColor = 0xFF010203u;
    Pixel::IO::Surface::clear(window);
    check(
        window.getPixel(1, 1, pixel) && pixel == 0xFF010203u,
        "IO::Surface::clear clears the window buffer"
    );

    const Pixel::UI::Animation animation =
        Pixel::UI::Animation::Factory::blink(
            400, 0xFF000000u, 0xFFFFFFFFu
        );
    check(
        animation.color.enabled && animation.timing.loop &&
            animation.timing.duration == 400,
        "Animation::Factory groups animation descriptions"
    );

    check(
        Pixel::UI::Window::View::outputWidth(window) == 16 &&
            Pixel::UI::Window::View::outputHeight(window) == 16 &&
            Pixel::UI::Window::View::outputSize(window) ==
                std::pair<int, int>(16, 16) &&
            Pixel::UI::Window::View::renderScale(window) == 1,
        "Window::View groups output size and render scale access"
    );

    Pixel::UI::Frame frame(window);
    Pixel::UI::Frame::View::setVisible(frame, true);
    Pixel::UI::Frame::View::setEnabled(frame, false);
    check(
        Pixel::UI::Frame::View::visible(frame) &&
            !Pixel::UI::Frame::View::enabled(frame),
        "Frame::View groups state access"
    );

    Pixel::UI::Button button;
    Pixel::UI::Button::Rendering::setAntialiasing(button, true);
    Pixel::UI::Button::Rendering::setResizeSmoothly(button, true);
    Pixel::UI::Button::View::setVisible(button, false);
    check(
        Pixel::UI::Button::Rendering::antialiasing(button) &&
            Pixel::UI::Button::Rendering::resizesSmoothly(button) &&
            !Pixel::UI::Button::View::visible(button),
        "Button::Rendering and Button::View group flags explicitly"
    );

    Pixel::Screen screen;
    check(
        _Screen::Screen_::View::renderScale(screen) == 1 &&
            _Screen::Screen_::View::outputSize(screen) ==
                std::pair<unsigned int, unsigned int>(0u, 0u) &&
            !_Screen::Screen_::View::usesInternalBuffer(screen),
        "Screen_::View groups render scale and output size"
    );

    static_assert(
        std::is_same_v<Pixel::Shape, Pixel::OBJ::Shape> &&
            std::is_same_v<Pixel::Screen, _Screen::Screen_> &&
            std::is_same_v<Pixel::Polygon, Pixel::OBJ::Polygon> &&
            std::is_same_v<Pixel::ShellView, Pixel::Shell::ShellView> &&
            std::is_same_v<Pixel::Animation, Pixel::UI::Animation>,
        "top-level compatibility aliases still name the canonical types"
    );

    Pixel::OBJ::Shape parent;
    Pixel::OBJ::Shape child;
    check(
        Pixel::Bind::Graph::Attach::link(parent, child),
        "Bind::Graph::Attach groups attachment"
    );
    Pixel::Bind::Graph::Draw::children(window, parent);

    Pixel::Control::Registry& local = Pixel::Control::Bus::Registry::get();
    const std::string fieldId = local.add("test");
    int fieldValue = 42;
    local.expose(
        fieldId, "answer",
        [&fieldValue] { return std::to_string(fieldValue); },
        [&fieldValue](const std::string& value) {
            fieldValue = std::stoi(value);
            return true;
        }
    );

    Pixel::Control::ensureServer();
    const std::string socket =
        Pixel::Control::detail::socketPath(static_cast<long>(::getpid()));

    const Pixel::Control::Bus::Typed<int>::Result typedRead =
        Pixel::Control::Bus::Typed<int>::get(socket, fieldId + ".answer");
    check(
        typedRead.data.ok && typedRead.data.value == 42,
        "Control::Bus::Typed<int>::get parses VALUE replies"
    );

    const Pixel::Control::Bus::Typed<int>::Result typedWrite =
        Pixel::Control::Bus::Typed<int>::set(
            socket, fieldId + ".answer", 7
        );
    check(
        typedWrite.data.ok && typedWrite.data.value == 7 && fieldValue == 7,
        "Control::Bus::Typed<int>::set writes and reads back typed values"
    );
    local.remove(fieldId);

    Pixel::Shell::Session session;
    check(
        Pixel::Shell::Commands::Help::overview().size() > 0 &&
            Pixel::Shell::Commands::Display::clear(session) &&
            session.io.output.empty(),
        "Shell::Commands groups help and clear"
    );

    static_assert(
        Pixel::Shell::Types::Mode::WITH_WINDOW !=
                Pixel::Shell::Types::Mode::WITHOUT_WINDOW &&
            Pixel::Shell::Types::Mode::FRAMEBUFFER ==
                Pixel::Shell::Types::Mode::WITH_WINDOW &&
            Pixel::Shell::Types::Mode::STREAMS ==
                Pixel::Shell::Types::Mode::WITHOUT_WINDOW,
        "ShellMode has readable aliases for the old names"
    );

    std::istringstream trapIn("pwd\nexit\n");
    std::ostringstream trapOut;
    check(
        Pixel::Shell::_sh(
            trapIn, trapOut, Pixel::Shell::ShellMode::FRAMEBUFFER
        ) &&
            trapOut.str().find('/') != std::string::npos,
        "the stream overload no longer discards streams for FRAMEBUFFER"
    );

    std::istringstream runtimeIn("exit\n");
    std::ostringstream runtimeOut;
    check(
        !Pixel::Shell::Runtime::workingDirectory().empty() &&
            Pixel::Shell::Runtime::Streams::run(runtimeIn, runtimeOut),
        "Shell::Runtime groups state and stream plumbing"
    );

    check(
        Pixel::Shell::Execution::run(session, "pwd", false).outcome.result ==
            Pixel::Shell::Types::SubmitResult::Executed &&
            Pixel::Shell::Execution::done(session) == session.state.done,
        "Shell::Execution groups one submitted line and its result"
    );

    check(
        Pixel::Shell::Syntax::Lexer::run("echo hi").size() >= 2 &&
            Pixel::Shell::Syntax::Parse::run("echo hi").content.statements.size() == 1,
        "Shell::Syntax groups lexer and parser entry points"
    );

    check(
        Pixel::Shell::Manual::overview().size() > 0 &&
            Pixel::Shell::Manual::page("files").size() > 0 &&
            Pixel::Shell::Manual::Lookup::normalize("FILES") == "files" &&
            Pixel::Shell::Manual::Index::topics().size() > 0,
        "Shell::Manual groups the help system"
    );

    Pixel::Shell::ShellRect rect {{0, 0, 10, 10}};
    const std::unique_ptr<Pixel::Shell::ShellView> groupedView =
        Pixel::Shell::View::Create::make(session);
    check(
        Pixel::Shell::View::Theme::dark().semantic.cursorOn != 0 &&
            Pixel::Shell::View::Draw::blend(0u, 0xFFFFFFFFu, 0.5f) != 0 &&
            Pixel::Shell::View::Layout::hit(rect, 1, 1) &&
            groupedView != nullptr,
        "Shell::View groups themes, drawing, layout and construction"
    );

    if (groupedView) {
        Pixel::Shell::ShellView::Presentation::tick(*groupedView);
        session.io.input.clear();
        Pixel::Shell::ShellView::Interaction::insert(*groupedView, "x");
        check(
            session.io.input == "x" &&
                !Pixel::Shell::ShellView::Interaction::path(*groupedView)
                     .empty() &&
                Pixel::Shell::ShellView::Presentation::lineColor(
                    *groupedView, "hi"
                ) != 0,
            "ShellView::{Presentation,Interaction} group view operations"
        );
    }

    check(
        Pixel::Shell::Session::Submit::run(
            session, "echo grouped", false
        ).outcome.result == Pixel::Shell::Types::SubmitResult::Executed &&
            Pixel::Shell::Session::Output::count(session) > 0 &&
            !Pixel::Shell::Session::Output::last(session).empty() &&
            Pixel::Shell::Session::Location::current(session) ==
                session.directory.working,
        "Session::{Submit,Output,Location} group session operations"
    );

    check(
        Pixel::Shell::Cursor::Blink::animation().color.enabled,
        "Shell::Cursor::Blink groups the cursor animation"
    );

    std::istringstream in("echo structured\nexit\n");
    std::ostringstream out;
    check(
        Pixel::Shell::Entry::Streams::run(in, out) &&
            out.str().find("structured") != std::string::npos,
        "Shell::Entry::Streams groups the command-line entry point"
    );

    if (failures != 0) {
        std::cerr << "FAILED: " << failures << " structured API check(s)\n";
        return 1;
    }

    std::cout << "structured API test OK\n";
    return 0;
}
