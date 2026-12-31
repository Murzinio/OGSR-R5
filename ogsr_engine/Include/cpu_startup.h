#pragma once
// CPU startup services used before any D3D11 device exists.

namespace cpu_startup
{
// Installs the luabind allocator. Call once, before any luabind::open (shader
// script VM, game script VM) and before persistent game creation.
void installLuabindAllocator();
// Reports whether startup has installed the allocator required by the shader and game VMs.
bool luabindAllocatorInstalled();

// Starts the game script VM through object_factory() without creating the
// persistent game object. Used only by the no-shader-VM startup variant.
void startGameScriptVM();

// -r5_no_legacy: quad IB, dynamic streams and backend contexts in CPU memory.
void createCpuGeometry();
// -r5_no_legacy: really call CRender::create; its guard emits the stop.
void attemptRenderTargets();
} // namespace cpu_startup
