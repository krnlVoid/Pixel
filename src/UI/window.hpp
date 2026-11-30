#pragma once

// include
#include <SDL2/SDL.h>
#include "../../include/help.hpp"
#include "../IO/control.hpp"
#include "../bind.hpp"
#include "../render_scale.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace Pixel::UI {

namespace detail {

// SDL_Init/SDL_Quit are process-global. Reference-count them so closing one
// window never tears the video subsystem down under another window (U02).
inline int& sdlVideoUsers() {
    static int users = 0;
    return users;
}

inline std::mutex& sdlVideoMutex() {
    static std::mutex mutex;
    return mutex;
}

inline bool retainSdlVideo() {
    std::lock_guard<std::mutex> lock(sdlVideoMutex());
    if (sdlVideoUsers() == 0 && SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << SDL_GetError() << '\n';
        return false;
    }
    ++sdlVideoUsers();
    return true;
}

inline void releaseSdlVideo() {
    std::lock_guard<std::mutex> lock(sdlVideoMutex());
    if (sdlVideoUsers() == 0)
        return;
    if (--sdlVideoUsers() == 0)
        SDL_Quit();
}

inline bool parseUnsigned(const std::string& text, unsigned long long& value) {
    if (text.empty())
        return false;

    const char* const first = text.data();
    const char* const last = first + text.size();
    const auto parsed = std::from_chars(first, last, value, 10);
    return parsed.ec == std::errc{} && parsed.ptr == last;
}

// The legacy RGB_* convention stores 0x00RRGGBB; alpha 0 means opaque.
inline std::uint32_t opaqueColor(std::uint32_t color) {
    return (color >> 24) == 0 ? (color | 0xFF000000u) : color;
}

} // namespace detail

struct Animatable {
    virtual ~Animatable() = default;
    virtual void update() = 0;
    virtual bool finished() const { return false; }
};

struct Drawable {
    virtual void draw(class Window& window) = 0;
    virtual void update(class Window&) {}

    struct Config {
        // Opt-in for gentle geometry scaling when the window size changes.
        // Antialiasing flags such as Shape::style.smooth or Button::style.smooth
        // do not imply scaling. Base geometry is never mutated, so running
        // animations keep their own coordinates.
        bool smoothResize = false;
    } config;

    struct State {
        // Retained-mode hint: bump this when drawable state changed outside the
        // window's animation/input paths. Static drawables are only rasterised
        // once until their revision changes.
        std::uint64_t revision = 0;
    } state;

    void invalidate() { ++state.revision; }
    std::uint64_t revision() const { return state.revision; }

    // Optional SDL event hook. The default keeps existing drawables unchanged
    // while allowing interactive objects such as the shell to receive keys.
    virtual void onEvent(const SDL_Event&) {}

    // Called after the window resized its pixel buffer and texture. Override
    // this to rebuild cached layout/geometry for the new dimensions.
    virtual void onWindowResized(Window&, int, int) {}

    // Called by Window's destructor so registered objects can drop their
    // back-pointer before the window goes away (U07).
    virtual void onWindowDestroyed(class Window&) {}

    virtual ~Drawable() = default;
};

struct Window {
    // Raw SDL handles are owned by this object; copying would double-free.
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Legacy default target used by Button::create()/setWindow(). The pointer
    // is cleared by every Window destructor, so it can never go stale (U12).
    struct Active {
        inline static Window* window = nullptr;
    };

    static void setActiveWindow(Window& window) {
        Active::window = &window;
    }

    static bool isActiveWindow(const Window* window) {
        return Active::window == window;
    }

    // Structured API: Window::Lifecycle::... and Window::View::... group the
    // free SDL helpers and the render/resize side of the window.
    struct Lifecycle {
        static bool open(Window&);
        static bool create(Window&);
        static void retainSdlVideo();
        static void releaseSdlVideo();
    };

    struct View {
        static bool setRenderScale(Window&, const Dezimal&);
        static Dezimal renderScale(const Window&);
        static bool resizeTo(Window&, int width, int height);
        static void syncSizeFromWindow(Window&);
        static void render(Window&);
        static int outputWidth(const Window&);
        static int outputHeight(const Window&);
        static std::pair<int, int> outputSize(const Window&);
    };

    struct DirtyRect {
        int minX = 0;
        int minY = 0;
        int maxX = -1;
        int maxY = -1;

        bool empty() const {
            return maxX < minX || maxY < minY;
        }

        void include(int x, int y) {
            if (empty()) {
                minX = maxX = x;
                minY = maxY = y;
                return;
            }

            minX = std::min(minX, x);
            minY = std::min(minY, y);
            maxX = std::max(maxX, x);
            maxY = std::max(maxY, y);
        }

        void include(const DirtyRect& other) {
            if (other.empty())
                return;

            if (empty()) {
                *this = other;
                return;
            }

            minX = std::min(minX, other.minX);
            minY = std::min(minY, other.minY);
            maxX = std::max(maxX, other.maxX);
            maxY = std::max(maxY, other.maxY);
        }

        void includeAll(int w, int h) {
            minX = 0;
            minY = 0;
            maxX = w - 1;
            maxY = h - 1;
        }

        void reset() {
            minX = 0;
            minY = 0;
            maxX = -1;
            maxY = -1;
        }
    };

    // Logical framebuffer and output geometry. width/height describe the
    // internal framebuffer; outputWidth/outputHeight describe the OS window.
    struct Geometry {
        int width = 0;
        int height = 0;
        int baseWidth = 0;
        int baseHeight = 0;
        int outputWidth = 0;
        int outputHeight = 0;
        Dezimal renderScale = 1;

        // 0 = keep authored geometry, 1 = follow the window proportionally.
        double resizeSmoothStrength = 0.35;
    } geometry;

    struct Framebuffer {
        std::uint32_t bgColor = Color::RGBA_BLACK;
        std::vector<std::uint32_t> pixels;
    } framebuffer;

    // Dirty rectangles and the retained-mode revision cache.
    struct Upload {
        DirtyRect drawn;
        DirtyRect newUpload;
        std::vector<DirtyRect> uploads;
        bool needsFullUpload = true;
        bool sceneDirty = true;
        std::uint64_t lastRevision = 0;
        std::uint32_t appliedBgColor = Color::RGBA_BLACK;
    } upload;

    struct Scene {
        std::vector<Drawable*> objects;
        std::vector<std::unique_ptr<Animatable>> animations;
    } scene;

    struct Backend {
        SDL_Window* sdlWindow = nullptr;
        SDL_Renderer* renderer = nullptr;
        SDL_Texture* texture = nullptr;
        int textureWidth = 0;
        int textureHeight = 0;
    } backend;

    struct Identity {
        std::string name = "Pixel";
        std::string controlId;
        unsigned long long frames = 0;
    } identity;

    struct State {
        bool initialized = false;
        bool running = false;
    } state;

    struct Input {
        int mouseX = 0;
        int mouseY = 0;
        bool mouseLeftDown = false;
        bool mousePressed = false;
        bool mouseReleased = false;
    } input;

    struct ResizeScale {
        double x = 1.0;
        double y = 1.0;

        bool active() const { return x != 1.0 || y != 1.0; }

        int positionX(int value) const {
            return static_cast<int>(std::lround(value * x));
        }

        int positionY(int value) const {
            return static_cast<int>(std::lround(value * y));
        }

        unsigned int dimensionX(unsigned int value) const {
            const auto scaled = std::llround(
                static_cast<double>(value) * x
            );
            return static_cast<unsigned int>(std::clamp<long long>(
                scaled, 0, std::numeric_limits<unsigned int>::max()
            ));
        }

        unsigned int dimensionY(unsigned int value) const {
            const auto scaled = std::llround(
                static_cast<double>(value) * y
            );
            return static_cast<unsigned int>(std::clamp<long long>(
                scaled, 0, std::numeric_limits<unsigned int>::max()
            ));
        }

        Dezimal decimalX(const Dezimal& value) const {
            return value * Dezimal(x);
        }

        Dezimal decimalY(const Dezimal& value) const {
            return value * Dezimal(y);
        }
    };

    // Damped scale relative to the construction size. Used only by objects
    // that opted into smooth resizing; no geometry is mutated here.
    ResizeScale resizeScale() const {
        if (geometry.baseWidth <= 0 || geometry.baseHeight <= 0)
            return ResizeScale{1.0, 1.0};

        const double ratioX =
            static_cast<double>(geometry.outputWidth) /
            static_cast<double>(geometry.baseWidth);
        const double ratioY =
            static_cast<double>(geometry.outputHeight) /
            static_cast<double>(geometry.baseHeight);

        const auto damp = [this](double ratio) {
            return std::clamp(
                1.0 + (ratio - 1.0) * geometry.resizeSmoothStrength,
                0.6,
                1.8
            );
        };

        return {damp(ratioX), damp(ratioY)};
    }

    // Supersampling scale as a geometric scale. Built-in drawables combine
    // it with their own smooth-resize scale through effectiveScale().
    ResizeScale renderScaleValue() const {
        const double scale = geometry.renderScale.toDouble();
        return {scale, scale};
    }

    ResizeScale effectiveScale() const {
        return renderScaleValue();
    }

    ResizeScale effectiveScale(const ResizeScale& local) const {
        const double scale = geometry.renderScale.toDouble();
        return {scale * local.x, scale * local.y};
    }

    bool setRenderScale(const Dezimal& value) {
        if (!Detail::validRenderScale(value))
            return false;

        const Dezimal next = Detail::clampRenderScale(value);
        if (next == geometry.renderScale)
            return true;

        geometry.renderScale = next;
        resizeTo(geometry.outputWidth, geometry.outputHeight);
        invalidate();
        return true;
    }

    const Dezimal& renderScale() const { return geometry.renderScale; }

    int outputWidth() const { return geometry.outputWidth; }
    int outputHeight() const { return geometry.outputHeight; }

    // Present the internal framebuffer at output resolution. Useful for
    // tests and CPU-only hosts; SDL presents directly from the texture.
    std::vector<std::uint32_t> resolveToOutput() const {
        const unsigned int outW =
            static_cast<unsigned int>(std::max(0, geometry.outputWidth));
        const unsigned int outH =
            static_cast<unsigned int>(std::max(0, geometry.outputHeight));

        std::vector<std::uint32_t> result(
            static_cast<std::size_t>(outW) * outH,
            detail::opaqueColor(framebuffer.bgColor)
        );

        if (!state.initialized || outW == 0 || outH == 0 ||
            framebuffer.pixels.size() !=
                static_cast<std::size_t>(geometry.width) * geometry.height)
            return result;

        const double scale = geometry.renderScale.toDouble();

        for (unsigned int y = 0; y < outH; ++y) {
            for (unsigned int x = 0; x < outW; ++x) {
                result[
                    static_cast<std::size_t>(y) * outW + x
                ] = Detail::downsamplePixel(
                    framebuffer.pixels.data(),
                    static_cast<unsigned int>(geometry.width),
                    static_cast<unsigned int>(geometry.height),
                    x, y, scale
                );
            }
        }

        return result;
    }

    bool getOutputPixel(
        unsigned int x, unsigned int y, std::uint32_t& color
    ) const {
        if (x >= static_cast<unsigned int>(std::max(0, geometry.outputWidth)) ||
            y >= static_cast<unsigned int>(std::max(0, geometry.outputHeight)))
            return false;

        color = Detail::downsamplePixel(
            framebuffer.pixels.data(),
            static_cast<unsigned int>(geometry.width),
            static_cast<unsigned int>(geometry.height),
            x, y, geometry.renderScale.toDouble()
        );
        return true;
    }

    void invalidate() { upload.sceneDirty = true; }

    void setBgColor(std::uint32_t color) {
        framebuffer.bgColor = color;
        invalidate();
    }

    static int validatedDimension(int value) {
        if (value <= 0)
            throw std::invalid_argument(
                "Pixel::UI::Window requires positive width and height"
            );
        return value;
    }

    static std::size_t pixelCount(int width, int height) {
        const auto rows = static_cast<std::size_t>(height);
        const auto columns = static_cast<std::size_t>(width);
        if (rows > std::numeric_limits<std::size_t>::max() / columns)
            throw std::length_error("Pixel::UI::Window is too large");
        return rows * columns;
    }

    static int textureCapacity(int needed) {
        constexpr int step = 64;
        if (needed > std::numeric_limits<int>::max() - (step - 1))
            return needed;
        return ((needed + step - 1) / step) * step;
    }

    // Rebuilds the CPU buffer and the streaming texture for a new logical
    // size. The texture is only recreated when the old one cannot hold the
    // new frame, so intermediate sizes while dragging stay cheap.
    bool resizeTo(int newWidth, int newHeight) {
        newWidth = validatedDimension(newWidth);
        newHeight = validatedDimension(newHeight);

        const bool outputChanged =
            newWidth != geometry.outputWidth || newHeight != geometry.outputHeight;

        geometry.outputWidth = newWidth;
        geometry.outputHeight = newHeight;

        const int nextWidth =
            Detail::scaledDimension(geometry.outputWidth, geometry.renderScale);
        const int nextHeight =
            Detail::scaledDimension(geometry.outputHeight, geometry.renderScale);

        if (!outputChanged && nextWidth == geometry.width && nextHeight == geometry.height)
            return true;

        geometry.width = nextWidth;
        geometry.height = nextHeight;

        // A changed row stride invalidates all cached rectangles and all
        // pixels of the old layout; start from a clean, fully uploaded frame.
        framebuffer.pixels.assign(pixelCount(geometry.width, geometry.height), detail::opaqueColor(framebuffer.bgColor));
        upload.drawn.reset();
        upload.newUpload.reset();
        upload.uploads.clear();
        upload.needsFullUpload = true;
        upload.appliedBgColor = detail::opaqueColor(framebuffer.bgColor);
        invalidate();

        if (backend.texture && (geometry.width > backend.textureWidth || geometry.height > backend.textureHeight)) {
            SDL_DestroyTexture(backend.texture);
            backend.texture = nullptr;
            backend.textureWidth = 0;
            backend.textureHeight = 0;
        }

        if (backend.renderer && !backend.texture) {
            backend.textureWidth = textureCapacity(geometry.width);
            backend.textureHeight = textureCapacity(geometry.height);
            backend.texture = SDL_CreateTexture(
                backend.renderer,
                SDL_PIXELFORMAT_ARGB8888,
                SDL_TEXTUREACCESS_STREAMING,
                backend.textureWidth,
                backend.textureHeight
            );
            if (backend.texture) {
                SDL_SetTextureScaleMode(backend.texture, SDL_ScaleModeLinear);
            } else {
                backend.textureWidth = 0;
                backend.textureHeight = 0;
            }
        }

        for (auto* object : scene.objects) {
            if (object)
                object->onWindowResized(*this, geometry.outputWidth, geometry.outputHeight);
        }

        Pixel::Control::registry().log(
            identity.controlId + " resized " + std::to_string(geometry.width) + "x" +
            std::to_string(geometry.height)
        );
        return !backend.renderer || backend.texture != nullptr;
    }

    // Adopts the renderer's drawable size (physical pixels, so HiDPI stays
    // crisp) or, without a renderer, the SDL window size.
    void syncSizeFromWindow() {
        if (!backend.sdlWindow)
            return;

        int nextWidth = 0;
        int nextHeight = 0;

        if (backend.renderer &&
            SDL_GetRendererOutputSize(backend.renderer, &nextWidth, &nextHeight) == 0) {
            if (nextWidth > 0 && nextHeight > 0)
                resizeTo(nextWidth, nextHeight);
            return;
        }

        SDL_GetWindowSize(backend.sdlWindow, &nextWidth, &nextHeight);
        if (nextWidth > 0 && nextHeight > 0)
            resizeTo(nextWidth, nextHeight);
    }

    // Programmatic resize: mirrors a control/shell change into the real SDL
    // window and re-calibrates the framebuffer from the renderer afterwards.
    bool setSize(int newWidth, int newHeight) {
        if (newWidth <= 0 || newHeight <= 0)
            return false;

        try {
            if (backend.sdlWindow) {
                SDL_SetWindowSize(backend.sdlWindow, newWidth, newHeight);
                syncSizeFromWindow();
            } else {
                resizeTo(newWidth, newHeight);
            }
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }

    Window(int __ctor_width = 800, int __ctor_height = 600) {
        geometry.width = validatedDimension(__ctor_width);
        geometry.height = validatedDimension(__ctor_height);
        geometry.outputWidth = __ctor_width;
        geometry.outputHeight = __ctor_height;
        geometry.baseWidth = geometry.outputWidth;
        geometry.baseHeight = geometry.outputHeight;

        framebuffer.pixels.assign(
            pixelCount(geometry.width, geometry.height),
            detail::opaqueColor(framebuffer.bgColor)
        );

        DirtyRect full;
        full.includeAll(geometry.width, geometry.height);
        upload.uploads.push_back(full);
        upload.needsFullUpload = true;
        upload.appliedBgColor = detail::opaqueColor(framebuffer.bgColor);
        Active::window = this;

        identity.controlId = Pixel::Control::registry().add("window");
        Pixel::Control::registry().setProcessName(identity.name);

        Pixel::Control::registry().expose(
            identity.controlId, "name",
            [this] { return identity.name; },
            [this](const std::string& value) {
                setName(value);
                return true;
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "width",
            [this] { return std::to_string(this->geometry.width); },
            [this](const std::string& value) {
                unsigned long long parsed = 0;
                if (!detail::parseUnsigned(value, parsed) ||
                    parsed > static_cast<unsigned long long>(
                                 std::numeric_limits<int>::max()))
                    return false;
                return setSize(static_cast<int>(parsed), geometry.outputHeight);
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "outputWidth",
            [this] { return std::to_string(geometry.outputWidth); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "outputHeight",
            [this] { return std::to_string(geometry.outputHeight); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "renderScale",
            [this] { return geometry.renderScale.toString(); },
            [this](const std::string& value) {
                return setRenderScale(Dezimal(value));
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "height",
            [this] { return std::to_string(this->geometry.height); },
            [this](const std::string& value) {
                unsigned long long parsed = 0;
                if (!detail::parseUnsigned(value, parsed) ||
                    parsed > static_cast<unsigned long long>(
                                 std::numeric_limits<int>::max()))
                    return false;
                return setSize(geometry.outputWidth, static_cast<int>(parsed));
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "bgColor",
            [this] { return std::to_string(framebuffer.bgColor); },
            [this](const std::string& value) {
                unsigned long long parsed = 0;
                if (!detail::parseUnsigned(value, parsed) ||
                    parsed > std::numeric_limits<std::uint32_t>::max())
                    return false;

                setBgColor(static_cast<std::uint32_t>(parsed));
                return true;
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "initialized",
            [this] { return std::to_string(state.initialized); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "running",
            [this] { return std::to_string(state.running); },
            [this](const std::string& value) {
                state.running = value == "1" || value == "true";
                return true;
            }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "mouseX", [this] { return std::to_string(input.mouseX); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "mouseY", [this] { return std::to_string(input.mouseY); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "objects",
            [this] { return std::to_string(scene.objects.size()); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "animations",
            [this] { return std::to_string(scene.animations.size()); }
        );
        Pixel::Control::registry().expose(
            identity.controlId, "frames",
            [this] { return std::to_string(identity.frames); }
        );

        Pixel::Control::registry().action(
            identity.controlId, "close",
            [this](const std::vector<std::string>&) {
                close();
                return std::string("closed");
            }
        );
        Pixel::Control::registry().action(
            identity.controlId, "pixel",
            [this](const std::vector<std::string>& args) {
                if (args.size() < 2)
                    return std::string("error: usage pixel <x> <y>");

                unsigned long long x = 0;
                unsigned long long y = 0;

                if (!detail::parseUnsigned(args[0], x) ||
                    !detail::parseUnsigned(args[1], y) ||
                    x > std::numeric_limits<unsigned int>::max() ||
                    y > std::numeric_limits<unsigned int>::max())
                    return std::string("error: invalid pixel coordinates");

                std::uint32_t color = 0;

                if (!getPixel(
                        static_cast<unsigned int>(x),
                        static_cast<unsigned int>(y),
                        color
                    ))
                    return std::string("error: pixel out of range");

                return std::to_string(color);
            }
        );

        Pixel::Control::registry().log(identity.controlId + " created");
    }

    void addAnimation(std::unique_ptr<Animatable> animation) {
        if (animation) {
            scene.animations.push_back(std::move(animation));
            invalidate();
        }
    }

    bool init() {
        if (state.initialized)
            return true;

        if (!detail::retainSdlVideo())
            return false;

        state.initialized = true;
        return true;
    }

    void setName(const std::string& newName) {
        identity.name = newName;
        Pixel::Control::registry().setProcessName(identity.name);

        if (backend.sdlWindow)
            SDL_SetWindowTitle(backend.sdlWindow, identity.name.c_str());
    }

    // Destroys every handle that was created, including partially created
    // ones. Safe to call at any time.
    void destroySdlHandles() {
        if (backend.texture) SDL_DestroyTexture(backend.texture);
        if (backend.renderer) SDL_DestroyRenderer(backend.renderer);
        if (backend.sdlWindow) SDL_DestroyWindow(backend.sdlWindow);

        backend.texture = nullptr;
        backend.textureWidth = 0;
        backend.textureHeight = 0;
        backend.renderer = nullptr;
        backend.sdlWindow = nullptr;
        state.running = false;

        // A newly created backend.texture has undefined contents.
        upload.needsFullUpload = true;
    }

    bool create() {
        // Already fully created: do not leak a second set of handles.
        if (backend.sdlWindow && backend.renderer && backend.texture) {
            state.running = true;
            return true;
        }

        // A previous attempt may have left a window/backend.renderer behind.
        destroySdlHandles();

        if (!state.initialized && !init())
            return false;

        // Resizable: update() re-calibrates the pixel buffer, backend.texture and
        // dirty rectangles whenever the window changes size (U06).
        backend.sdlWindow = SDL_CreateWindow(
            identity.name.c_str(),
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            geometry.outputWidth,
            geometry.outputHeight,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
        );

        if (!backend.sdlWindow) {
            destroySdlHandles();
            return false;
        }

        backend.renderer = SDL_CreateRenderer(
            backend.sdlWindow, -1, SDL_RENDERER_ACCELERATED
        );

        // Software rendering is slower but keeps the window usable on
        // machines without GPU support.
        if (!backend.renderer)
            backend.renderer = SDL_CreateRenderer(
                backend.sdlWindow, -1, SDL_RENDERER_SOFTWARE
            );

        if (!backend.renderer) {
            destroySdlHandles();
            return false;
        }

        backend.textureWidth = geometry.width;
        backend.textureHeight = geometry.height;
        backend.texture = SDL_CreateTexture(
            backend.renderer,
            SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,
            backend.textureWidth,
            backend.textureHeight
        );

        if (!backend.texture) {
            destroySdlHandles();
            return false;
        }
        SDL_SetTextureScaleMode(backend.texture, SDL_ScaleModeLinear);

        // On HiDPI displays the backend.renderer output can be larger than the window
        // in screen coordinates. Matching it keeps one buffer pixel mapped to
        // one output pixel instead of letting SDL stretch (and blur) the copy.
        syncSizeFromWindow();

        // If render() ran before create(), its dirty rectangles were only
        // CPU-side. The fresh backend.texture needs the complete frame (U05).
        if (upload.needsFullUpload) {
            DirtyRect full;
            full.includeAll(geometry.width, geometry.height);
            upload.uploads.push_back(full);
        }

        state.running = true;
        Pixel::Control::registry().log(
            identity.controlId + " created " + std::to_string(geometry.outputWidth) + "x" +
            std::to_string(geometry.outputHeight)
        );
        return true;
    }

    bool addObject(Drawable* object) {
        if (!object)
            return false;

        if (std::find(scene.objects.begin(), scene.objects.end(), object) != scene.objects.end())
            return true;

        scene.objects.push_back(object);
        invalidate();
        return true;
    }

    bool removeObject(Drawable* object) {
        const auto found =
            std::find(scene.objects.begin(), scene.objects.end(), object);

        if (found == scene.objects.end())
            return false;

        scene.objects.erase(found);
        invalidate();
        return true;
    }

    bool setPixel(unsigned int x, unsigned int y, std::uint32_t color) {
        // CPU-only callers often mark the window initialized without an SDL
        // context. If the framebuffer itself is valid, keep drawing there.
        const bool framebufferReady =
            geometry.width > 0 && geometry.height > 0 &&
            framebuffer.pixels.size() >=
                static_cast<std::size_t>(geometry.width) * geometry.height;

        if (!state.initialized && !framebufferReady)
            return false;

        if (x >= static_cast<unsigned int>(geometry.width) ||
            y >= static_cast<unsigned int>(geometry.height))
            return true;

        if (framebuffer.pixels.size() <
            static_cast<std::size_t>(y) * geometry.width + x + 1)
            return false;

        // Legacy RGB_ colors are 0x00RRGGBB: alpha 0 means opaque, not
        // fully transparent.
        color = detail::opaqueColor(color);

        const std::size_t index =
            static_cast<std::size_t>(y) * geometry.width + x;

        if (framebuffer.pixels[index] == color)
            return true;

        framebuffer.pixels[index] = color;
        invalidate();

        const int px = static_cast<int>(x);
        const int py = static_cast<int>(y);

        upload.drawn.include(px, py);
        upload.newUpload.include(px, py);
        return true;
    }

    bool getPixel(unsigned int x, unsigned int y, std::uint32_t& color) const {
        const bool framebufferReady =
            geometry.width > 0 && geometry.height > 0 &&
            framebuffer.pixels.size() >=
                static_cast<std::size_t>(geometry.width) * geometry.height;

        if (!state.initialized && !framebufferReady)
            return false;

        if (x >= static_cast<unsigned int>(geometry.width) ||
            y >= static_cast<unsigned int>(geometry.height))
            return false;

        if (framebuffer.pixels.size() <=
            static_cast<std::size_t>(y) * geometry.width + x)
            return false;

        color = framebuffer.pixels[static_cast<std::size_t>(y) * geometry.width + x];
        return true;
    }

    // Erases the previous frame's drawing before the next draw() pass.
    // The erased region is merged into toUpload_ so the backend.texture is updated
    // there too; upload.drawn itself is reset only after it has been cleared.
    void clear() {
        const std::uint32_t effectiveBg = detail::opaqueColor(framebuffer.bgColor);

        if (effectiveBg != upload.appliedBgColor) {
            std::fill(framebuffer.pixels.begin(), framebuffer.pixels.end(), effectiveBg);

            DirtyRect full;
            full.includeAll(geometry.width, geometry.height);
            upload.uploads.push_back(full);

            upload.drawn.reset();
            upload.newUpload.reset();
            upload.appliedBgColor = effectiveBg;
            invalidate();
            return;
        }

        if (upload.drawn.empty())
            return;

        for (int y = upload.drawn.minY; y <= upload.drawn.maxY; ++y) {
            const std::size_t row =
                static_cast<std::size_t>(y) * geometry.width;

            auto first = framebuffer.pixels.begin() + static_cast<std::ptrdiff_t>(
                row + static_cast<std::size_t>(upload.drawn.minX)
            );
            auto last = framebuffer.pixels.begin() + static_cast<std::ptrdiff_t>(
                row + static_cast<std::size_t>(upload.drawn.maxX) + 1
            );

            std::fill(first, last, effectiveBg);
        }

        upload.uploads.push_back(upload.drawn);
        upload.drawn.reset();
    }

    // Mouse positions arrive in window coordinates but must address the
    // pixel buffer. Scale by the buffer/window ratio so hit-testing stays
    // correct at any window size and on HiDPI displays (U06).
    void setMousePosition(int x, int y) {
        if (backend.sdlWindow) {
            int windowWidth = 0;
            int windowHeight = 0;
            SDL_GetWindowSize(backend.sdlWindow, &windowWidth, &windowHeight);

            if (windowWidth > 0 && windowHeight > 0) {
                const auto scaledX =
                    static_cast<long long>(x) * geometry.width / windowWidth;
                const auto scaledY =
                    static_cast<long long>(y) * geometry.height / windowHeight;

                input.mouseX = static_cast<int>(std::clamp(
                    scaledX, 0LL, static_cast<long long>(geometry.width - 1)
                ));
                input.mouseY = static_cast<int>(std::clamp(
                    scaledY, 0LL, static_cast<long long>(geometry.height - 1)
                ));
                return;
            }
        }

        const int mappedX =
            geometry.outputWidth > 0 ? x * geometry.width / geometry.outputWidth : x;
        const int mappedY =
            geometry.outputHeight > 0 ? y * geometry.height / geometry.outputHeight : y;

        input.mouseX = std::clamp(mappedX, 0, geometry.width - 1);
        input.mouseY = std::clamp(mappedY, 0, geometry.height - 1);
    }

    void update() {
        SDL_Event event;
        input.mousePressed = false;
        input.mouseReleased = false;

        syncSizeFromWindow();

        bool anyEvent = false;

        while (SDL_PollEvent(&event)) {
            anyEvent = true;
            if (event.type == SDL_WINDOWEVENT &&
                (event.window.event == SDL_WINDOWEVENT_RESIZED ||
                 event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
                // Recalibrate first, so scene.objects see the new dimensions in
                // onEvent() instead of the previous frame's size.
                syncSizeFromWindow();
            }

            for (auto* object : scene.objects) {
                if (object)
                    object->onEvent(event);
            }

            if (event.type == SDL_QUIT)
                state.running = false;

            if (event.type == SDL_MOUSEMOTION) {
                setMousePosition(event.motion.x, event.motion.y);
            } else if (event.type == SDL_MOUSEBUTTONDOWN &&
                    event.button.button == SDL_BUTTON_LEFT) {
                setMousePosition(event.button.x, event.button.y);
                input.mouseLeftDown = true;
                input.mousePressed = true;
            } else if (event.type == SDL_MOUSEBUTTONUP &&
                    event.button.button == SDL_BUTTON_LEFT) {
                setMousePosition(event.button.x, event.button.y);
                input.mouseLeftDown = false;
                input.mouseReleased = true;
            }
        }

        int stateX = 0;
        int stateY = 0;
        const Uint32 mouseState = SDL_GetMouseState(&stateX, &stateY);
        setMousePosition(stateX, stateY);
        input.mouseLeftDown = (mouseState & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;

        for (auto* object : scene.objects) {
            if (object)
                object->update(*this);
        }

        const bool animating = !scene.animations.empty();

        for (auto& animation : scene.animations) {
            if (animation)
                animation->update();
        }

        if (anyEvent || animating)
            invalidate();

        scene.animations.erase(
            std::remove_if(
                scene.animations.begin(),
                scene.animations.end(),
                [](const std::unique_ptr<Animatable>& animation) {
                    return !animation || animation->finished();
                }
            ),
            scene.animations.end()
        );

        // Hosts have their final geometry for this frame. Propagate it into
        // attached children before hit-testing/rendering sees them.
        Pixel::Bind::sync();
    }

    void render() {
        const auto present = [this] {
            if (!backend.renderer || !backend.texture)
                return;

            SDL_RenderClear(backend.renderer);

            // Internal framebuffer -> current output size. Linear backend.texture
            // filtering turns a 2x/4x render into high-quality downsampling.
            const SDL_Rect source { 0, 0, geometry.width, geometry.height };
            const SDL_Rect target {
                0, 0, geometry.outputWidth, geometry.outputHeight
            };

            if (SDL_RenderCopy(backend.renderer, backend.texture, &source, &target) == 0) {
                SDL_RenderPresent(backend.renderer);
                ++identity.frames;
            }
        };

        // Attachment sync changes child geometry outside animations and input;
        // include its revision so a static scene is rasterised again after a
        // bind graph change (N03).
        std::uint64_t revision = Pixel::Bind::geometryRevision();
        for (const auto* object : scene.objects)
            if (object)
                revision += object->revision();

        // Retained mode: an unchanged static scene is only rasterised once.
        // Without a backend.texture the CPU buffer is already current; upload.needsFullUpload
        // is kept set solely so create() can upload it later.
        const bool uploadPending = backend.texture != nullptr && upload.needsFullUpload;
        if (!upload.sceneDirty && revision == upload.lastRevision &&
            !uploadPending && upload.uploads.empty() && upload.newUpload.empty() &&
            upload.appliedBgColor == detail::opaqueColor(framebuffer.bgColor)) {
            present();
            return;
        }

        clear();
        Pixel::Bind::prune();

        // Refresh attachments from authored bounds before any draw-time scale
        // guard mutates host geometry. drawChildren() skips its own sync while
        // a scale is active so children are not scaled twice.
        Pixel::Bind::sync();

        for (auto* object : scene.objects) {
            if (!object)
                continue;

            // Attached scene.objects are drawn by their parent inside the parent's
            // transform, so the root pass must skip them.
            if (Pixel::Bind::hasParent(
                    dynamic_cast<const void*>(object)))
                continue;

            object->draw(*this);
        }

        if (!upload.newUpload.empty())
            upload.uploads.push_back(upload.newUpload);

        if (backend.texture) {
            if (upload.needsFullUpload) {
                // One full upload supersedes every accumulated rectangle.
                DirtyRect full;
                full.includeAll(geometry.width, geometry.height);

                const SDL_Rect rect {
                    full.minX,
                    full.minY,
                    full.maxX - full.minX + 1,
                    full.maxY - full.minY + 1
                };

                SDL_UpdateTexture(
                    backend.texture,
                    &rect,
                    framebuffer.pixels.data(),
                    static_cast<int>(geometry.width * sizeof(std::uint32_t))
                );
                upload.needsFullUpload = false;
            } else {
                for (const DirtyRect& dirty : upload.uploads) {
                    if (dirty.empty())
                        continue;

                    const SDL_Rect rect {
                        dirty.minX,
                        dirty.minY,
                        dirty.maxX - dirty.minX + 1,
                        dirty.maxY - dirty.minY + 1
                    };

                    SDL_UpdateTexture(
                        backend.texture,
                        &rect,
                        framebuffer.pixels.data()
                            + static_cast<std::size_t>(dirty.minY) * geometry.width
                            + static_cast<std::size_t>(dirty.minX),
                        static_cast<int>(geometry.width * sizeof(std::uint32_t))
                    );
                }
            }
        }

        // CPU-only rendering must not accumulate rectangles forever; create()
        // will schedule the full upload once a backend.texture exists (U05).
        upload.uploads.clear();
        upload.newUpload.reset();

        upload.sceneDirty = false;
        upload.lastRevision = revision;

        present();
    }

    void close() {
        state.running = false;

        // Animations may point to scene.objects that are destroyed before
        // the window, so release them first.
        scene.animations.clear();

        destroySdlHandles();

        if (state.initialized) {
            detail::releaseSdlVideo();
            state.initialized = false;
        }
    }

    ~Window() {
        // Objects may outlive the window. Tell them before dropping the
        // registry so their destructors cannot dereference this Window.
        for (auto* object : scene.objects) {
            if (object)
                object->onWindowDestroyed(*this);
        }
        scene.objects.clear();

        if (Window::isActiveWindow(this))
            Active::window = nullptr;

        Pixel::Control::registry().log(identity.controlId + " destroyed");
        Pixel::Control::registry().remove(identity.controlId);
        close();
    }
};

// Used by drawables' move constructors/assignments to keep the window's
// registry pointing at the live object (U07).
inline void transferRegistration(
    Window*& sourceWindow,
    Drawable* source,
    Drawable* destination
) {
    Window* const window = sourceWindow;
    if (window) {
        window->removeObject(source);
        window->addObject(destination);
    }
    sourceWindow = nullptr;
}

} // namespace Pixel::UI
