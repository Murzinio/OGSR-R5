// DX12 integration: gpt-6.2-sol.
// Backend seam for the CPU scene collection shared with DX12.
//
// The imported level_* producers and loaders call these instead of r5::. Calls
// go to the selected backend. The fallback answers calls with no backend
// selected (plain R4): every query is false and nothing else here is reached.
#pragma once

#include <cstdint>

#include "level_checked.h"
#include "level_texture.h"
#include "level_texture_anim.h"
#include "level_view.h"

class CRenderTarget;

namespace level_backend
{
// Engine-side level backend: defaults answer false/empty; the selected backend overrides them.
class Backend
{
public:
    virtual ~Backend() = default;

    // Two separate conditions: scene traversal, and catalog plus uploads.
    virtual bool collecting() const { return false; }
    virtual bool catalogUploads() const { return false; }
    // True only for the Vulkan backend. collecting() is true for DX12 and Vulkan;
    // this one selects Vulkan's collection rules in code the two share.
    virtual bool vulkan() const { return false; }
    // DX12's frozen regression mode.
    virtual bool legacyN7Mode() const { return false; }

    // Post-processing inputs, read only when wantsPost() is true.
    virtual bool wantsPost() const { return false; }
    virtual level_post_dof::Inputs postDof(const CRenderTarget*, bool /*pip*/, int /*pnvMode*/) { return {}; }
    virtual level_post_pp::Settings postPp(CRenderTarget*) { return {}; }
    virtual void logPostDof(const level_post_dof::Inputs&, bool /*pip*/, uint32_t /*frame*/, int /*play*/, bool /*sampled*/) {}

    // Level geometry. levelBuffer keeps its own copy of the bytes and returns their
    // hash; both the normal and the alternate set are kept until levelEnd.
    virtual bool levelBegin() { return false; }
    virtual bool levelBuffer(bool /*alternate*/, bool /*index*/, uint32_t /*id*/, const void*, uint32_t /*bytes*/, uint64_t& /*verifiedHash*/)
    {
        return false;
    }
    virtual bool levelEnd() { return false; }
    virtual bool levelUnload() { return false; }

    virtual bool textureBegin(uint32_t /*count*/, const level_texture::Sampler&) { return false; }
    virtual bool textureUpload(const level_texture::Image&, uint64_t& /*verifiedHash*/) { return false; }
    // Animated texture registration and the time sampled by this view.
    virtual bool textureSequence(const level_texture::Animation&) { return false; }
    virtual void textureTime(uint32_t /*timeMs*/) {}
    virtual bool textureEnd() { return false; }

    // One completed view. False rejects the frame; rejectInfo then names the guard.
    virtual bool submit(const level_view::View&) { return false; }
    // The same with the lists the collection proved (level_checked). A backend that doesn't use
    // them takes the view alone.
    virtual bool submit(const level_checked::Sealed& sealed) { return submit(sealed.view()); }
    // The last submit() accepted a view that will not be presented.
    virtual bool dropped() const { return false; }
    // A view submit() took was not presented after all; true once.
    virtual bool takeLateDrop() { return false; }
    virtual void rejectInfo(const char** guard, int* ordinal, long* hr)
    {
        *guard = "no_backend";
        *ordinal = -1;
        *hr = 0;
    }
};

// Installs the level backend every query below reaches.
void select(Backend& backend);
// The installed backend.
Backend& active();

// Free queries forwarding to the installed backend.
inline bool collecting() { return active().collecting(); }
inline bool catalogUploads() { return active().catalogUploads(); }
inline bool vulkan() { return active().vulkan(); }
inline bool legacyN7Mode() { return active().legacyN7Mode(); }
inline bool wantsPost() { return active().wantsPost(); }
inline level_post_dof::Inputs postDof(const CRenderTarget* target, bool pip, int pnvMode) { return active().postDof(target, pip, pnvMode); }
inline level_post_pp::Settings postPp(CRenderTarget* target) { return active().postPp(target); }
inline void logPostDof(const level_post_dof::Inputs& inputs, bool pip, uint32_t frame, int play, bool sampled)
{
    active().logPostDof(inputs, pip, frame, play, sampled);
}
inline bool levelBegin() { return active().levelBegin(); }
inline bool levelBuffer(bool alternate, bool index, uint32_t id, const void* data, uint32_t bytes, uint64_t& verifiedHash)
{
    return active().levelBuffer(alternate, index, id, data, bytes, verifiedHash);
}
inline bool levelEnd() { return active().levelEnd(); }
inline bool levelUnload() { return active().levelUnload(); }
inline bool textureBegin(uint32_t count, const level_texture::Sampler& sampler) { return active().textureBegin(count, sampler); }
inline bool textureUpload(const level_texture::Image& image, uint64_t& verifiedHash) { return active().textureUpload(image, verifiedHash); }
inline bool textureSequence(const level_texture::Animation& animation) { return active().textureSequence(animation); }
inline void textureTime(uint32_t timeMs) { active().textureTime(timeMs); }
inline bool textureEnd() { return active().textureEnd(); }
inline bool submit(const level_checked::Sealed& sealed) { return active().submit(sealed); }
inline bool dropped() { return active().dropped(); }
inline bool takeLateDrop() { return active().takeLateDrop(); }
inline void rejectInfo(const char** guard, int* ordinal, long* hr) { active().rejectInfo(guard, ordinal, hr); }
} // namespace level_backend
