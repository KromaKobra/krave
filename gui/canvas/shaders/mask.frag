// Leaves of a layer what lies within another picture: the mask node.
//
// Only the mask's opacity counts, and it is taken from all four channels alike because the layer
// is premultiplied. So where the mask is half there, so is the layer, over whatever is under it.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float invert;
    vec2 texSize;  // of both textures: the canvas, in pixels
    // What the transforms between the mask and the layer do to a point of the layer. The layer
    // itself is only moved later on, with the mask on it, so here the mask has to be moved back.
    mat4 moved;
};

layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D stencil;

void main()
{
    vec2 at = (moved * vec4(qt_TexCoord0 * texSize, 0.0, 1.0)).xy / texSize;
    // Past its edge a texture goes on with its last pixels. The mask does not.
    vec2 within = step(vec2(0.0), at) * step(at, vec2(1.0));
    float there = texture(stencil, at).a * within.x * within.y;
    fragColor = texture(source, qt_TexCoord0) * mix(there, 1.0 - there, invert) * qt_Opacity;
}
