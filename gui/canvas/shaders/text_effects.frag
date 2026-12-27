// A text with a streak of light on it, torn into slices.
//
// THE LIGHT FIRST, THEN THE TEAR: lit() is the text as it is with its light, at any point, and
// main() asks for it at the point that has jumped to here. Three times, once for each colour and
// a little apart, and what is not torn at all gets the same answer three times.
//
// THE TEXT KEEPS ITS ALPHA. The streak changes the colour of the letters and never how much of
// what is behind them shows, or a title that is half see-through would flicker.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // Everything from here on is in PIXELS of the texture, but for the colour and the strength.
    vec2 texSize;
    // The written line, which is what the slices are slices of.
    float lineTop;
    float lineHeight;
    // How far each of the nine slices has jumped to the right, from the top down.
    vec4 upper;
    vec4 lower;
    float last;
    // Between green and each of the other two.
    float split;
    float streakAt;
    float streakReach;
    // Not premultiplied. No alpha is no streak.
    vec4 streakColor;
    float glowStrength;
};

layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D glowSource;

/// The number at `index` of four. By hand, because not every version of GLSL this is translated
/// to can look one up.
float pick(vec4 four, float index)
{
    return dot(four, 1.0 - step(0.5, abs(vec4(0.0, 1.0, 2.0, 3.0) - index)));
}

float jumped(float y)
{
    float slice = clamp(floor((y - lineTop) / lineHeight * 9.0), 0.0, 8.0);
    return pick(upper, slice) + pick(lower, slice - 4.0) + (slice > 7.5 ? last : 0.0);
}

/// The text with its light, premultiplied, `at` pixels into the texture.
vec4 lit(vec2 at)
{
    vec4 text = texture(source, at / texSize);
    float d = min(abs(at.x - streakAt) / streakReach, 1.0);
    // Ends at nothing, and without an edge there.
    float light = (1.0 - d * d) * (1.0 - d * d) * streakColor.a;
    if (light <= 0.0)
        return text;

    text.rgb = mix(text.rgb, streakColor.rgb * text.a, light);
    // The blur of thin letters is faint, so several times that.
    float glow = min(texture(glowSource, at / texSize).a * 3.0, 1.0) * glowStrength * light;
    return text + vec4(streakColor.rgb, 1.0) * glow * (1.0 - text.a);
}

void main()
{
    vec2 at = qt_TexCoord0 * texSize;
    at.x -= jumped(at.y);
    vec4 green = lit(at);
    if (split < 0.01) {
        fragColor = green * qt_Opacity;
        return;
    }
    vec4 red = lit(at + vec2(split, 0.0));
    vec4 blue = lit(at - vec2(split, 0.0));
    // The alpha of the widest, as in chroma_split.frag.
    fragColor = vec4(red.r, green.g, blue.b, max(green.a, max(red.a, blue.a))) * qt_Opacity;
}
