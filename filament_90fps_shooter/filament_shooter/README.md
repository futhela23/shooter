# Filament 90 FPS Arena Shooter (C++20)

A lightweight, zero-asset-dependency 3D first-person arena shooter written in C++20 using **Google Filament** and **SDL2**, engineered to run at a locked **90 FPS** (`11.111 ms` frame budget).

## Controls
- **W / A / S / D**: Move
- **Mouse**: Look / Aim
- **Left Click (hold)**: Rapid-fire plasma bolts
- **Space**: Jump
- **R**: Restart after Game Over
- **Esc**: Quit

## Architecture Highlights for 90 FPS
- **Zero mid-frame allocations**: Projectiles (64), enemies (32), and explosion particles (128) are pre-allocated entity pools using a single shared `VertexBuffer` / `IndexBuffer`.
- **Hybrid 90 Hz frame pacer**: Combines `std::this_thread::sleep_for` with a sub-millisecond `std::this_thread::yield()` spin-wait on `std::chrono::steady_clock` to hit `11.111 ms` per frame.
- **Vulkan-first backend**: Initializes `Engine::Backend::VULKAN` (falling back to OpenGL) with `Renderer::DisplayInfo::refreshRate = 90.0f` and FXAA.

## Prerequisites
1. **Google Filament SDK** (prebuilt release from [github.com/google/filament/releases](https://github.com/google/filament/releases))
2. **SDL2** development libraries (`libsdl2-dev` on Ubuntu/Debian, `brew install sdl2` on macOS, or vcpkg on Windows)
3. **CMake 3.20+** and a **C++20** compiler

## Build & Run (Linux / macOS)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DFILAMENT_DIR=/path/to/filament-sdk
cmake --build build -j
./build/filament_shooter
```
