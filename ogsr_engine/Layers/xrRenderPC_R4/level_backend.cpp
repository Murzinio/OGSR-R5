// DX12 integration: gpt-6.2-sol.
// Dispatch for Include/level_backend.h; selects the active collection backend.
#include "stdafx.h"
#include "../../Include/level_backend.h"

namespace level_backend
{
namespace
{
Backend none;
Backend* selected = &none;
} // namespace

// Installs the collection backend the renderer draws with; call once before collecting.
void select(Backend& backend) { selected = &backend; }
// The installed backend; defaults to an empty one before select() runs.
Backend& active() { return *selected; }
} // namespace level_backend
