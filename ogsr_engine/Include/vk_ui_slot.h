#pragma once

// Portable UI frame-slot serial claim predicate.

#include <cstdint>
#include <optional>

namespace vk_ui_slot
{
// Checks whether the next presenter serial belongs to this UI slot. The presenter has already waited for the slot fence. An unused slot accepts any first serial if the ring exists. Later serials must advance by whole rotations because world frames can skip UI. Reject repeats, backwards steps and wraparound before subtracting.
inline constexpr bool canClaimSlot(std::optional<uint64_t> lastSerial, uint64_t nextSerial, uint32_t slotCount) noexcept
{
    if (slotCount == 0)
        return false;
    if (!lastSerial.has_value())
        return true;
    if (nextSerial <= *lastSerial)
        return false;
    return (nextSerial - *lastSerial) % slotCount == 0;
}
} // namespace vk_ui_slot
