#pragma once

// Structured, additive API layer.
//
// Pixel keeps its namespaces as the first two levels. Below them, related
// functions are grouped into structs so code completion shows a small set of
// categories instead of a flat list of helpers. Everything here forwards to
// the existing API; no old name is removed or renamed.

#include "IO/render.hpp"
#include "IO/screen.hpp"
#include "IO/text.hpp"
#include "IO/control.hpp"

#include "UI/window.hpp"
#include "UI/button.hpp"
#include "UI/frame.hpp"
#include "UI/animation.hpp"
#include "UI/run.hpp"

#include "obj/obj.hpp"
#include "obj/obj2.hpp"
#include "obj/text.hpp"

#include "bind.hpp"
#include "render_scale.hpp"

#include <charconv>
#include <initializer_list>
#include <sstream>
#include <type_traits>
#include <utility>

// ---------------------------------------------------------------------------
// _Screen::Screen_::{Lifecycle, View, Pixels}
// ---------------------------------------------------------------------------

namespace _Screen {

inline bool Screen_::Lifecycle::init(Screen_& screen) {
    return screen.init();
}

inline bool Screen_::View::setRenderScale(
    Screen_& screen,
    const ::Dezimal& scale
) {
    return screen.setRenderScale(scale);
}

inline ::Dezimal Screen_::View::renderScale(const Screen_& screen) {
    return screen.renderScale();
}

inline unsigned int Screen_::View::outputWidth(const Screen_& screen) {
    return screen.outputWidth();
}

inline unsigned int Screen_::View::outputHeight(const Screen_& screen) {
    return screen.outputHeight();
}

inline std::pair<unsigned int, unsigned int> Screen_::View::outputSize(
    const Screen_& screen
) {
    return {screen.outputWidth(), screen.outputHeight()};
}

inline bool Screen_::View::usesInternalBuffer(const Screen_& screen) {
    return screen.usesInternalBuffer();
}

inline bool Screen_::View::present(Screen_& screen) {
    return screen.present();
}

inline bool Screen_::Pixels::set(
    Screen_& screen, unsigned int x, unsigned int y, uint32_t color
) {
    return screen.setPixel(x, y, color);
}

inline bool Screen_::Pixels::get(
    Screen_& screen, unsigned int x, unsigned int y, uint32_t& color
) {
    return screen.getPixel(x, y, color);
}

inline bool Screen_::Pixels::clear(Screen_& screen, uint32_t color) {
    return screen.clear(color);
}

inline bool Screen_::Pixels::outputPixel(
    const Screen_& screen,
    unsigned int x, unsigned int y, uint32_t& color
) {
    return screen.getOutputPixel(x, y, color);
}

} // namespace _Screen

// ---------------------------------------------------------------------------
// Pixel::OBJ::Shape::{Draw, Circle, Polygon, Rendering}
// ---------------------------------------------------------------------------

namespace Pixel::OBJ {

template <typename Target>
bool Shape::Draw::rectangle(
    Target& target, const Shape& shape, uint32_t color
) {
    return Pixel::OBJ::rectangle(target, shape, color);
}

template <typename Target>
bool Shape::Draw::rectangle(Target& target, const Shape& shape) {
    return Pixel::OBJ::rectangle(target, shape);
}

template <typename Target>
bool Shape::Draw::circle(Target& target, Shape& shape) {
    return Pixel::OBJ::circle(target, shape);
}

template <typename Target>
bool Shape::Draw::polygon(Target& target, const Shape& shape) {
    return Pixel::OBJ::polygon(target, shape);
}

template <typename Target>
bool Shape::Draw::rounded(Target& target, Shape& shape) {
    return Pixel::OBJ::rounded(target, shape);
}

template <typename Target>
bool Shape::Draw::line(
    Target& target,
    int x1, int y1, int x2, int y2,
    uint32_t color
) {
    return Pixel::OBJ::line(target, x1, y1, x2, y2, color);
}

inline bool Shape::Circle::initialize(Shape& shape) {
    return Pixel::OBJ::initializeCircle(shape);
}

inline bool Shape::Circle::reset(Shape& shape) {
    return Pixel::OBJ::resetCircle(shape);
}

inline bool Shape::Circle::update(Shape& shape) {
    return Pixel::OBJ::updateCircleDeformation(shape);
}

inline bool Shape::Circle::deform(
    Shape& shape,
    unsigned int point,
    const Dezimal& radius,
    unsigned int influence
) {
    return Pixel::OBJ::deformCircle(shape, point, radius, influence);
}

template <typename T>
bool Shape::Circle::deform(
    Shape& shape,
    unsigned int point,
    T radius,
    unsigned int influence
) {
    return Pixel::OBJ::deformCircle(shape, point, radius, influence);
}

inline bool Shape::Polygon::regular(
    Shape& shape,
    std::size_t sides,
    const Dezimal& radius,
    const Dezimal& startAngleDeg
) {
    return Pixel::OBJ::regularPolygon(shape, sides, radius, startAngleDeg);
}

inline bool Shape::Rendering::antialiasing(const Shape& shape) {
    return shape.style.smooth;
}

inline void Shape::Rendering::setAntialiasing(Shape& shape, bool value) {
    shape.style.smooth = value;
}

inline bool Shape::Rendering::resizesSmoothly(const Shape& shape) {
    return shape.style.smoothResize;
}

inline void Shape::Rendering::setResizeSmoothly(Shape& shape, bool value) {
    shape.style.smoothResize = value;
}

// ---------------------------------------------------------------------------
// Pixel::OBJ::Text::{Font, Rendering}
// ---------------------------------------------------------------------------

inline const char* Text::Font::file(FontPreset preset) {
    return Pixel::OBJ::fontPresetFile(preset);
}

inline const char* Text::Font::family(FontPreset preset) {
    return Pixel::OBJ::fontPresetFamily(preset);
}

inline std::string Text::Font::bundledPath(FontPreset preset) {
    return Pixel::OBJ::bundledFontPath(preset);
}

inline bool Text::Rendering::resizesSmoothly(const Text& text) {
    return text.style.smoothResize;
}

inline void Text::Rendering::setResizeSmoothly(Text& text, bool value) {
    text.style.smoothResize = value;
}

} // namespace Pixel::OBJ

// ---------------------------------------------------------------------------
// Pixel::UI::Window::{Lifecycle, View}
// ---------------------------------------------------------------------------

namespace Pixel::UI {

inline bool Window::Lifecycle::open(Window& window) {
    return window.create();
}

inline bool Window::Lifecycle::create(Window& window) {
    return window.create();
}

inline void Window::Lifecycle::retainSdlVideo() {
    Pixel::UI::detail::retainSdlVideo();
}

inline void Window::Lifecycle::releaseSdlVideo() {
    Pixel::UI::detail::releaseSdlVideo();
}

inline bool Window::View::setRenderScale(Window& window, const Dezimal& scale) {
    return window.setRenderScale(scale);
}

inline Dezimal Window::View::renderScale(const Window& window) {
    return window.renderScale();
}

inline bool Window::View::resizeTo(Window& window, int width, int height) {
    return window.resizeTo(width, height);
}

inline void Window::View::syncSizeFromWindow(Window& window) {
    window.syncSizeFromWindow();
}

inline void Window::View::render(Window& window) {
    window.render();
}

inline int Window::View::outputWidth(const Window& window) {
    return window.outputWidth();
}

inline int Window::View::outputHeight(const Window& window) {
    return window.outputHeight();
}

inline std::pair<int, int> Window::View::outputSize(const Window& window) {
    return {window.outputWidth(), window.outputHeight()};
}

inline bool Frame::View::visible(const Frame& frame) {
    return frame.state.visible;
}

inline void Frame::View::setVisible(Frame& frame, bool value) {
    frame.state.visible = value;
}

inline bool Frame::View::enabled(const Frame& frame) {
    return frame.state.enabled;
}

inline void Frame::View::setEnabled(Frame& frame, bool value) {
    frame.state.enabled = value;
}

inline Pixel::Transform Frame::View::transform(const Frame& frame) {
    return frame.transform();
}

inline bool Button::Rendering::antialiasing(const Button& button) {
    return button.style.smooth;
}

inline void Button::Rendering::setAntialiasing(Button& button, bool value) {
    button.style.smooth = value;
}

inline bool Button::Rendering::resizesSmoothly(const Button& button) {
    return button.config.smoothResize || button.style.smoothResize;
}

inline void Button::Rendering::setResizeSmoothly(Button& button, bool value) {
    button.config.smoothResize = value;
}

inline bool Button::View::visible(const Button& button) {
    return button.state.visible;
}

inline void Button::View::setVisible(Button& button, bool value) {
    button.state.visible = value;
}

inline bool Button::View::enabled(const Button& button) {
    return button.state.enabled;
}

inline void Button::View::setEnabled(Button& button, bool value) {
    button.state.enabled = value;
}

} // namespace Pixel::UI

// ---------------------------------------------------------------------------
// Pixel::IO::{Text, Input, Terminal, Surface}
// ---------------------------------------------------------------------------

namespace Pixel::IO {

// Text::String::... — string helpers.
struct Text {
    struct String {
        static std::string lower(std::string value) {
            return Pixel::IO::lower(std::move(value));
        }

        static std::string upper(std::string value) {
            return Pixel::IO::upper(std::move(value));
        }

        static std::string trim(const std::string& value) {
            return Pixel::IO::trim(value);
        }

        static bool containsIgnoreCase(
            const std::string& text,
            const std::string& needle
        ) {
            return Pixel::IO::containsIgnoreCase(text, needle);
        }

        static bool hasShellMetacharacters(const std::string& text) {
            return Pixel::IO::hasShellMetacharacters(text);
        }

        static std::string quote(const std::string& value) {
            return Pixel::IO::quoteArgument(value);
        }
    };

    struct Lines {
        static std::vector<std::string> split(const std::string& text) {
            return Pixel::IO::splitLines(text);
        }

        static std::string join(const std::vector<std::string>& lines) {
            return Pixel::IO::joinLines(lines);
        }

        static void append(
            std::deque<std::string>& lines,
            std::string line,
            std::size_t maxLines = 200
        ) {
            Pixel::IO::appendLine(lines, std::move(line), maxLines);
        }

        template <typename Collection>
        static std::vector<std::string> visible(
            const Collection& lines,
            std::size_t count
        ) {
            return Pixel::IO::visibleLines(lines, count);
        }

        template <typename Sink>
        static void print(
            Sink& sink,
            const std::vector<std::string>& lines
        ) {
            Pixel::IO::printLines(sink, lines);
        }
    };

    struct Scroll {
        static std::size_t limit(
            std::size_t totalLines,
            std::size_t visibleLinesCount
        ) {
            return Pixel::IO::scrollLimit(totalLines, visibleLinesCount);
        }

        static std::size_t clamp(
            std::size_t offset,
            std::size_t totalLines,
            std::size_t visibleLinesCount
        ) {
            return Pixel::IO::clampScrollOffset(
                offset, totalLines, visibleLinesCount
            );
        }

        static void back(std::size_t& offset, std::size_t lines = 1) {
            Pixel::IO::scrollBack(offset, lines);
        }

        static void forward(std::size_t& offset, std::size_t lines = 1) {
            Pixel::IO::scrollForward(offset, lines);
        }

        static void bottom(std::size_t& offset) {
            Pixel::IO::scrollToBottom(offset);
        }

        static void top(
            std::size_t& offset,
            std::size_t totalLines,
            std::size_t visibleLinesCount
        ) {
            Pixel::IO::scrollToTop(offset, totalLines, visibleLinesCount);
        }
    };
};

// Input::Byte / Decode / Edit — input lives in three small groups.
struct Input {
    using Decoder = Pixel::IO::InputDecoder;
    using Event = Pixel::IO::InputEvent;
    using Key = Pixel::IO::KeyCode;

    struct Byte {
        static int read() {
            return Pixel::IO::readByte();
        }

        static bool ready(int timeoutMs = 25) {
            return Pixel::IO::stdinByteReady(timeoutMs);
        }

        static int utf8Length(unsigned char lead) {
            return Pixel::IO::utf8SequenceLength(lead);
        }
    };

    struct Decode {
        using Decoder = Pixel::IO::InputDecoder;
        using Event = Pixel::IO::InputEvent;
        using Key = Pixel::IO::KeyCode;

        static Event key(Key key, int raw = -1) {
            return Pixel::IO::makeKeyEvent(key, raw);
        }

        static Event text(std::string text, int raw = -1) {
            return Pixel::IO::makeTextEvent(std::move(text), raw);
        }

        static Event eof(int raw = -1) {
            return Pixel::IO::makeEofEvent(raw);
        }

        static Event replacement(int raw = -1) {
            return Pixel::IO::makeReplacementEvent(raw);
        }

        static Event read() {
            return Pixel::IO::readInput();
        }

        template <typename ByteReader>
        static Event read(ByteReader reader) {
            return Pixel::IO::readInput(reader);
        }
    };

    struct Edit {
        using Buffer = Pixel::IO::TextInput;

        static void insert(std::string& input, const std::string& text) {
            Pixel::IO::insertText(input, text);
        }

        static void backspace(std::string& input) {
            Pixel::IO::backspace(input);
        }
    };
};

struct Terminal {
    using Raw = Pixel::IO::RawTerminal;
};

struct Surface {
    template <typename Target>
    static bool clear(Target& target, std::uint32_t color) {
        return target.clear(color);
    }

    template <typename Target>
    static void clear(Target& target) {
        target.clear();
    }

    template <typename Target>
    static bool setPixel(
        Target& target,
        unsigned int x,
        unsigned int y,
        std::uint32_t color
    ) {
        return target.setPixel(x, y, color);
    }
};

} // namespace Pixel::IO

// ---------------------------------------------------------------------------
// Pixel::Bind::Graph::{Attach, Draw, Scale}
// ---------------------------------------------------------------------------

namespace Pixel::Bind {

struct Graph {
    struct Attach {
        template <typename Parent, typename Child>
        static bool link(
            Parent& parent,
            Child& child,
            Placement placement = {}
        ) {
            return Pixel::Bind::attach(parent, child, placement);
        }
    };

    struct Draw {
        template <
            typename Target,
            typename Parent,
            typename Scale = NoScale
        >
        static void children(
            Target& target,
            const Parent& parent,
            std::initializer_list<const void*> exclude = {},
            const Scale& scale = Scale{}
        ) {
            Pixel::Bind::drawChildren(target, parent, exclude, scale);
        }
    };

    struct Scale {
        using NoScale = Pixel::Bind::NoScale;

        template <typename T>
        static bool active(const T& scale) {
            return scale.active();
        }
    };
};

} // namespace Pixel::Bind

// ---------------------------------------------------------------------------
// Pixel::Control::Bus::{Registry, Request}
// ---------------------------------------------------------------------------

namespace Pixel::Control {

struct Bus {
    struct Registry {
        static Pixel::Control::Registry& get() {
            return Pixel::Control::registry();
        }
    };

    struct Request {
        using Result = Pixel::Control::RequestResult;
        using Target = Pixel::Control::Target;

        static Result send(
            const std::string& path,
            const std::string& line
        ) {
            return Pixel::Control::request(path, line);
        }
    };

    // Target discovery without knowing the socket directory or protocol.
    struct Discovery {
        static std::vector<Target> targets() {
            return Pixel::Control::discoverTargets();
        }
    };

    // The local process is reachable through the registry without IPC.
    struct Local {
        static std::string name() {
            return Pixel::Control::registry().processName();
        }

        static std::vector<std::string> objects() {
            return Pixel::Control::registry().objectLines();
        }

        static std::vector<std::string> fields(
            const std::string& id = {}
        ) {
            return Pixel::Control::registry().fieldLines(id);
        }
    };

    // Typed field access: no manual "GET <id>.<field>" strings, no guessing
    // whether the reply starts with VALUE or ERROR.
    template <typename T>
    struct Typed {
        struct Result {
            struct Data {
                bool ok = false;
                T value {};
                std::vector<std::string> lines;
            } data;
        };

        struct ActionResult {
            struct Data {
                bool ok = false;
                std::string value;
                std::vector<std::string> lines;
            } data;
        };

        static Result get(
            const std::string& path,
            const std::string& reference
        ) {
            const Pixel::Control::RequestResult raw = request(
                path, "GET " + encode(reference)
            );
            Result result;
            result.data.lines = raw.response.lines;
            applyValue(raw, result);
            return result;
        }

        static Result set(
            const std::string& path,
            const std::string& reference,
            const T& value
        ) {
            std::ostringstream text;
            if constexpr (std::is_same_v<T, std::string>)
                text << value;
            else if constexpr (std::is_same_v<T, bool>)
                text << (value ? "1" : "0");
            else
                text << value;

            const Pixel::Control::RequestResult raw = request(
                path,
                "SET " + encode(reference) + " " + encode(text.str())
            );
            Result result;
            result.data.lines = raw.response.lines;
            applyValue(raw, result);
            return result;
        }

        static ActionResult call(
            const std::string& path,
            const std::string& reference,
            std::initializer_list<std::string> args = {}
        ) {
            std::string line = "CALL " + encode(reference);
            for (const std::string& arg : args)
                line += " " + encode(arg);

            const Pixel::Control::RequestResult raw = request(path, line);
            ActionResult result;
            result.data.lines = raw.response.lines;

            if (!raw.response.ok || raw.response.lines.empty() ||
                raw.response.lines.front().rfind("OK ", 0) != 0)
                return result;

            const std::vector<std::string> words =
                detail::splitWords(raw.response.lines.front());
            if (words.size() >= 3)
                result.data.value = decode(words[2]);
            result.data.ok = true;
            return result;
        }

    private:
        static void applyValue(
            const Pixel::Control::RequestResult& raw,
            Result& result
        ) {
            if (!raw.response.ok || raw.response.lines.empty() ||
                raw.response.lines.front().rfind("VALUE ", 0) != 0)
                return;

            const std::vector<std::string> words =
                detail::splitWords(raw.response.lines.front());
            if (words.size() < 3)
                return;

            bool parsed = false;
            result.data.value = parse(decode(words[2]), parsed);
            result.data.ok = parsed;
        }

        static T parse(const std::string& text, bool& ok) {
            if constexpr (std::is_same_v<T, std::string>) {
                ok = true;
                return text;
            } else if constexpr (std::is_same_v<T, bool>) {
                if (text == "true" || text == "1") {
                    ok = true;
                    return true;
                }
                if (text == "false" || text == "0") {
                    ok = true;
                    return false;
                }
                ok = false;
                return false;
            } else {
                T value {};
                std::istringstream stream(text);
                stream >> value;
                ok = !stream.fail();
                return value;
            }
        }
    };
};

} // namespace Pixel::Control
