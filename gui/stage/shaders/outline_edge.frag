#version 440

// A light line along the edge of a shape, with a dark one either side of it: one of the two
// can be seen on any picture.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;      // of the frame, in pixels of the layout
    vec4 line;
    vec4 shade;
};

layout(binding = 1) uniform sampler2D source;

const float kPi = 3.14159265;
// How far from the edge it is still felt.
const float kReach = 3.2;

// 1 in the shape and 0 outside. A glow is in it up to where it can hardly be seen, and there
// is a border to it, however slowly it fades.
float inside(vec2 at)
{
    // The frame's edge is an edge too, and the line is drawn just inside it.
    vec2 border = min(at, size - at);
    if (min(border.x, border.y) < 1.5)
        return 0.0;
    return smoothstep(0.05, 0.11, texture(source, at / size).r);
}

void main()
{
    vec2 at = qt_TexCoord0 * size;
    // How much of a small disc about this pixel is in the shape: all of it well inside, half
    // of it on the edge. From that follows how far the edge is, whatever way it runs.
    float share = inside(at);
    // Two rings, the outer one turned a little against the inner: then a level edge comes out
    // as bright as a slanting one.
    for (int i = 0; i < 8; ++i) {
        float angle = kPi / 4.0 * float(i);
        share += inside(at + vec2(cos(angle), sin(angle)) * kReach * 0.5);
        angle += kPi / 16.0;
        share += inside(at + vec2(cos(angle), sin(angle)) * kReach * 0.8);
    }
    float distance = abs(share / 17.0 - 0.5) * kPi * kReach / 2.0;

    float light = clamp(1.5 - distance, 0.0, 1.0);
    float dark = clamp(3.0 - distance, 0.0, 1.0) * (1.0 - light);
    // Both far inside and far outside the share is all or nothing, and the distance as large
    // as it gets.
    dark *= step(distance, kPi * kReach / 4.0 - 0.05);
    fragColor = (line * light + shade * dark) * qt_Opacity;
}
