// A line of lyrics with its glow and its shadow, in one go.
//
// Together, because the glow and the shadow are BEHIND the letters, and a letter that is half on
// is not to show them through itself. Each on its own item would do just that. Here every pixel
// is first made as it is when the letter is all there, with what the letter covers left out, and
// then all of it is faded by how far on the letter is.
//
// The three textures do not hold a picture. Letters are written as (f, 0, 1) times how much of
// the pixel they cover, where f is how far on the letter is.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 color;
    vec4 glowColor;
    vec4 shadowColor;
    // How many times as strong as the blur they are made of. 0 is off.
    float glowStrength;
    float shadowStrength;
    // Where the shadow falls, as a fraction of the texture.
    vec2 shadowOffset;
};

layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D glowSource;
layout(binding = 3) uniform sampler2D shadowSource;

/// How far on the letters are that this is made of.
float amountOf(vec4 c)
{
    return c.a > 0.0001 ? clamp(c.r / c.a, 0.0, 1.0) : 0.0;
}

void main()
{
    vec4 text = texture(source, qt_TexCoord0);
    vec4 glow = texture(glowSource, qt_TexCoord0);
    vec4 shadow = texture(shadowSource, qt_TexCoord0 - shadowOffset);

    // A picture in the text, an emoji, keeps its own colours. It has faded already.
    bool written = text.g <= 0.02 * text.a + 0.004 && text.b >= 0.98 * text.a - 0.004;
    vec3 ink = written ? color.rgb : text.rgb / max(text.a, 0.0001);
    float inkAmount = written ? amountOf(text) : 1.0;

    float textA = text.a * color.a;
    float glowA = min(glow.a * glowStrength, 1.0) * glowColor.a;
    float shadowA = min(shadow.a * shadowStrength, 1.0) * shadowColor.a;
    shadowA *= (1.0 - glowA) * (1.0 - textA);
    glowA *= 1.0 - textA;

    textA *= inkAmount;
    glowA *= amountOf(glow);
    shadowA *= amountOf(shadow);
    fragColor = vec4(ink * textA + glowColor.rgb * glowA + shadowColor.rgb * shadowA,
                     textA + glowA + shadowA) * qt_Opacity;
}
