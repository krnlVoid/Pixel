#pragma once

// include
#include "shell_interpreter.hpp"

#include "../src/IO/text.hpp"
#include "../src/IO/screen.hpp"
#include "../src/UI/window.hpp"
#include "../src/UI/animation.hpp"
#include "../src/UI/run.hpp"
#include "../src/obj/obj.hpp"
#include "../src/obj/obj2.hpp"
#include "../src/obj/text.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace Pixel::Shell {

// The shell owns its presentation, but uses Pixel::IO for text/scrollback and
// logical input events, Pixel::UI for Drawable/Animation and OBJ for text/shapes.
// Pixel::IO only decodes bytes into generic events; it never knows Shell types.
inline constexpr std::uint32_t shellHeaderBackground = 0xFF17232Eu;
inline constexpr std::uint32_t shellHeaderText =      0xFF9ED0FFu;
inline constexpr std::uint32_t shellPromptBackground = 0xFF141E28u;
inline constexpr std::uint32_t shellDividerColor =     0xFF2C3E50u;
inline constexpr std::uint32_t shellGutterColor =      0xFF2D7D68u;
inline constexpr std::uint32_t shellCwdColor =         0xFF74E6C2u;
inline constexpr std::uint32_t shellSymbolColor =      0xFFFFC978u;
inline constexpr std::uint32_t shellInputColor =       0xFFE6EDF3u;
inline constexpr std::uint32_t shellEchoColor =        0xFF7A8896u;
inline constexpr std::uint32_t shellErrorColor =       0xFFFF6B6Bu;
inline constexpr std::uint32_t shellBoolColor =        0xFFB79BFFu;
inline constexpr std::uint32_t shellHintColor =        0xFF5C6B7Au;
inline constexpr std::uint32_t shellCursorColor =      0xFF65D0A6u;
inline constexpr std::uint32_t shellCursorDimColor =    shellPromptBackground;

// Kept for code that used the old names.
inline constexpr std::uint32_t shellTextColor =  0xFFD7DFE8u;
inline constexpr std::uint32_t shellPromptColor = shellSymbolColor;

struct ShellPalette {
    struct Chrome {
        std::uint32_t headerBackground = shellHeaderBackground;
        std::uint32_t headerText = shellHeaderText;
        std::uint32_t promptBackground = shellPromptBackground;
        std::uint32_t divider = shellDividerColor;
        std::uint32_t gutter = shellGutterColor;
    } chrome;

    struct Semantic {
        std::uint32_t cwd = shellCwdColor;
        std::uint32_t symbol = shellSymbolColor;
        std::uint32_t input = shellInputColor;
        std::uint32_t echo = shellEchoColor;
        std::uint32_t error = shellErrorColor;
        std::uint32_t boolean = shellBoolColor;
        std::uint32_t hint = shellHintColor;
        std::uint32_t cursorOn = shellCursorColor;
        std::uint32_t cursorOff = shellCursorDimColor;
    } semantic;

    struct Settings {
        std::uint32_t background = 0xFF101922u;
        std::uint32_t border = 0xFF3C4E60u;
        std::uint32_t button = 0xFF5D6873u;
        std::uint32_t buttonHover = 0xFF8B98A5u;
        std::uint32_t buttonText = 0xFFF2F6FAu;
        std::uint32_t accent = shellCursorColor;
    } settings;

    struct Theme {
        std::uint32_t sunCore = 0xFFFFC857u;
        std::uint32_t sunRay = 0xFFFFB43Au;
        std::uint32_t sunLabel = 0xFFFFD98Au;
    } theme;
};

inline ShellPalette darkShellPalette() {
    return {};
}

inline ShellPalette sunnyShellPalette() {
    ShellPalette palette;
    palette.chrome.headerBackground = 0xFF3A2A1Eu;
    palette.chrome.headerText = 0xFFFFE0A8u;
    palette.chrome.promptBackground = 0xFF2A2018u;
    palette.chrome.divider = 0xFF6B4E2Eu;
    palette.chrome.gutter = 0xFFFFC857u;
    palette.semantic.cwd = 0xFFFFD98Au;
    palette.semantic.symbol = 0xFFFF9A66u;
    palette.semantic.input = 0xFFFFF4DCu;
    palette.semantic.echo = 0xFFBFA98Cu;
    palette.semantic.cursorOn = 0xFFFFC857u;
    palette.semantic.cursorOff = palette.chrome.promptBackground;
    palette.settings.background = 0xFF241A12u;
    palette.settings.border = 0xFF8B6538u;
    palette.settings.button = 0xFF6B5A45u;
    palette.settings.buttonHover = 0xFFA88B62u;
    palette.settings.accent = 0xFFFFB43Au;
    palette.theme.sunCore = 0xFFFFE08Au;
    palette.theme.sunRay = 0xFFFF9A3Cu;
    return palette;
}

inline ShellPalette oceanShellPalette() {
    ShellPalette palette;
    palette.chrome.headerBackground = 0xFF102A3Au;
    palette.chrome.headerText = 0xFFA8E6FFu;
    palette.chrome.promptBackground = 0xFF0E202Bu;
    palette.chrome.divider = 0xFF285268u;
    palette.chrome.gutter = 0xFF3FB6C9u;
    palette.semantic.cwd = 0xFF8FE3E6u;
    palette.semantic.symbol = 0xFF7FD8FFu;
    palette.semantic.input = 0xFFE2F7FFu;
    palette.semantic.echo = 0xFF7EA3B5u;
    palette.semantic.cursorOn = 0xFF5CD6E6u;
    palette.semantic.cursorOff = palette.chrome.promptBackground;
    palette.settings.background = 0xFF0B1D27u;
    palette.settings.border = 0xFF367A91u;
    palette.settings.button = 0xFF4A6878u;
    palette.settings.buttonHover = 0xFF7EAABDu;
    palette.settings.accent = 0xFF5CD6E6u;
    palette.theme.sunCore = 0xFFBFF3E6u;
    palette.theme.sunRay = 0xFF7FD8FFu;
    palette.theme.sunLabel = 0xFFD6FFF4u;
    return palette;
}

inline std::uint32_t shellBlendColor(
    std::uint32_t from,
    std::uint32_t to,
    float amount
) {
    const float t = std::max(0.0f, std::min(1.0f, amount));
    std::uint32_t result = 0;

    for (int shift : {0, 8, 16, 24}) {
        const int a = static_cast<int>((from >> shift) & 0xFFu);
        const int b = static_cast<int>((to >> shift) & 0xFFu);
        const int value = a + static_cast<int>((b - a) * t + 0.5f);
        result |= static_cast<std::uint32_t>(
            std::max(0, std::min(255, value))
        ) << shift;
    }

    return result;
}

template <typename Target>
inline void shellFillRect(
    Target& target,
    int x,
    int y,
    int width,
    int height,
    std::uint32_t color
) {
    if (!Pixel::Detail::targetInitialized(target) || width <= 0 || height <= 0)
        return;

    const int targetWidth = static_cast<int>(Pixel::Detail::targetWidth(target));
    const int targetHeight = static_cast<int>(Pixel::Detail::targetHeight(target));

    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(targetWidth, x + width);
    const int y1 = std::min(targetHeight, y + height);

    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            target.setPixel(
                static_cast<unsigned int>(px),
                static_cast<unsigned int>(py),
                color
            );
        }
    }
}

template <typename Target>
inline void shellFillCircle(
    Target& target,
    int centerX,
    int centerY,
    int radius,
    std::uint32_t color
) {
    if (radius <= 0)
        return;

    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            if (x * x + y * y > radius * radius)
                continue;

            shellFillRect(
                target,
                centerX + x,
                centerY + y,
                1,
                1,
                color
            );
        }
    }
}

inline int shellTextWidth(OBJ::Text& text, const std::string& value) {
    text.content.value = value;
    return std::max(0, text.getWidth());
}

inline std::string shellEllipsizeLeft(
    OBJ::Text& measure,
    const std::string& value,
    int maxWidth
) {
    if (maxWidth <= 0 || value.empty())
        return {};

    measure.content.value = "M";
    const int charWidth = std::max(1, measure.getWidth());
    const std::size_t maxChars =
        static_cast<std::size_t>(maxWidth / charWidth);

    if (value.size() <= maxChars)
        return value;

    if (maxChars <= 3)
        return value.substr(value.size() - std::min(maxChars, value.size()));

    return "..." + value.substr(value.size() - (maxChars - 3));
}

// Palette-aware classification of an output line. ShellView::lineColor()
// delegates here so the active theme also colours ordinary command output.
inline std::uint32_t shellLineColor(
    const std::string& line,
    const ShellPalette& palette = darkShellPalette()
) {
    if (line.rfind("error:", 0) == 0 ||
        Pixel::IO::containsIgnoreCase(line, "permission denied"))
        return palette.semantic.error;

    if (line.rfind("> ", 0) == 0 || line.rfind("... ", 0) == 0)
        return palette.semantic.echo;

    if (line == "True" || line == "False")
        return palette.semantic.boolean;

    return palette.semantic.input;
}

inline UI::Animation makeCursorBlinkAnimation(
    unsigned int duration = 560,
    std::uint32_t onColor = shellCursorColor,
    std::uint32_t offColor = shellCursorDimColor
) {
    UI::Animation animation;
    animation.color = {true, onColor, offColor};
    animation.timing.duration = duration;
    animation.timing.loop = true;
    return animation;
}

struct ShellRect {
    struct Geometry {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    } geometry;
};

inline bool shellHit(const ShellRect& rect, int x, int y) {
    return x >= rect.geometry.x && y >= rect.geometry.y &&
           x < rect.geometry.x + rect.geometry.width && y < rect.geometry.y + rect.geometry.height;
}

enum class ShellButtonId {
    Settings,
    Close,
    ThemeDark,
    ThemeSunny,
    ThemeOcean,
    Font14,
    Font16,
    Font18,
    Font20,
    BlinkSlow,
    BlinkNormal,
    BlinkFast
};

struct ShellUiButton {
    struct Identity {
        ShellButtonId id = ShellButtonId::Settings;
    } identity;

    struct Widget {
        std::unique_ptr<UI::Button> button;
    } widget;
};

// Text-only shell presentation. The buttons are real Pixel::UI::Button
// objects: hover, clicks, rounded corners and centered text all come from the
// UI layer. The shell only supplies layout, palette and actions.
class ShellView final : public UI::Drawable,
                        public Pixel::LifetimeToken,
                        public Pixel::Bindable<ShellView> {
    using BlinkClock = std::chrono::steady_clock;

public:
    // Structured API: grouped entry points for the view object. The public
    // methods themselves stay exactly where they were.
    struct Presentation {
        static void tick(ShellView& view) { view.tick(); }

        static void draw(ShellView& view, UI::Window& window) {
            view.draw(window);
        }

        template <typename Target>
        static void drawTo(ShellView& view, Target& target) {
            view.drawTo(target);
        }

        static std::uint32_t lineColor(
            const ShellView& view,
            const std::string& value
        ) {
            return view.lineColor(value);
        }
    };

    struct Interaction {
        static void insert(ShellView& view, const std::string& text) {
            view.insertText(text);
        }

        static void input(ShellView& view, const IO::InputEvent& event) {
            view.onInput(event);
        }

        static std::string path(const ShellView& view) {
            return view.currentPath();
        }

        static bool settingsVisible(const ShellView& view) {
            return view.settingsVisible();
        }
    };

    explicit ShellView(Shell::Session& session, int margin = 12)
        : session_(&session),
          margin_(margin) {
        resetCursorBlink();
        ensureButtons();

        controlId_ = Pixel::Control::registry().add("shellview");

        Pixel::Control::registry().expose(
            controlId_, "input",
            [this] { return session_->io.input; },
            [this](const std::string& value) {
                session_->io.input = value;
                return true;
            }
        );
        Pixel::Control::registry().expose(
            controlId_, "settingsOpen",
            [this] { return std::to_string(settingsOpen_); },
            [this](const std::string& value) {
                settingsOpen_ = value == "1" || value == "true";
                return true;
            }
        );
        Pixel::Control::registry().expose(
            controlId_, "fontSize",
            [this] { return std::to_string(fontSize_); },
            [this](const std::string& value) {
                try {
                    setFontSize(
                        static_cast<unsigned int>(std::stoul(value))
                    );
                    return true;
                } catch (const std::exception&) {
                    return false;
                }
            }
        );
        Pixel::Control::registry().expose(
            controlId_, "blinkDuration",
            [this] { return std::to_string(blinkDuration_); },
            [this](const std::string& value) {
                try {
                    setBlinkDuration(
                        static_cast<unsigned int>(std::stoul(value))
                    );
                    return true;
                } catch (const std::exception&) {
                    return false;
                }
            }
        );
        Pixel::Control::registry().expose(
            controlId_, "scrollOffset",
            [this] { return std::to_string(scrollOffset_); },
            [this](const std::string& value) {
                try {
                    scrollOffset_ =
                        static_cast<std::size_t>(std::stoul(value));
                    clampScroll();
                    return true;
                } catch (const std::exception&) {
                    return false;
                }
            }
        );
        Pixel::Control::registry().expose(
            controlId_, "palette",
            [this] {
                return std::to_string(palette_.chrome.headerBackground) + ":" +
                    std::to_string(palette_.chrome.promptBackground);
            }
        );

        Pixel::Control::registry().action(
            controlId_, "submit",
            [this](const std::vector<std::string>&) {
                submitLine();
                return std::string("submitted");
            }
        );
        Pixel::Control::registry().action(
            controlId_, "settings",
            [this](const std::vector<std::string>&) {
                toggleSettings();
                return std::to_string(settingsOpen_);
            }
        );
        Pixel::Control::registry().action(
            controlId_, "top",
            [this](const std::vector<std::string>&) {
                scrollToTop();
                return std::to_string(scrollOffset_);
            }
        );
        Pixel::Control::registry().action(
            controlId_, "bottom",
            [this](const std::vector<std::string>&) {
                scrollToBottom();
                return std::string("0");
            }
        );

        Pixel::Control::registry().log(controlId_ + " created");
    }

    ~ShellView() override {
        Pixel::Control::registry().log(controlId_ + " destroyed");
        Pixel::Control::registry().remove(controlId_);
    }

    void draw(UI::Window& window) override {
        drawTo(window);
    }

    void update(UI::Window& window) override {
        layoutButtons();

        if (backdrop_) {
            backdrop_->state.visible = settingsOpen_;
            backdrop_->update(window);
        }

        for (ShellUiButton& entry : buttons_) {
            entry.widget.button->state.visible = buttonVisible(entry.identity.id);
            entry.widget.button->update(window);
        }

        tick();
    }

    void onEvent(const SDL_Event& event) override {
        if (event.type == SDL_MOUSEMOTION) {
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            return;
        }

        if (event.type == SDL_MOUSEBUTTONDOWN &&
            event.button.button == SDL_BUTTON_LEFT) {
            mouseX_ = event.button.x;
            mouseY_ = event.button.y;
            return;
        }

        if (event.type == SDL_MOUSEWHEEL) {
            // Natural scrolling flips the sign of the wheel delta. Normalise
            // it first so a positive value always means "scroll up".
            int direction = event.wheel.y;

            if ((event.wheel.direction & SDL_MOUSEWHEEL_FLIPPED) != 0)
                direction = -direction;

            const auto amount = static_cast<std::size_t>(
                direction < 0
                    ? -static_cast<std::int64_t>(direction)
                    : static_cast<std::int64_t>(direction)
            );

            if (direction > 0)
                scrollBack(amount * 3);
            else if (direction < 0)
                scrollForward(amount * 3);
            return;
        }

        if (event.type == SDL_TEXTINPUT) {
            onInput(Pixel::IO::makeTextEvent(event.text.text));
            return;
        }

        if (event.type != SDL_KEYDOWN)
            return;

        // SDL and the TTY decoder produce the same logical InputEvent. That
        // keeps history/Up/Down handling in one place: ShellView::onInput().
        onInput(inputEventFromSdl(event));
    }

    // Single consumer for keyboard events from Pixel::IO and from SDL. Both
    // paths call historyBack()/historyForward(), which write the recalled
    // command directly into Session::input.
    void onInput(const Pixel::IO::InputEvent& event) {
        using Pixel::IO::KeyCode;

        if (event.content.eof)
            return;

        if (event.identity.code == KeyCode::CtrlS) {
            toggleSettings();
            return;
        }

        if (event.identity.code == KeyCode::CtrlC) {
            session_->state.done = true;
            return;
        }

        if (event.identity.code == KeyCode::CtrlD) {
            if (session_->io.input.empty())
                session_->state.done = true;
            return;
        }

        if (settingsOpen_) {
            if (event.identity.code == KeyCode::Text) {
                for (const char digit : event.content.text)
                    handleSettingsDigit(digit);
            } else if (
                event.identity.code == KeyCode::Escape ||
                event.identity.code == KeyCode::Enter
            ) {
                settingsOpen_ = false;
            }
            return;
        }

        switch (event.identity.code) {
            case KeyCode::Text:
                insertText(event.content.text);
                break;
            case KeyCode::Up:
                historyBack();
                break;
            case KeyCode::Down:
                historyForward();
                break;
            case KeyCode::Enter:
                submitLine();
                break;
            case KeyCode::Backspace:
                backspace();
                break;
            case KeyCode::PageUp:
                scrollPageUp();
                break;
            case KeyCode::PageDown:
                scrollPageDown();
                break;
            case KeyCode::Home:
                scrollToTop();
                break;
            case KeyCode::End:
                scrollToBottom();
                break;
            case KeyCode::Escape:
                session_->io.input.clear();
                break;
            default:
                break;
        }
    }

    Pixel::IO::InputEvent inputEventFromSdl(const SDL_Event& event) const {
        if (event.type == SDL_TEXTINPUT)
            return Pixel::IO::makeTextEvent(event.text.text);

        if (event.type != SDL_KEYDOWN)
            return {};

        const SDL_Keycode key = event.key.keysym.sym;
        const SDL_Scancode scancode = event.key.keysym.scancode;
        const bool control =
            (event.key.keysym.mod & (KMOD_LCTRL | KMOD_RCTRL)) != 0;

        if (control && key == SDLK_s)
            return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::CtrlS, key);
        if (control && key == SDLK_c)
            return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::CtrlC, key);
        if (control && key == SDLK_d)
            return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::CtrlD, key);

        // Check the physical scancode too. Some keyboard layouts/keymaps give
        // arrow events a surprising sym value, but the scancode is stable.
        if (key == SDLK_UP || scancode == SDL_SCANCODE_UP)
            return Pixel::IO::makeKeyEvent(
                Pixel::IO::KeyCode::Up,
                static_cast<int>(scancode)
            );

        if (key == SDLK_DOWN || scancode == SDL_SCANCODE_DOWN)
            return Pixel::IO::makeKeyEvent(
                Pixel::IO::KeyCode::Down,
                static_cast<int>(scancode)
            );

        switch (key) {
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::Enter, key);
            case SDLK_BACKSPACE:
                return Pixel::IO::makeKeyEvent(
                    Pixel::IO::KeyCode::Backspace,
                    key
                );
            case SDLK_PAGEUP:
                return Pixel::IO::makeKeyEvent(
                    Pixel::IO::KeyCode::PageUp,
                    key
                );
            case SDLK_PAGEDOWN:
                return Pixel::IO::makeKeyEvent(
                    Pixel::IO::KeyCode::PageDown,
                    key
                );
            case SDLK_HOME:
                return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::Home, key);
            case SDLK_END:
                return Pixel::IO::makeKeyEvent(Pixel::IO::KeyCode::End, key);
            case SDLK_ESCAPE:
                return Pixel::IO::makeKeyEvent(
                    Pixel::IO::KeyCode::Escape,
                    key
                );
            default:
                break;
        }

        // SDL text input normally covers these, but synthetic key events (and
        // the settings overlay) still need the digit shortcuts.
        if (settingsOpen_) {
            const char digit = digitFromSdlKey(key);

            if (digit != '\0')
                return Pixel::IO::makeTextEvent(std::string(1, digit), key);
        }

        return {};
    }

    static char digitFromSdlKey(SDL_Keycode key) {
        if (key >= SDLK_0 && key <= SDLK_9)
            return static_cast<char>('0' + (key - SDLK_0));
        if (key >= SDLK_KP_0 && key <= SDLK_KP_9)
            return static_cast<char>('0' + (key - SDLK_KP_0));
        return '\0';
    }

    Shell::Session& session() {
        return *session_;
    }

    const Shell::Session& session() const {
        return *session_;
    }

    std::string currentPath() const {
        return session_->directory.working.empty()
            ? "/"
            : session_->directory.working;
    }

    void startInput() {
        // SDL text input is harmless after create(), but calling it before
        // SDL_Init(SDL_INIT_VIDEO) is invalid. Custom/TTY users can therefore
        // call these unconditionally.
        if (SDL_WasInit(SDL_INIT_VIDEO) != 0)
            SDL_StartTextInput();
    }

    void stopInput() {
        if (SDL_WasInit(SDL_INIT_VIDEO) != 0)
            SDL_StopTextInput();
    }

    void insertText(const std::string& text) {
        Pixel::IO::insertText(session_->io.input, text);
    }

    void backspace() {
        Pixel::IO::backspace(session_->io.input);
    }

    void historyBack() {
        session_->historyBack();
    }

    void historyForward() {
        session_->historyForward();
    }

    void submitLine() {
        const bool wasAtBottom = atBottom();
        session_->submit(session_->io.input);

        if (wasAtBottom)
            scrollToBottom();
        else
            clampScroll();
    }

    std::size_t scrollOffset() const {
        return scrollOffset_;
    }

    bool atBottom() const {
        return Pixel::IO::clampScrollOffset(
            scrollOffset_,
            session_->io.output.size(),
            std::max<std::size_t>(1, visibleRows_)
        ) == 0;
    }

    void scrollBack(std::size_t lines = 1) {
        Pixel::IO::scrollBack(scrollOffset_, lines);
        clampScroll();
    }

    void scrollForward(std::size_t lines = 1) {
        Pixel::IO::scrollForward(scrollOffset_, lines);
        clampScroll();
    }

    void scrollPageUp() {
        scrollBack(std::max<std::size_t>(1, visibleRows_));
    }

    void scrollPageDown() {
        scrollForward(std::max<std::size_t>(1, visibleRows_));
    }

    void scrollToBottom() {
        Pixel::IO::scrollToBottom(scrollOffset_);
    }

    void scrollToTop() {
        Pixel::IO::scrollToTop(
            scrollOffset_,
            session_->io.output.size(),
            std::max<std::size_t>(1, visibleRows_)
        );
    }

    void toggleSettings() {
        settingsOpen_ = !settingsOpen_;
    }

    bool settingsVisible() const {
        return settingsOpen_;
    }

    unsigned int fontSize() const {
        return fontSize_;
    }

    unsigned int blinkDuration() const {
        return blinkDuration_;
    }

    const ShellPalette& palette() const {
        return palette_;
    }

    std::uint32_t lineColor(const std::string& value) const {
        return shellLineColor(value, palette_);
    }

    void setFontSize(unsigned int size) {
        fontSize_ = std::max(10u, std::min(32u, size));

        for (auto& text : lines_) {
            if (text)
                text->setSize(fontSize_);
        }

        for (auto& text : chrome_) {
            if (text)
                text->setSize(fontSize_);
        }

        for (ShellUiButton& entry : buttons_)
            entry.widget.button->text.size = fontSize_;
    }

    void setBlinkDuration(unsigned int milliseconds) {
        blinkDuration_ = std::max(80u, milliseconds);
        resetCursorBlink();
    }

    // Even clock-driven blink: on for the first half of the period, off for
    // the second half. Ticks can be late or skipped without changing the
    // rhythm, so the cursor no longer fades or stutters between frames.
    void tick() {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            BlinkClock::now() - blinkStart_
        ).count();

        const auto period = static_cast<unsigned long long>(blinkDuration_);
        const auto phase =
            static_cast<unsigned long long>(elapsed < 0 ? 0 : elapsed) % period;

        cursorShape_.style.color =
            phase < period / 2 ? palette_.semantic.cursorOn : palette_.semantic.cursorOff;
    }

    std::uint32_t cursorColor() const {
        return cursorShape_.style.color;
    }

    template <typename Target>
    void drawTo(Target& target) {
        if (!Pixel::Detail::targetInitialized(target) ||
            Pixel::Detail::targetWidth(target) == 0 ||
            Pixel::Detail::targetHeight(target) == 0)
            return;

        tick(); // keep the cursor colour correct even in a minimal custom loop

        targetWidth_ = static_cast<int>(Pixel::Detail::targetWidth(target));
        targetHeight_ = static_cast<int>(Pixel::Detail::targetHeight(target));

        OBJ::Text& metric = chrome(0);
        int ascender = 0;
        int descender = 0;

        if (!metric.getVerticalMetrics(ascender, descender))
            return;

        const int lineHeight = std::max(1, ascender - descender);
        const int charWidth = std::max(1, shellTextWidth(chrome(1), "M"));

        const int width = targetWidth_;
        const int height = targetHeight_;
        const int headerHeight = lineHeight + 8;
        const int promptHeight = lineHeight + 12;

        if (height < headerHeight + promptHeight + lineHeight)
            return;

        const int outputTop = headerHeight + 6;
        const int promptTop = height - promptHeight;

        shellFillRect(
            target, 0, 0, width, headerHeight, palette_.chrome.headerBackground
        );
        shellFillRect(
            target, 0, promptTop, width, promptHeight, palette_.chrome.promptBackground
        );
        shellFillRect(
            target, 0, headerHeight - 1, width, 1, palette_.chrome.divider
        );
        shellFillRect(
            target, 0, promptTop, width, 1, palette_.chrome.divider
        );
        shellFillRect(
            target, 0, headerHeight, 3, promptTop - headerHeight,
            palette_.chrome.gutter
        );

        const std::string path = currentPath();

        OBJ::Text& title = chrome(2);
        title.geometry.x = margin_;
        title.geometry.y = 4;
        title.content.value = "PIXEL SHELL";
        title.style.color = palette_.chrome.headerText;
        title.draw(target);

        const int titleWidth = shellTextWidth(chrome(1), title.content.value);

        if (scrollOffset_ > 0) {
            OBJ::Text& scrollLabel = chrome(4);
            scrollLabel.content.value = "up " + std::to_string(scrollOffset_);
            scrollLabel.geometry.x = margin_ + titleWidth + 16;
            scrollLabel.geometry.y = 4;
            scrollLabel.style.color = palette_.semantic.symbol;
            scrollLabel.draw(target);
        }

        const int outputPixels = promptTop - outputTop;
        visibleRows_ = std::max<std::size_t>(
            1,
            static_cast<std::size_t>(outputPixels / lineHeight)
        );
        clampScroll();

        const std::size_t capacity =
            static_cast<std::size_t>(std::max(0, outputPixels / lineHeight));
        const std::vector<std::string> output =
            Pixel::IO::visibleLines(
                session_->io.output,
                capacity,
                scrollOffset_
            );

        for (std::size_t i = 0; i < output.size(); ++i) {
            OBJ::Text& text = line(i);
            text.geometry.x = margin_ + 8;
            text.geometry.y = outputTop + static_cast<int>(i) * lineHeight;
            text.content.value = output[i];
            text.style.color = lineColor(output[i]);
            text.draw(target);
        }

        const int promptTextY = promptTop + 6;

        OBJ::Text& promptPath = chrome(5);
        promptPath.content.value = shellEllipsizeLeft(
            chrome(1),
            path,
            std::max(0, width - 2 * margin_ - 150)
        );
        promptPath.geometry.x = margin_;
        promptPath.geometry.y = promptTextY;
        promptPath.style.color = palette_.semantic.cwd;
        promptPath.draw(target);

        int penX = margin_ +
                   shellTextWidth(chrome(1), promptPath.content.value) + 8;

        OBJ::Text& symbol = chrome(6);
        symbol.content.value = session_->state.continuing ? "..." : ">";
        symbol.geometry.x = penX;
        symbol.geometry.y = promptTextY;
        symbol.style.color = palette_.semantic.symbol;
        symbol.draw(target);

        penX += shellTextWidth(chrome(1), symbol.content.value) + 8;

        OBJ::Text& input = chrome(7);
        input.content.value = session_->io.input;
        input.geometry.x = penX;
        input.geometry.y = promptTextY;
        input.style.color = palette_.semantic.input;
        input.draw(target);

        penX += shellTextWidth(chrome(1), input.content.value);

        cursorShape_.bounds.x =
            static_cast<unsigned int>(std::max(0, penX));
        cursorShape_.bounds.y = static_cast<unsigned int>(
            std::max(0, promptTextY + ascender - 3)
        );
        cursorShape_.bounds.width =
            static_cast<unsigned int>(std::max(1, charWidth));
        cursorShape_.bounds.height = 2;
        OBJ::rectangle(target, cursorShape_);

        layoutButtons();

        if (settingsOpen_)
            drawSettings(target);

        drawButtons(target);

        // The shell is a normal attachment host: children follow its draw
        // target and are included in the persistent Bind graph.
        Pixel::Bind::drawChildren(target, *this);
    }

private:
    Shell::Session* session_ = nullptr;
    std::string controlId_;
    int margin_ = 12;
    int targetWidth_ = 0;
    int targetHeight_ = 0;
    std::size_t visibleRows_ = 1;
    std::size_t scrollOffset_ = 0;

    ShellPalette palette_;
    unsigned int fontSize_ = 16;
    unsigned int blinkDuration_ = 560;
    bool settingsOpen_ = false;
    int mouseX_ = -1;
    int mouseY_ = -1;

    OBJ::Shape cursorShape_;
    BlinkClock::time_point blinkStart_ = BlinkClock::now();

    std::vector<std::unique_ptr<OBJ::Text>> lines_;
    std::vector<std::unique_ptr<OBJ::Text>> chrome_;
    std::vector<ShellUiButton> buttons_;
    std::unique_ptr<UI::Button> backdrop_;

    void clampScroll() {
        scrollOffset_ = Pixel::IO::clampScrollOffset(
            scrollOffset_,
            session_->io.output.size(),
            std::max<std::size_t>(1, visibleRows_)
        );
    }

    OBJ::Text& line(std::size_t index) {
        if (index >= lines_.size())
            lines_.resize(index + 1);

        if (!lines_[index]) {
            auto text = std::make_unique<OBJ::Text>(0, 0, "");
            text->setFont(OBJ::FontPreset::JetBrainsMono);
            text->setSize(fontSize_);
            lines_[index] = std::move(text);
        }

        return *lines_[index];
    }

    OBJ::Text& chrome(std::size_t index) {
        if (index >= chrome_.size())
            chrome_.resize(index + 1);

        if (!chrome_[index]) {
            auto text = std::make_unique<OBJ::Text>(0, 0, "");
            text->setFont(OBJ::FontPreset::JetBrainsMono);
            text->setSize(fontSize_);
            chrome_[index] = std::move(text);
        }

        return *chrome_[index];
    }

    void resetCursorBlink() {
        blinkStart_ = BlinkClock::now();
        tick();
    }

    void ensureButtons() {
        if (!buttons_.empty())
            return;

        const std::vector<std::pair<ShellButtonId, std::string>> definitions {
            {ShellButtonId::Settings, "settings"},
            {ShellButtonId::Close, "x"},
            {ShellButtonId::ThemeDark, "Dark"},
            {ShellButtonId::ThemeSunny, "Sunny"},
            {ShellButtonId::ThemeOcean, "Ocean"},
            {ShellButtonId::Font14, "14"},
            {ShellButtonId::Font16, "16"},
            {ShellButtonId::Font18, "18"},
            {ShellButtonId::Font20, "20"},
            {ShellButtonId::BlinkSlow, "Slow"},
            {ShellButtonId::BlinkNormal, "Norm"},
            {ShellButtonId::BlinkFast, "Fast"}
        };

        for (const auto& definition : definitions) {
            auto button = std::make_unique<UI::Button>();

            button->metadata.name = definition.second;
            button->text.text = definition.second;
            button->text.font = OBJ::FontPreset::JetBrainsMono;
            button->text.size = fontSize_;
            button->text.color = palette_.settings.buttonText;
            button->text.center = true;

            button->style.color = palette_.settings.button;
            button->style.hoverColor = palette_.settings.buttonHover;
            button->style.pressedColor =
                shellBlendColor(palette_.settings.buttonHover, palette_.settings.accent, 0.3f);
            button->style.rounded = true;
            button->style.smooth = true;
            button->style.cornerRadius = 6.0f;

            button->action.onClick = [
                this,
                id = definition.first
            ]() {
                applyButton(id);
            };

            buttons_.push_back({{definition.first}, {std::move(button)}});
        }

        // Invisible click catcher: closes the settings overlay when the
        // click lands outside the panel. It is updated but never drawn.
        backdrop_ = std::make_unique<UI::Button>();
        backdrop_->motion.opacity = 0.0f;
        backdrop_->action.onClick = [this]() {
            if (!shellHit(settingsPanelRect(), mouseX_, mouseY_))
                settingsOpen_ = false;
        };
    }

    ShellRect settingsPanelRect() const {
        const int width = std::max(220, std::min(580, targetWidth_ - 40));
        const int height = std::max(200, std::min(340, targetHeight_ - 40));
        return {
            (targetWidth_ - width) / 2,
            (targetHeight_ - height) / 2,
            width,
            height
        };
    }

    void layoutButtons() {
        const ShellRect panel = settingsPanelRect();

        if (backdrop_)
            backdrop_->geometry = {
                0,
                0,
                static_cast<unsigned int>(std::max(0, targetWidth_)),
                static_cast<unsigned int>(std::max(0, targetHeight_))
            };

        for (ShellUiButton& entry : buttons_) {
            UI::Button& button = *entry.widget.button;

            button.state.visible = buttonVisible(entry.identity.id);
            button.text.size = fontSize_;
            button.text.color = palette_.settings.buttonText;
            button.style.color = buttonSelected(entry.identity.id)
                ? shellBlendColor(palette_.settings.button, palette_.settings.accent, 0.28f)
                : palette_.settings.button;
            button.style.hoverColor = palette_.settings.buttonHover;
            button.style.pressedColor =
                shellBlendColor(palette_.settings.buttonHover, palette_.settings.accent, 0.3f);

            ShellRect rect {};

            switch (entry.identity.id) {
                case ShellButtonId::Settings:
                    rect = {
                        targetWidth_ - margin_ - 92,
                        3,
                        92,
                        20
                    };
                    break;
                case ShellButtonId::Close:
                    rect = {
                        panel.geometry.x + panel.geometry.width - 32,
                        panel.geometry.y + 8,
                        24,
                        22
                    };
                    break;
                case ShellButtonId::ThemeDark:
                    rect = {panel.geometry.x + 130, panel.geometry.y + 76, 92, 28};
                    break;
                case ShellButtonId::ThemeSunny:
                    rect = {panel.geometry.x + 232, panel.geometry.y + 76, 92, 28};
                    break;
                case ShellButtonId::ThemeOcean:
                    rect = {panel.geometry.x + 334, panel.geometry.y + 76, 92, 28};
                    break;
                case ShellButtonId::Font14:
                    rect = {panel.geometry.x + 130, panel.geometry.y + 146, 52, 28};
                    break;
                case ShellButtonId::Font16:
                    rect = {panel.geometry.x + 190, panel.geometry.y + 146, 52, 28};
                    break;
                case ShellButtonId::Font18:
                    rect = {panel.geometry.x + 250, panel.geometry.y + 146, 52, 28};
                    break;
                case ShellButtonId::Font20:
                    rect = {panel.geometry.x + 310, panel.geometry.y + 146, 52, 28};
                    break;
                case ShellButtonId::BlinkSlow:
                    rect = {panel.geometry.x + 130, panel.geometry.y + 216, 80, 28};
                    break;
                case ShellButtonId::BlinkNormal:
                    rect = {panel.geometry.x + 220, panel.geometry.y + 216, 80, 28};
                    break;
                case ShellButtonId::BlinkFast:
                    rect = {panel.geometry.x + 310, panel.geometry.y + 216, 80, 28};
                    break;
            }

            button.geometry = {
                rect.geometry.x,
                rect.geometry.y,
                static_cast<unsigned int>(std::max(0, rect.geometry.width)),
                static_cast<unsigned int>(std::max(0, rect.geometry.height))
            };
        }
    }

    bool buttonVisible(ShellButtonId id) const {
        return id == ShellButtonId::Settings ? !settingsOpen_ : settingsOpen_;
    }

    bool buttonSelected(ShellButtonId id) const {
        if (id == ShellButtonId::ThemeDark)
            return palette_.chrome.headerBackground == darkShellPalette().chrome.headerBackground;
        if (id == ShellButtonId::ThemeSunny)
            return palette_.chrome.headerBackground == sunnyShellPalette().chrome.headerBackground;
        if (id == ShellButtonId::ThemeOcean)
            return palette_.chrome.headerBackground == oceanShellPalette().chrome.headerBackground;
        if (id == ShellButtonId::Font14)
            return fontSize_ == 14;
        if (id == ShellButtonId::Font16)
            return fontSize_ == 16;
        if (id == ShellButtonId::Font18)
            return fontSize_ == 18;
        if (id == ShellButtonId::Font20)
            return fontSize_ == 20;
        if (id == ShellButtonId::BlinkSlow)
            return blinkDuration_ == 900;
        if (id == ShellButtonId::BlinkNormal)
            return blinkDuration_ == 560;
        if (id == ShellButtonId::BlinkFast)
            return blinkDuration_ == 280;
        return false;
    }

    template <typename Target>
    void drawButtons(Target& target) {
        for (ShellUiButton& entry : buttons_) {
            UI::Button& button = *entry.widget.button;

            if (!buttonVisible(entry.identity.id))
                continue;

            if constexpr (std::is_same_v<Target, UI::Window>) {
                button.draw(target);
            } else {
                button.drawImpl(target);
            }
        }
    }

    template <typename Target>
    void drawSettings(Target& target) {
        const ShellRect panel = settingsPanelRect();

        shellFillRect(
            target,
            panel.geometry.x,
            panel.geometry.y,
            panel.geometry.width,
            panel.geometry.height,
            palette_.settings.background
        );

        shellFillRect(target, panel.geometry.x, panel.geometry.y, panel.geometry.width, 1, palette_.settings.border);
        shellFillRect(
            target,
            panel.geometry.x,
            panel.geometry.y + panel.geometry.height - 1,
            panel.geometry.width,
            1,
            palette_.settings.border
        );
        shellFillRect(target, panel.geometry.x, panel.geometry.y, 1, panel.geometry.height, palette_.settings.border);
        shellFillRect(
            target,
            panel.geometry.x + panel.geometry.width - 1,
            panel.geometry.y,
            1,
            panel.geometry.height,
            palette_.settings.border
        );

        OBJ::Text& title = chrome(21);
        title.content.value = "SHELL SETTINGS";
        title.geometry.x = panel.geometry.x + 20;
        title.geometry.y = panel.geometry.y + 14;
        title.style.color = palette_.chrome.headerText;
        title.draw(target);

        OBJ::Text& themeLabel = chrome(22);
        themeLabel.content.value = "Theme";
        themeLabel.geometry.x = panel.geometry.x + 30;
        themeLabel.geometry.y = panel.geometry.y + 80;
        themeLabel.style.color = palette_.semantic.cwd;
        themeLabel.draw(target);

        OBJ::Text& fontLabel = chrome(23);
        fontLabel.content.value = "Font size";
        fontLabel.geometry.x = panel.geometry.x + 30;
        fontLabel.geometry.y = panel.geometry.y + 150;
        fontLabel.style.color = palette_.semantic.cwd;
        fontLabel.draw(target);

        OBJ::Text& blinkLabel = chrome(24);
        blinkLabel.content.value = "Cursor";
        blinkLabel.geometry.x = panel.geometry.x + 30;
        blinkLabel.geometry.y = panel.geometry.y + 220;
        blinkLabel.style.color = palette_.semantic.cwd;
        blinkLabel.draw(target);

        OBJ::Text& footer = chrome(25);
        footer.content.value = "Click a value to apply - Esc closes";
        footer.geometry.x = panel.geometry.x + 30;
        footer.geometry.y = panel.geometry.y + panel.geometry.height - 30;
        footer.style.color = palette_.semantic.hint;
        footer.draw(target);

    }

    void handleSettingsDigit(char digit) {
        switch (digit) {
            case '1': applyButton(ShellButtonId::ThemeDark); break;
            case '2': applyButton(ShellButtonId::ThemeSunny); break;
            case '3': applyButton(ShellButtonId::ThemeOcean); break;
            case '4': applyButton(ShellButtonId::Font14); break;
            case '5': applyButton(ShellButtonId::Font16); break;
            case '6': applyButton(ShellButtonId::Font18); break;
            case '7': applyButton(ShellButtonId::Font20); break;
            case '8': applyButton(ShellButtonId::BlinkSlow); break;
            case '9': applyButton(ShellButtonId::BlinkNormal); break;
            case '0': applyButton(ShellButtonId::BlinkFast); break;
            default: break;
        }
    }

    void applyButton(ShellButtonId id) {
        switch (id) {
            case ShellButtonId::Close:
                settingsOpen_ = false;
                break;
            case ShellButtonId::ThemeDark:
                palette_ = darkShellPalette();
                tick();
                break;
            case ShellButtonId::ThemeSunny:
                palette_ = sunnyShellPalette();
                tick();
                break;
            case ShellButtonId::ThemeOcean:
                palette_ = oceanShellPalette();
                tick();
                break;
            case ShellButtonId::Font14:
                setFontSize(14);
                break;
            case ShellButtonId::Font16:
                setFontSize(16);
                break;
            case ShellButtonId::Font18:
                setFontSize(18);
                break;
            case ShellButtonId::Font20:
                setFontSize(20);
                break;
            case ShellButtonId::BlinkSlow:
                setBlinkDuration(900);
                break;
            case ShellButtonId::BlinkNormal:
                setBlinkDuration(560);
                break;
            case ShellButtonId::BlinkFast:
                setBlinkDuration(280);
                break;
            case ShellButtonId::Settings:
                settingsOpen_ = true;
                break;
        }
    }
};

} // namespace Pixel::Shell

namespace Pixel::UI {

// UI-facing alias only. The shell view itself is defined in Pixel::Shell.
using ShellView = Pixel::Shell::ShellView;
using ShellPalette = Pixel::Shell::ShellPalette;
using Pixel::Shell::makeCursorBlinkAnimation;
using Pixel::Shell::shellCursorColor;
using Pixel::Shell::shellPromptColor;
using Pixel::Shell::shellTextColor;

} // namespace Pixel::UI

namespace Pixel {

// Compatibility alias: old code used Pixel::Animation. The canonical path is
// Pixel::UI::Animation (with Animation::Factory). Do not add more short-cuts.
using Animation = UI::Animation;

} // namespace Pixel
