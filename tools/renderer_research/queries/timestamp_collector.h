// D3D11 GPU timestamp collector for the renderer's Main/Pip frame passes (see timestamp_collector.cpp). Built as the timestamp_collector library for queries_warp and the CPU validation tests; the host pass records the eight Marker ticks per view and polls whole frames.
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <vector>

namespace timestamp11 {
using Microsoft::WRL::ComPtr;
// Which of the two rendered views a sample belongs to.
enum class View { Main, Pip };
// Identity of one collected frame view: frame, view and invocation.
struct Key { uint64_t frame; View view; uint64_t invocation; };
// The eight timestamp positions inside one view, in recording order.
enum class Marker : unsigned { RenderStart, GbufferBegin, GbufferEnd, LightsBegin, LightsEnd, CombineBegin, CombineEnd, RenderEnd, Count };
// One view's collected ticks at the query frequency.
struct Sample { Key key{}; uint64_t frequency = 0; std::array<uint64_t, 8> ticks{}; };
// A whole frame: one or two view samples in begin order.
struct FrameSample { std::array<Sample, 2> views{}; unsigned count = 0; };
// Outcome of begin/mark/poll: Ready carries data, the rest say why not.
enum class Result { Ready, Pending, Dropped, Disjoint, Invalid, Error, Misuse };

// Checks one view sample: not disjoint, known view, nondecreasing ticks, positive pass spans.
Result validate(const Sample& sample, bool disjoint);
// Checks a frame sample: 1-2 views of one frame with distinct views on a shared frequency.
Result validate(const FrameSample& sample, bool disjoint);

// Owns fixed query objects; all calls must be serialized on the immediate-context thread.
class Collector {
public:
    Collector() = default;
    Collector(const Collector&) = delete;
    Collector& operator=(const Collector&) = delete;
    // Creates capacity fixed query slots on the immediate context; E_INVALIDARG on bad arguments or reuse.
    HRESULT initialize(ID3D11Device* device, ID3D11DeviceContext* context, size_t capacity);
    // Begins a single-view frame with this key.
    Result begin(Key key);
    // Begins a frame with one or two views (second may be null).
    Result beginFrame(Key first, const Key* second);
    // Polls the oldest begun frame; Pending until its queries resolve.
    Result pollFrame(FrameSample& sample, HRESULT& error);
    // Abandons the oldest begun frame without reading it.
    Result cancelFrame();
    // Records the next marker timestamp of the active frame.
    Result mark(Marker marker);
    // Polls the oldest begun frame as a single-view sample.
    Result poll(Sample& sample, HRESULT& error);
    uint64_t dropped() const { return dropped_; }
private:
    enum class State { Free, Recording, Pending, Cancelled, Quarantined };
    struct Slot { ComPtr<ID3D11Query> disjoint; std::array<ComPtr<ID3D11Query>, 16> stamps; std::array<Key, 2> keys{}; unsigned count = 0; State state = State::Free; unsigned next = 0; };
    // Shared poll implementation for poll() and pollFrame().
    Result pollImpl(FrameSample& sample, HRESULT& error, bool single);
    ComPtr<ID3D11DeviceContext> context_;
    std::vector<Slot> slots_;
    size_t cursor_ = 0;
    size_t active_ = static_cast<size_t>(-1);
    uint64_t dropped_ = 0;
};
}
