// One axis of the soft copy of a line of lyrics that its glow or its shadow is made of.
//
// Not blur_separable.frag, though it is the same idea. This one has to reach further and fade
// all the way out: a glow is made several times stronger than the blur it comes from, and that
// would show the edge where blur_separable stops.
//
// WHAT COMES IN AND GOES OUT is not a picture. Letters are written as (f, 0, 1) times how much of
// the pixel they cover, where f is how far on the letter is. So a blurred copy knows for every
// pixel both how much letter is near and how far on that is, and a glow can fade with the letter
// it belongs to. See lyrics.frag, which reads it.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // vec2(1,0) for the horizontal pass, vec2(0,1) for the vertical one.
    vec2 dir;
    // The source's size, and how far the blur reaches, in the same pixels.
    vec2 texSize;
    float reach;
};

layout(binding = 1) uniform sampler2D source;

// The most samples per side.
const int kTaps = 48;

/// Letters as they are. Anything else is a picture in the text, an emoji, whose colours say
/// nothing about how far on it is: that is in its alpha already.
vec4 letters(vec2 uv)
{
    vec4 c = texture(source, uv);
    bool written = c.g <= 0.02 * c.a + 0.004 && c.b >= 0.98 * c.a - 0.004;
    return written ? c : vec4(c.a, 0.0, c.a, c.a);
}

void main()
{
    vec2 uv = qt_TexCoord0;
    vec2 texel = dir / texSize;
    // Three times this is where a bell curve has almost nothing left to give. `rest` is what it
    // has left there, and without it the curve ends at nothing at all: a glow is made several
    // times as strong afterwards, and would show a step of even a hundredth.
    float sigma = max(reach / 3.0, 0.001);
    const float rest = 0.0111;
    // Two pixels apart is close enough, since a sample between two pixels reads both.
    float taps = clamp(ceil(reach / 2.0), 1.0, float(kTaps));

    vec4 sum = letters(uv);
    float total = 1.0;
    for (int i = 1; i <= kTaps; ++i) {
        if (float(i) > taps)
            break;
        float d = reach * float(i) / taps;
        float w = max(exp(-0.5 * d * d / (sigma * sigma)) - rest, 0.0);
        sum += (letters(uv + texel * d) + letters(uv - texel * d)) * w;
        total += 2.0 * w;
    }
    fragColor = sum / total * qt_Opacity;
}
