// Author: gpt-6.2-sol.
#include "stdafx.h"
#include "dx12_level_backend.h"
#include "../../Include/level_backend.h"
#include "../xrRenderDX10/level_live_mode.h"
#include "../xrRenderDX10/r5_level_draw.h"
#include "../xrRenderDX10/r5_level_upload.h"
#include "../xrRenderDX10/r5_texture_upload.h"
#include "r4_rendertarget.h"

namespace level_live_bridge
{
level_post_dof::Inputs capturePostDof(const CRenderTarget*, bool pip, int pnvMode);
void logPostDof(const level_post_dof::Inputs&, bool native, bool pip, uint32_t frame, int play, bool sampled);
}

namespace
{
// Keep the DX12 upload and submission order behind the shared collection API.
class Dx12LevelBackend final : public level_backend::Backend
{
public:
    bool collecting() const override { return r5::liveStaticMode(); }
    bool catalogUploads() const override { return g_r5_native; }
    bool legacyN7Mode() const override { return r5::legacyN7Mode(); }

    bool wantsPost() const override { return true; }
    level_post_dof::Inputs postDof(const CRenderTarget* target, bool pip, int pnvMode) override
    {
        return level_live_bridge::capturePostDof(target, pip, pnvMode);
    }
    level_post_pp::Settings postPp(CRenderTarget* target) override { return target->capturePostPp(); }
    void logPostDof(const level_post_dof::Inputs& inputs, bool pip, uint32_t frame, int play, bool sampled) override
    {
        level_live_bridge::logPostDof(inputs, true, pip, frame, play, sampled);
    }

    bool levelBegin() override { return r5::levelBegin(); }
    bool levelBuffer(bool alternate, bool index, uint32_t id, const void* data, uint32_t bytes, uint64_t& hash) override
    {
        return r5::levelBuffer(alternate, index, id, data, bytes, hash);
    }
    bool levelEnd() override { return r5::levelEnd(); }
    bool levelUnload() override { return r5::levelUnload(); }

    bool textureBegin(uint32_t count, const level_texture::Sampler& sampler) override
    {
        return r5::textureBegin(count, sampler);
    }
    bool textureUpload(const level_texture::Image& image, uint64_t& hash) override
    {
        return r5::textureUpload(image, hash);
    }
    bool textureSequence(const level_texture::Animation& animation) override { return r5::textureSequence(animation); }
    void textureTime(uint32_t timeMs) override { r5::textureTime(timeMs); }
    bool textureEnd() override { return r5::textureEnd(); }

    bool submit(const level_view::View& view) override { return submit(level_checked::Proof::unproven(view)); }
    bool submit(const level_checked::Sealed& sealed) override { return r5::enqueueLiveView(sealed); }
    void rejectInfo(const char** guard, int* ordinal, long* hr) override { r5::liveRejectInfo(guard, ordinal, hr); }
};
}

void selectDx12LevelBackend()
{
    static Dx12LevelBackend backend;
    level_backend::select(backend);
}
