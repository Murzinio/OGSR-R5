#pragma once

// level_temporal_tables.h - where the SRV tables of the temporal shader sit in their heap.
// Author: claude-sonnet-5-6
//
// The GPU reads a descriptor when it runs the draw, not when the draw is recorded, so two passes of
// one command list can't share a table: the second write changes what the first one reads. The stored
// hub image wrote its t0 (the colour hub) into the resolve's table. With resolve_copy the resolve's t0
// is the Scene plane and the hub is still black at that point, so the whole picture was black.

namespace level_temporal_tables
{
inline constexpr unsigned kSrvs = 9; // t0..t8; t8 is the stored display image of the current scene

// resolve: PSDisplayTap and PSMain, then PSCopy. hub: PSDisplayHub, recorded after them.
enum class Pass : unsigned { resolve, hub, count };

// First descriptor of the table of a pass in a frame slot.
constexpr unsigned first(Pass pass, unsigned slot, unsigned slots)
{
    return (static_cast<unsigned>(pass) * slots + slot) * kSrvs;
}

// Descriptors of the whole heap.
constexpr unsigned size(unsigned slots)
{
    return first(Pass::count, 0, slots);
}
} // namespace level_temporal_tables
