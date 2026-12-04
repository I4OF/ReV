#pragma once
// Thor native pause overlay. The game is paused by its own START/frontend path, not thread stops.
#include <cstdint>
#include <memory>

namespace rex::input { class InputDriver; }
namespace gtav::native::thor_pause {
std::unique_ptr<rex::input::InputDriver> CreateDriver();
void Toggle();
void Tick();
bool BlocksGameInput();
const char* StatusText();
// SDL button indices. Returns true if the overlay consumes the event.
bool GamepadButton(uint32_t device, int button, bool down);
void GamepadRemoved(uint32_t device);
void ResetControllerInput();
void Shutdown();
}  // namespace gtav::native::thor_pause
