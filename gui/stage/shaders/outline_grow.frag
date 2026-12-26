#version 440

// Makes a shape larger or smaller, in one direction: every pixel becomes the most, or the
// least, that there is of the shape within `steps` pixels of it.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 next;      // from one pixel to the next
    float steps;
    float shrink;   // 1 to shrink, 0 to grow
};

layout(binding = 1) uniform sampler2D source;

// More than ElementOutline ever asks for. Not `steps` itself: older GL wants to know how
// often a loop goes round.
const int kMost = 10;

// How much of the element there is. Its colour counts as well as its opacity: what is added
// to the picture as light has none of the latter.
float amount(vec2 at)
{
    vec4 colour = texture(source, at);
    return max(colour.a, max(colour.r, max(colour.g, colour.b)));
}

void main()
{
    float most = 0.0;
    float least = 1.0;
    for (int i = -kMost; i <= kMost; ++i) {
        // Beyond the edge of the frame is what is at the edge, so that what fills the frame
        // is not shrunk away from it.
        float here = abs(float(i)) <= steps + 0.5 ? amount(qt_TexCoord0 + next * float(i)) : -1.0;
        most = max(most, here);
        least = min(least, here < 0.0 ? 1.0 : here);
    }
    fragColor = vec4(shrink > 0.5 ? least : most);
}
