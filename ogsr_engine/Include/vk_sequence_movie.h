// Clock of a tutorial video on the Vulkan route: the sequence item starts, syncs and ends its movie;
// every other movie (menus) keeps the looped continual clock. std only, unit tested.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

// Video surface type owned by the engine.
class CTheoraSurface;

namespace vk_sequence_movie
{
// Surface is CTheoraSurface: Play(looped, time), Stop(), playing.
// An item holds a number, never a surface pointer: clear() frees the surfaces under it, and a number
// from before it is never handed out again, so a new surface at the old address does not match.
// One video item at a time: a second start_tutorial moves the first sequencer to g_tutorial2, which
// CGamePersistent::OnFrame destroys at the next frame (GamePersistent.cpp:530).
template <class Surface>
struct Player
{
    Surface* prepared = nullptr;           // movie of the shader set last; null for any other shader
    Surface* driven = nullptr;             // movie of the item holding number `serial`
    std::vector<const Surface*> released;  // released by their items: reload each on next use
    uint32_t serial = 0;
    uint32_t time = 0;

    // Takes the prepared movie into play; 0 when none is prepared.
    uint32_t capture()
    {
        if (!prepared)
            return 0;
        driven = prepared;
        return ++serial;
    }
    // The driven movie when id is current, else null.
    Surface* get(uint32_t id) const { return id && id == serial ? driven : nullptr; }
    // Starts the movie at a position; silent on a stale id.
    void play(uint32_t id, bool looped, uint32_t at)
    {
        if (Surface* movie = get(id))
        {
            time = at;
            movie->Play(looped, at);
        }
    }
    // Moves the clock without restarting; silent on a stale id.
    void sync(uint32_t id, uint32_t at)
    {
        if (get(id))
            time = at;
    }
    // Stops the movie; silent on a stale id.
    void stop(uint32_t id)
    {
        if (Surface* movie = get(id))
            movie->Stop();
    }
    // True when the movie for id exists and is playing.
    bool playing(uint32_t id) const
    {
        const Surface* movie = get(id);
        return movie && movie->playing;
    }
    // Releases the movie and invalidates the id; the surface reloads on next use.
    void release(uint32_t& id)
    {
        if (Surface* movie = get(id))
        {
            released.push_back(movie);
            driven = nullptr;
        }
        id = 0;
    }
    // Reclaims a released surface; false when unknown.
    bool takeReleased(const Surface* movie)
    {
        const auto at = std::find(released.begin(), released.end(), movie);
        if (at == released.end())
            return false;
        released.erase(at);
        return true;
    }
    // Every surface is gone. The numbers go on counting.
    void clear()
    {
        prepared = driven = nullptr;
        released.clear();
    }
    // The item clock for the driven movie, else the continual clock.
    uint32_t clock(const Surface* movie, uint32_t continual) const { return movie == driven ? time : continual; }
};

template <class Surface>
// The single player instance.
inline Player<Surface> shared; // one per program, not per translation unit
} // namespace vk_sequence_movie
