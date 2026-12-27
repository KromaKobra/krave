// A spectrum as one filled outline.
//
// Each fragment works out where along the base line it is and how far from it, reads how
// long the bars are there, and is inside or not. There is no geometry. A filled Shape was
// tried first: triangulating so large and so ragged an outline leaves pinholes where the
// triangles meet, single pixels of what lies behind that sparkle as the bars move. Here
// there is nothing for a hole to be between.
//
// THE OUTLINE IS A CUBIC B-SPLINE OVER THE LEVELS. It does not pass exactly through each
// bar's top, it runs smoothly near them all, and that is the point: a curve made to hit
// every one bulges past the tall bars and dips below the short ones, and those bulges move
// on their own. Being an average of the four bars around, it never leaves their range.
//
// Lengths are in the item's own units throughout, which are canvas pixels.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // This item: its size, and how far it reaches past the layer's box on the left and top.
    vec2 areaSize;
    vec2 margin;
    // The base line. Straight: `centre.y` is its height and `span` its length. Bent or a
    // ring: `centre`, `radius`, and `span` in radians.
    vec2 centre;
    float radius;
    float span;
    // -1 when the base line lies above the centre, a dome or a ring; +1 below, a bowl.
    float side;
    // 0 straight, 1 bent, 2 a ring.
    float form;
    // +1 when bars grow away from the centre, or downward from a straight line; else -1.
    float grow;
    float mirrored;
    // The length of a bar at level 0 and at level 1.
    float restLength;
    float fullLength;
    float barCount;
    // Straight rgba, not premultiplied, which is what a QML `color` would arrive as.
    vec4 colorA;
    vec4 colorB;
    // 0 solid, 1 gradient, 2 a sweep of hue.
    float colorKind;
    float brighten;
};

/// One texel per bar, its level in two bytes: eight bits of height are steps on a tall bar.
layout(binding = 1) uniform sampler2D levels;

const float kTau = 6.28318530718;

float levelOf(float bar)
{
    // Past either end of a row the last bar goes on. A ring has no ends.
    float i = form > 1.5 ? mod(bar, barCount) : clamp(bar, 0.0, barCount - 1.0);
    vec2 bytes = texture(levels, vec2((i + 0.5) / barCount, 0.5)).rg;
    return bytes.r + bytes.g / 255.0;
}

/// Qt.lighter(), which bars use: more value, and once that is full, less saturation.
vec3 lighter(vec3 c, float factor)
{
    float v = max(max(c.r, c.g), c.b);
    if (v <= 0.0)
        return c;
    float s = 1.0 - min(min(c.r, c.g), c.b) / v;
    vec3 hue = s > 0.0 ? (c / v - (1.0 - s)) / s : vec3(1.0);
    v *= factor;
    s = max(0.0, s - max(0.0, v - 1.0));
    return min(v, 1.0) * mix(vec3(1.0), hue, s);
}

void main()
{
    vec2 p = qt_TexCoord0 * areaSize - margin;
    // How much of the item one pixel on screen covers: less than 1 on a dense display.
    float px = max(length(dFdx(p)), 1e-4);

    float u;       // along the base line, 0..1
    float away;    // from it, in the direction bars grow
    float stretch; // how long all of `u` is, this far from it
    if (form < 0.5) {
        u = p.x / span;
        away = (p.y - centre.y) * grow;
        stretch = span;
    } else {
        vec2 v = p - centre;
        float r = length(v);
        float angle = atan(v.x, side * v.y);
        if (form > 1.5)
            u = fract(angle / kTau);
        else
            u = angle / span + 0.5;
        away = (r - radius) * grow;
        stretch = max(r, 1e-3) * span;
    }

    // Bars stand in the middle of their slots in a row, and on them in a ring.
    float s = u * barCount - (form > 1.5 ? 0.0 : 0.5);
    float i = floor(s);
    float f = s - i;
    float a = levelOf(i - 1.0);
    float b = levelOf(i);
    float c = levelOf(i + 1.0);
    float d = levelOf(i + 2.0);
    float f2 = f * f;
    float f3 = f2 * f;
    float level = (a * (1.0 - 3.0 * f + 3.0 * f2 - f3) + b * (4.0 - 6.0 * f2 + 3.0 * f3)
                   + c * (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) + d * f3) / 6.0;
    float rise = (-a * (1.0 - 2.0 * f + f2) + b * (3.0 * f2 - 4.0 * f)
                  + c * (1.0 + 2.0 * f - 3.0 * f2) + d * f2) * 0.5;

    float reach = fullLength - restLength;
    float len = max(1.0, restLength + reach * level);
    // Straight up is not the shortest way out where the outline is steep. Dividing by its
    // slope is what keeps the edge one pixel soft there and not a staircase.
    float slope = reach * rise * barCount / stretch;
    float inside = (len - (mirrored > 0.5 ? abs(away) : away)) / sqrt(1.0 + slope * slope);

    float cover = clamp(inside / px + 0.5, 0.0, 1.0);
    if (mirrored < 0.5)
        cover *= clamp(away / px + 0.5, 0.0, 1.0);
    if (form < 1.5)
        cover *= clamp(min(u, 1.0 - u) * stretch / px + 0.5, 0.0, 1.0);

    float t = barCount > 1.0 ? clamp(s / (barCount - 1.0), 0.0, 1.0) : 0.0;
    vec4 color = colorA;
    if (colorKind > 1.5) {
        vec3 hue = clamp(abs(fract(t + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0,
                         0.0, 1.0);
        color = vec4(mix(vec3(1.0), hue, 0.85), 1.0);
    } else if (colorKind > 0.5) {
        color = mix(colorA, colorB, t);
    }
    if (brighten > 0.0)
        color.rgb = lighter(color.rgb, 1.0 + level * brighten);

    float alpha = color.a * cover;
    fragColor = vec4(color.rgb * alpha, alpha) * qt_Opacity;
}
