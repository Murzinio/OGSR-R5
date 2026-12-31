#pragma once
struct ID3D11DeviceContext;
namespace r4freeze {
// Reads OGSR_FREEZE_* configuration; valid requires the stationary snapshot capture, light selects the lighting draw.
void configure(bool valid, bool light) noexcept;
// Fails the capture when light mode is armed but its draw never arrived.
void rejectLight() noexcept;
// Captures the selected draw (eligible stationary draw at ordinal, or the lighting draw when light); false skips or fails.
bool before(ID3D11DeviceContext*, unsigned frame, unsigned ordinal, bool eligible,
    unsigned count, unsigned start, int base, bool light = false) noexcept;
// Writes the captured draw to the reserved output file; survey mode ends the occlusion query instead.
void after(ID3D11DeviceContext*) noexcept;
// Emits pending survey results and checks the selected ordinal range was captured; true when the capture is done.
bool finish() noexcept;
}
