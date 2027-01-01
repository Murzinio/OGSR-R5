#version 450
// Box rasteriser, fragment stage: writes the integer leaf ID.
layout(location = 0) flat in uint inId;
layout(location = 0) out uint outColor;
// Writes the flat leaf ID so the host can count lit pixels per leaf.
void main() { outColor = inId; }
