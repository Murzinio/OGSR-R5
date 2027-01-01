// Samples set-0 binding-0 and multiplies by the vertex tint: the only fragment math in the UI pipeline.
#version 450
layout(location = 0) in vec2 texcoord;
layout(location = 1) in vec4 tint;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) out vec4 color;

void main()
{
    color = texture(image, texcoord) * tint;
}
