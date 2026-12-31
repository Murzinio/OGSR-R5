// Declares the diagnostic yard scene drawn through D3D11 for renderer tests, together with its
// launch-mode switches, frame counter and sample capture path.
#pragma once
#include <d3d11.h>

namespace r5 {
extern bool yardActive;
extern unsigned yardFrame;
extern bool yardTest, yardBench;
extern wchar_t samplePath[1024];
// Reads the diagnostic yard switches and enables the synthetic scene for the selected launch.
void configureYard();
// Selects the current yard capture path only on configured diagnostic sample frames.
void prepareSample();
// Drops the D3D11 yard geometry and pipeline objects before recreating that device.
void resetYard11();
// Draws the synthetic yard into the supplied D3D11 swap-chain buffer at the requested frame.
HRESULT yard11(ID3D11Device*, ID3D11DeviceContext*, IDXGISwapChain*, UINT);
// Reads a D3D11 yard image into staging and writes tight RGBA8 rows to the requested file.
HRESULT pixels11(ID3D11Device*, ID3D11DeviceContext*, IDXGISwapChain*, const wchar_t*);
}
