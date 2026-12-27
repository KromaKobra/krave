#version 440

// Where each particle is, how large, how bright and how far out of focus.
//
// THE MESH is one column wide and three rows a particle: a point, two corners, a point. That is a
// square standing on its tip, which holds the same circle in the same area as an upright one. A
// mesh joins every row to the next, and from the last point of one particle to the first of the
// next that is a line, with no area to draw. The vertices' own places are not used at all.
//
// NOTHING IS REMEMBERED. A particle is its number, the pattern, and how far everything has moved
// by this moment in the track. The same four go in, the same picture comes out, in a preview, after a
// jump and in an export: ADR-0033.
//
// What is added up over time (`travel` and the turns) is multiplied only by what cannot be linked to
// the music. Everything that can is applied to the place that comes out. Mixing the two would
// have a small change late in the track throw everything about.

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 at;    // in the particle: 1 is its edge
layout(location = 1) out vec4 tint;  // its colour, not multiplied by a, and how much light it gives
layout(location = 2) out vec4 look;  // a pixel, the sharp part, the blur: of its radius. And its tilt
layout(location = 3) out vec3 how;   // the shape, the blend mode and the opacity, for all alike

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;

    float rows;       // of the mesh, less one
    float seed;
    float canvas;     // its height. Every size and distance is a fraction of that
    vec2 box;         // in pixels, as everything that is not a fraction
    vec2 corner;      // of the box, in the item
    vec2 restBox;     // the box as it was set, in canvas heights: what `travel` is a share of

    float shape;      // 0 glow, 1 disc, 2 star, 3 petal
    float blend;      // 0 normal, 1 add, 2 screen
    float size;
    float sizeVariation;
    float stretch;
    vec4 colorA;
    vec4 colorB;
    float brightness;
    float twinkle;
    float twinkleTurns;

    float flight;     // 0 drifts, 1 comes this way
    float travel;
    float direction;  // radians
    float spread;
    float sway;
    float swayTurns;
    float push;
    float depth;
    float defocus;
    float sharpAt;    // how near what is in focus is. `focus` is taken: every item has one
    float edgeFade;
};

const float TURN = 6.28318530718;

/// Four random values for a pair of whole numbers. Of our own, because which arrangement a pattern
/// is belongs to the look of a finished project. No sine in it: those differ between cards.
vec4 randoms(vec2 of)
{
    vec4 p = fract(of.xyxy * vec4(0.1031, 0.1030, 0.0973, 0.1099));
    p += dot(p, p.wzxy + 33.33);
    return fract((p.xxyz + p.yzzw) * p.zywx);
}

/// Between -1 and 1 and back, `turns` times. Without the whole turns, of which there are
/// thousands late in a long track and a sine has only so many digits.
vec2 swing(vec2 turns)
{
    return sin(TURN * fract(turns));
}

/// How much there is of something `inside` the edge by that share of the box.
float fadeIn(float inside)
{
    return edgeFade > 0.0 ? smoothstep(0.0, edgeFade, inside) : 1.0;
}

void main()
{
    float row = floor(qt_MultiTexCoord0.y * rows + 0.5);
    float number = floor((row + 0.5) / 3.0);
    float part = row - 3.0 * number;
    vec2 tip = part < 0.5 ? vec2(0.0, -1.0)
             : part > 1.5 ? vec2(0.0, 1.0)
                          : vec2(qt_MultiTexCoord0.x < 0.5 ? -1.0 : 1.0, 0.0);
    at = tip * 1.41421356;

    float pattern = seed * 7.0;
    vec4 a = randoms(vec2(number, pattern + 1.0));
    vec4 b = randoms(vec2(number, pattern + 2.0));
    vec4 c = randoms(vec2(number, pattern + 3.0));

    vec2 wander = sway * (0.65 * swing(swayTurns * (vec2(0.7) + 0.6 * c.xy) + c.zw)
                          + 0.35 * swing(swayTurns * (vec2(1.9) + 0.8 * c.zw) + c.xy));

    // `near` is 0 for the furthest and 1 for the nearest, and `scale` what that makes of a size or
    // a distance.
    float near;
    float scale;
    float light = 1.0;
    vec2 heading;
    vec2 share;     // of the way across the box
    vec2 place;     // from the middle of the box, in pixels
    if (flight > 0.5) {
        float along = a.z + travel;
        float pass = floor(along);
        near = along - pass;
        // Another lane each time, or the same few would come by over and over.
        a.xy = randoms(vec2(number, pattern + 4.0 + 13.0 * pass)).xy;
        float away = mix(1.0, 0.1, near);
        scale = 0.4 / away;
        place = ((a.xy - 0.5) * box / away + wander * scale * canvas);
        light = smoothstep(0.0, 0.2, near) * smoothstep(0.0, 0.08, 1.0 - near);
        heading = place / max(length(place), 1e-3);
    } else {
        // More of them far away than close by, as there is more room.
        near = pow(a.z, 1.4);
        scale = exp2((near - 0.45) * 2.6 * depth);
        float angle = direction + (b.x - 0.5) * spread;
        heading = vec2(sin(angle), -cos(angle));
        vec2 gone = heading * travel * (0.7 + 0.6 * b.y) + wander;
        share = fract(a.xy + scale * gone / restBox);
    }

    float larger = 1.0 + max(push, 0.0) * scale;
    float radius = 0.5 * size * canvas * scale * larger
                 * mix(1.0, 0.3 + 1.5 * b.z * b.z, sizeVariation);
    // Smaller than a pixel, one would come and go between pixels. As large as one and as much
    // dimmer, a small preview shows as much light as the 4K video.
    float drawn = max(radius, 0.7);
    light *= (radius * radius) / (drawn * drawn);

    // Out of focus, a point becomes a disc. The light is the same, spread out -- but not all of it
    // that much weaker, or the large soft ones that are half the look would hardly be there.
    float blur = 0.5 * defocus * canvas * abs(near - sharpAt) / max(sharpAt, 1.0 - sharpAt);
    // A petal is no light. It covers what is behind it until it is more blur than petal.
    light *= shape > 2.5 ? drawn / max(drawn, blur) : pow(drawn / (drawn + blur), 0.8);

    // A glow and the rays of a star reach past what is their size.
    float reach = drawn * (shape < 0.5 ? 3.0 : shape > 1.5 && shape < 2.5 ? 2.5 : 1.0) + blur;
    vec2 radii = vec2(reach);
    vec2 across = vec2(1.0, 0.0);
    float tilt = 1.0;
    if (shape < 1.5) {
        // Along the way it goes, which a round one that is not stretched does not show.
        across = heading;
        radii.x *= 1.0 + max(stretch, 0.0);
    } else if (shape > 2.5) {
        // A petal turns, and turns over.
        float turned = TURN * fract(b.w + swayTurns * (c.x - 0.5) * 2.0);
        across = vec2(cos(turned), sin(turned));
        tilt = cos(TURN * fract(c.y + swayTurns * (1.0 + 1.5 * c.z)));
    }

    if (flight < 0.5) {
        // It leaves the box completely before it comes in again on the other side.
        place = (share - 0.5) * (box + 2.0 * radii.x);
        vec2 inside = min(share, 1.0 - share);
        light *= fadeIn(inside.x) * fadeIn(inside.y);
    } else {
        vec2 inside = 0.5 - abs(place) / max(box, vec2(1.0));
        light *= fadeIn(inside.x) * fadeIn(inside.y);
    }
    place *= larger;

    // Dark for longer than it is bright, as a firefly is.
    float shine = 0.5 + 0.5 * swing(vec2(twinkleTurns * (0.6 + 0.8 * c.w) + b.w)).x;
    light *= 1.0 - clamp(twinkle, 0.0, 1.0) * (1.0 - shine * shine);

    vec4 color = mix(colorA, colorB, randoms(vec2(number, pattern + 5.0)).x);
    tint = vec4(color.rgb, color.a * light * max(brightness, 0.0));
    look = vec4(1.0 / reach, drawn / reach, blur / reach, tilt);
    how = vec3(shape, blend, qt_Opacity);

    vec2 turnedTip = across * at.x * radii.x + vec2(-across.y, across.x) * at.y * radii.y;
    // One that gives no light has no area either, and then costs nothing more.
    if (tint.a < 0.002)
        turnedTip = vec2(0.0);
    gl_Position = qt_Matrix * vec4(corner + 0.5 * box + place + turnedTip, 0.0, 1.0);
}
