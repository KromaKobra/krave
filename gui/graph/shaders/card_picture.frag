#version 440

// An element's picture on a card: rounded at the corners the card is rounded at, and over a
// checkerboard, so that something dark or thin is not lost on a dark card.
//
// In one go, and not as three items on top of each other, because only a shader can round off
// a picture without another texture to draw it into.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;      // of the item, in pixels of the layout
    vec2 crop;      // the share of the picture that is shown, about its middle
    float square;   // of the checkerboard, in the same pixels
    float pixel;    // one pixel of the screen, in the same pixels
    vec4 radii;     // top left, top right, bottom right, bottom left
    vec4 light;
    vec4 dark;
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 at = qt_TexCoord0 * size;
    vec2 cell = floor(at / square);
    vec4 ground = mod(cell.x + cell.y, 2.0) < 1.0 ? light : dark;
    // Premultiplied, as every texture of Qt Quick's is.
    vec4 picture = texture(source, (qt_TexCoord0 - 0.5) * crop + 0.5);
    vec4 colour = picture + ground * (1.0 - picture.a);

    vec2 fromMiddle = at - size / 2.0;
    float radius = fromMiddle.y < 0.0 ? (fromMiddle.x < 0.0 ? radii.x : radii.y)
                                      : (fromMiddle.x < 0.0 ? radii.w : radii.z);
    vec2 corner = abs(fromMiddle) - size / 2.0 + radius;
    float outside = length(max(corner, 0.0)) + min(max(corner.x, corner.y), 0.0) - radius;
    fragColor = colour * clamp(0.5 - outside / pixel, 0.0, 1.0) * qt_Opacity;
}
