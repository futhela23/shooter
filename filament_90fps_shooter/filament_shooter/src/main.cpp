#include "game.hpp"

#include <filament/Engine.h>
#include <filament/Renderer.h>
#include <filament/SwapChain.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include <chrono>
#include <cstdio>
#include <thread>

namespace {

void* getNativeWindowHandle(SDL_Window* window) {
    SDL_SysWMinfo wmi;
    SDL_VERSION(&wmi.version);
    if (!SDL_GetWindowWMInfo(window, &wmi)) {
        return nullptr;
    }
#if defined(__linux__)
    if (wmi.subsystem == SDL_SYSWM_X11) {
        return reinterpret_cast<void*>(wmi.info.x11.window);
    }
#elif defined(__APPLE__)
    if (wmi.subsystem == SDL_SYSWM_COCOA) {
        return wmi.info.cocoa.window;
    }
#elif defined(_WIN32)
    if (wmi.subsystem == SDL_SYSWM_WINDOWS) {
        return wmi.info.win.window;
    }
#endif
    return nullptr;
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    uint32_t width = 1280;
    uint32_t height = 720;

    SDL_Window* window = SDL_CreateWindow(
        "Filament 90 FPS Arena Shooter",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        static_cast<int>(width), static_cast<int>(height),
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);

    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_SetRelativeMouseMode(SDL_TRUE);

    void* nativeWindow = getNativeWindowHandle(window);
    if (!nativeWindow) {
        std::fprintf(stderr, "Failed to get native window handle from SDL2\n");
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Create Filament Engine (Vulkan preferred for low-overhead 90 FPS; falls back to OpenGL)
    filament::Engine* engine = filament::Engine::create(filament::Engine::Backend::VULKAN);
    if (!engine) {
        engine = filament::Engine::create(filament::Engine::Backend::OPENGL);
    }
    if (!engine) {
        std::fprintf(stderr, "Failed to create Filament Engine\n");
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    filament::SwapChain* swapChain = engine->createSwapChain(nativeWindow);
    filament::Renderer* renderer = engine->createRenderer();

    // Inform Filament of 90 Hz target display rate
    filament::Renderer::DisplayInfo displayInfo;
    displayInfo.refreshRate = 90.0f;
    renderer->setDisplayInfo(displayInfo);

    {
        shooter::Game game(*engine, width, height);

        using clock = std::chrono::steady_clock;
        constexpr auto targetFrameDuration =
            std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0 / shooter::Game::TARGET_FPS));

        auto nextFrameTime = clock::now();
        auto lastFpsTime = clock::now();
        int frameCounter = 0;

        bool running = true;
        while (running) {
            shooter::InputState input{};
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) {
                    running = false;
                } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) {
                    running = false;
                } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_r && game.isGameOver()) {
                    game.reset();
                } else if (ev.type == SDL_MOUSEMOTION) {
                    input.mouseDeltaX += static_cast<float>(ev.motion.xrel);
                    input.mouseDeltaY += static_cast<float>(ev.motion.yrel);
                } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                    width = static_cast<uint32_t>(ev.window.data1);
                    height = static_cast<uint32_t>(ev.window.data2);
                    game.resize(width, height);
                }
            }

            const Uint8* keys = SDL_GetKeyboardState(nullptr);
            input.forward  = keys[SDL_SCANCODE_W] != 0;
            input.backward = keys[SDL_SCANCODE_S] != 0;
            input.left     = keys[SDL_SCANCODE_A] != 0;
            input.right    = keys[SDL_SCANCODE_D] != 0;
            input.jump     = keys[SDL_SCANCODE_SPACE] != 0;

            int mouseX = 0, mouseY = 0;
            const Uint32 buttons = SDL_GetMouseState(&mouseX, &mouseY);
            input.fire = (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;

            // Fixed 90 Hz simulation step (11.111 ms)
            game.step(input, shooter::Game::FIXED_DT);

            if (renderer->beginFrame(swapChain)) {
                game.render(*renderer);
                renderer->endFrame();
            }

            ++frameCounter;
            auto now = clock::now();
            if (now - lastFpsTime >= std::chrono::seconds(1)) {
                double fps = static_cast<double>(frameCounter) /
                             std::chrono::duration<double>(now - lastFpsTime).count();
                char title[128];
                if (game.isGameOver()) {
                    std::snprintf(title, sizeof(title),
                                  "GAME OVER | Score: %d | Wave: %d | Press R to Restart (%.1f FPS)",
                                  game.score(), game.wave(), fps);
                } else {
                    std::snprintf(title, sizeof(title),
                                  "Filament Shooter | %.1f FPS | HP: %d | Wave: %d | Score: %d",
                                  fps, game.playerHp(), game.wave(), game.score());
                }
                SDL_SetWindowTitle(window, title);
                frameCounter = 0;
                lastFpsTime = now;
            }

            // Hybrid sleep + spin-wait frame pacer for precise 90 FPS (11.111 ms)
            nextFrameTime += targetFrameDuration;
            auto remaining = nextFrameTime - clock::now();
            if (remaining > std::chrono::milliseconds(2)) {
                std::this_thread::sleep_for(remaining - std::chrono::milliseconds(1));
            }
            while (clock::now() < nextFrameTime) {
                std::this_thread::yield();
            }
            // Prevent spiral of death if window was dragged/paused
            if (clock::now() - nextFrameTime > std::chrono::milliseconds(50)) {
                nextFrameTime = clock::now();
            }
        }
    }

    engine->destroy(renderer);
    engine->destroy(swapChain);
    filament::Engine::destroy(&engine);

    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
