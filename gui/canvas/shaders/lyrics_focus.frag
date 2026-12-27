// A piece of a line of lyrics that is out of focus, on its way on or off.
//
// One pass and not two. Two would need another texture for every piece, and a line in letters
// has forty. The samples lie on a spiral, which has no direction that shows. They are further
// apart than a letter is thick when it is far out of focus, so each reads a smaller copy of the
// texture, where a pixel stands for all of them in between.
//
// What is in the texture is not a picture: see lyrics.frag. It is all weighted sums here, and a
// sum of those is still one of them.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The source's size, and how far the blur reaches, in the same pixels.
    vec2 texSize;
    float reach;
};

layout(binding = 1) uniform sampler2D source;

const int kTaps = 40;

void main()
{
    vec4 sum = vec4(0.0);
    float total = 0.0;
    // log2 of how far apart they are, which is the copy that has it all.
    float smaller = max(0.0, log2(reach * 1.77 / sqrt(float(kTaps))));
    for (int i = 0; i < kTaps; ++i) {
        float r = sqrt((float(i) + 0.5) / float(kTaps));
        float angle = float(i) * 2.39996323;
        float w = exp(-4.5 * r * r);
        vec2 at = qt_TexCoord0 + vec2(cos(angle), sin(angle)) * r * reach / texSize;
        sum += texture(source, at, smaller) * w;
        total += w;
    }
    fragColor = sum / total * qt_Opacity;
}
