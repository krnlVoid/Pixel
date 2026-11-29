#pragma once

// include
#include <SDL2/SDL.h>
#include "../../include/help.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Pixel::UI {

struct Animatable {
    virtual ~Animatable() = default;
    virtual void update() = 0;
    virtual bool finished() const { return false; }
};

struct Drawable {
    virtual void draw(class Window& window) = 0;
    virtual void update(class Window&) {}

    // Optional SDL event hook. The default keeps existing drawables unchanged
    // while allowing interactive objects such as the shell to receive keys.
    virtual void onEvent(const SDL_Event&) {}
    virtual ~Drawable() = default;
};

struct Window {
    const int width;
    const int height;

    std::uint32_t bgColor = Color::RGBA_BLACK; // or 0xFF202020

    std::vector<std::uint32_t> pixels;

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

    // drawn_ covers the pixels written by the last draw() pass. It must
    // survive until the next clear(), otherwise moving objects leave a trail.
    // uploads_ keeps the erased old area and the new drawing as separate
    // rectangles so the area between two positions is never re-uploaded.
    DirtyRect drawn_;
    DirtyRect newUpload_;
    std::vector<DirtyRect> uploads_;

    std::uint32_t appliedBgColor_ = bgColor;

    SDL_Window* sdlWindow = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;

    std::string name = "Pixel";

    bool initialized = false;
    bool running = false;

    int mouseX = 0;
    int mouseY = 0;
    bool mouseLeftDown = false;
    bool mousePressed = false;
    bool mouseReleased = false;

    std::vector<Drawable*> objects;

    Window(int width = 800, int height = 600)
        : width(width),
          height(height),
          pixels(static_cast<std::size_t>(width) * height, bgColor)
    {
        // The streaming texture starts out undefined, so the first frame
        // must upload the whole buffer.
        DirtyRect full;
        full.includeAll(this->width, this->height);
        uploads_.push_back(full);
        appliedBgColor_ = bgColor;
    }

    std::vector<std::unique_ptr<Animatable>> animations;

    void addAnimation(std::unique_ptr<Animatable> animation) {
        if (animation)
            animations.push_back(std::move(animation));
    }

    bool init() {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << SDL_GetError() << '\n';
            return false;
        }

        initialized = true;
        return true;
    }

    void setName(const std::string& newName) {
        name = newName;

        if (sdlWindow)
            SDL_SetWindowTitle(sdlWindow, name.c_str());
    }

    bool create() {
        if (!initialized && !init())
            return false;

        sdlWindow = SDL_CreateWindow(
            name.c_str(),
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            width,
            height,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
        );

        if (!sdlWindow)
            return false;

        renderer = SDL_CreateRenderer(
            sdlWindow, -1, SDL_RENDERER_ACCELERATED
        );

        if (!renderer)
            return false;

        texture = SDL_CreateTexture(
            renderer,
            SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,
            width,
            height
        );

        if (!texture)
            return false;

        running = true;
        return true;
    }

    bool addObject(Drawable* object) {
        if (!object)
            return false;

        if (std::find(objects.begin(), objects.end(), object) != objects.end())
            return true;

        objects.push_back(object);
        return true;
    }

    bool removeObject(Drawable* object) {
        const auto found =
            std::find(objects.begin(), objects.end(), object);

        if (found == objects.end())
            return false;

        objects.erase(found);
        return true;
    }

    bool setPixel(unsigned int x, unsigned int y, std::uint32_t color) {
        if (!initialized)
            return false;

        if (x >= static_cast<unsigned int>(width) ||
            y >= static_cast<unsigned int>(height))
            return true;

        const std::size_t index =
            static_cast<std::size_t>(y) * width + x;

        if (pixels[index] == color)
            return true;

        pixels[index] = color;

        const int px = static_cast<int>(x);
        const int py = static_cast<int>(y);

        drawn_.include(px, py);
        newUpload_.include(px, py);
        return true;
    }

    bool getPixel(unsigned int x, unsigned int y, std::uint32_t& color) const {
        if (!initialized)
            return false;

        if (x >= static_cast<unsigned int>(width) ||
            y >= static_cast<unsigned int>(height))
            return false;

        color = pixels[static_cast<std::size_t>(y) * width + x];
        return true;
    }

    // Erases the previous frame's drawing before the next draw() pass.
    // The erased region is merged into toUpload_ so the texture is updated
    // there too; drawn_ itself is reset only after it has been cleared.
    void clear() {
        if (bgColor != appliedBgColor_) {
            std::fill(pixels.begin(), pixels.end(), bgColor);

            DirtyRect full;
            full.includeAll(width, height);
            uploads_.push_back(full);

            drawn_.reset();
            newUpload_.reset();
            appliedBgColor_ = bgColor;
            return;
        }

        if (drawn_.empty())
            return;

        for (int y = drawn_.minY; y <= drawn_.maxY; ++y) {
            const std::size_t row =
                static_cast<std::size_t>(y) * width;

            auto first = pixels.begin() + static_cast<std::ptrdiff_t>(
                row + static_cast<std::size_t>(drawn_.minX)
            );
            auto last = pixels.begin() + static_cast<std::ptrdiff_t>(
                row + static_cast<std::size_t>(drawn_.maxX) + 1
            );

            std::fill(first, last, bgColor);
        }

        uploads_.push_back(drawn_);
        drawn_.reset();
    }

    void update() {
        SDL_Event event;
        mousePressed = false;
        mouseReleased = false;

        while (SDL_PollEvent(&event)) {
            for (auto* object : objects) {
                if (object)
                    object->onEvent(event);
            }

            if (event.type == SDL_QUIT)
                running = false;

            if (event.type == SDL_MOUSEMOTION) {
                mouseX = event.motion.x;
                mouseY = event.motion.y;
            } else if (event.type == SDL_MOUSEBUTTONDOWN &&
                    event.button.button == SDL_BUTTON_LEFT) {
                mouseX = event.button.x;
                mouseY = event.button.y;
                mouseLeftDown = true;
                mousePressed = true;
            } else if (event.type == SDL_MOUSEBUTTONUP &&
                    event.button.button == SDL_BUTTON_LEFT) {
                mouseX = event.button.x;
                mouseY = event.button.y;
                mouseLeftDown = false;
                mouseReleased = true;
            }
        }

        const Uint32 mouseState = SDL_GetMouseState(&mouseX, &mouseY);
        mouseLeftDown = (mouseState & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;

        for (auto* object : objects)
            object->update(*this);

        for (auto& animation : animations) {
            if (animation)
                animation->update();
        }

        animations.erase(
            std::remove_if(
                animations.begin(),
                animations.end(),
                [](const std::unique_ptr<Animatable>& animation) {
                    return !animation || animation->finished();
                }
            ),
            animations.end()
        );
    }

    void render() {
        clear();

        for (auto* object : objects)
            object->draw(*this);

        if (!newUpload_.empty())
            uploads_.push_back(newUpload_);

        if (texture) {
            for (const DirtyRect& dirty : uploads_) {
                if (dirty.empty())
                    continue;

                const SDL_Rect rect {
                    dirty.minX,
                    dirty.minY,
                    dirty.maxX - dirty.minX + 1,
                    dirty.maxY - dirty.minY + 1
                };

                SDL_UpdateTexture(
                    texture,
                    &rect,
                    pixels.data()
                        + static_cast<std::size_t>(dirty.minY) * width
                        + static_cast<std::size_t>(dirty.minX),
                    static_cast<int>(width * sizeof(std::uint32_t))
                );
            }
        }

        uploads_.clear();
        newUpload_.reset();

        if (renderer) {
            SDL_RenderClear(renderer);
            SDL_RenderCopy(renderer, texture, nullptr, nullptr);
            SDL_RenderPresent(renderer);
        }
    }

    void close() {
        running = false;

        // Animations may point to objects that are destroyed before
        // the window, so release them first.
        animations.clear();

        if (texture) SDL_DestroyTexture(texture);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (sdlWindow) SDL_DestroyWindow(sdlWindow);

        texture = nullptr;
        renderer = nullptr;
        sdlWindow = nullptr;

        if (initialized) {
            SDL_Quit();
            initialized = false;
        }
    }

    ~Window() {
        close();
    }
};

} // namespace Pixel::UI
