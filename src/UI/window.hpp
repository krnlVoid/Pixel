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
    virtual ~Drawable() = default;
};

struct Window {
    const int width;
    const int height;

    std::uint32_t bgColor = 0xFF202020;

    std::vector<std::uint32_t> pixels;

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

    bool setPixel(unsigned int x, unsigned int y, std::uint32_t color) {
        if (!initialized)
            return false;

        if (x >= static_cast<unsigned int>(width) ||
            y >= static_cast<unsigned int>(height))
            return true;

        pixels[static_cast<std::size_t>(y) * width + x] = color;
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

    void clear() {
        std::fill(pixels.begin(), pixels.end(), bgColor);
    }

    void update() {
        SDL_Event event;
        mousePressed = false;
        mouseReleased = false;

        while (SDL_PollEvent(&event)) {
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

        SDL_UpdateTexture(
            texture, nullptr,
            pixels.data(),
            width * sizeof(std::uint32_t)
        );

        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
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
