#version 440

// One particle: its shape, as sharp as its distance from the focus lets it be.
//
// What is out of focus is DRAWN soft and not blurred afterwards. An edge spread over the width of the
// blur is the same picture, and takes no texture.
//
// HOW IT IS PUT OVER WHAT IS BENEATH is decided here too, by what goes into alpha. blend_add.frag
// explains the trick. Done here it takes no texture either, and particles add up among themselves.

layout(location = 0) in vec2 at;
layout(location = 1) in vec4 tint;
layout(location = 2) in vec4 look;
layout(location = 3) in vec3 how;
layout(location = 0) out vec4 fragColor;

/// Light with a bright middle. `core` is how far out that reaches.
float glow(float d, float core, float halo)
{
    float edge = max(0.0, 1.0 - d * d);
    float middle = d / core;
    return (exp(-1.6 * middle * middle) + halo * edge * edge) * edge;
}

/// How far inside a petal's edge, in its own radii; below 0 is outside. The tip is up, and has the
/// notch of a cherry blossom's. `face` is how much of its width is seen.
///
/// Close to a real distance all the way round, since out of focus the edge is as wide as the petal.
float petal(vec2 p, float face)
{
    p.x += face * (0.16 * p.y * p.y - 0.06); // no two sides of one are alike
    // An egg: an ellipse that is wider towards the tip.
    vec2 radii = vec2(face * mix(0.7, 0.4, smoothstep(-0.7, 0.9, p.y)), 0.95);
    float k = length(p / radii);
    float egg = k * (1.0 - k) / max(length(p / (radii * radii)), 1e-4);
    float notch = length((p + vec2(0.0, 1.04)) * vec2(1.7 / face, 1.0)) - 0.3;
    // The nearer of the two, with the corners between them rounded.
    float corner = max(0.14 - abs(egg - notch), 0.0) / 0.14;
    return min(egg, notch) - corner * corner * 0.035;
}

void main()
{
    float pixel = look.x;
    float sharp = look.y;
    float blur = look.z;
    float outOfFocus = blur / (sharp + blur);
    float d = length(at);

    float there;
    vec3 color = tint.rgb;
    if (how.x < 0.5) {
        there = glow(d, sharp + blur, 0.35 * (1.0 - outOfFocus));
    } else if (how.x < 1.5) {
        // A disc spread by a disc: flat in the middle, falling over the smaller one's width.
        float flatTo = min(abs(sharp - blur), 1.0 - 2.0 * pixel);
        there = 1.0 - smoothstep(max(flatTo, 0.0), 1.0, d);
        // A lens gathers a little more light at the rim of what it does not focus.
        there *= 1.0 + outOfFocus * (0.5 * smoothstep(0.4, 0.95, d) - 0.2);
    } else if (how.x < 2.5) {
        float rays = max(0.0, 1.0 - sqrt(abs(at.x)) - sqrt(abs(at.y)));
        float star = smoothstep(0.0, 0.4, rays) + glow(d, 0.5 * sharp, 0.2);
        there = mix(star, glow(d, sharp + blur, 0.0), smoothstep(0.0, 0.6, outOfFocus));
    } else {
        // Never quite edge on. A line as thin as that looks like a scratch in the picture.
        float face = mix(0.32, 1.0, abs(look.w));
        vec2 p = at / sharp;
        float softness = (blur + pixel) / sharp;
        there = smoothstep(-softness, softness, petal(p, face));
        // Paler towards the tip, and darker as it turns away.
        color = mix(color * 0.86, mix(color, vec3(1.0), 0.35), clamp(0.5 - 0.5 * p.y, 0.0, 1.0));
        color *= 0.72 + 0.28 * face;
    }

    float light = max(there, 0.0) * tint.a;
    if (how.y < 0.5) {
        float cover = min(light, 1.0);
        fragColor = vec4(color * cover, cover) * how.z;
        return;
    }
    // What is too bright for its own colour goes over into the others, so that it ends in white.
    vec3 lit = color * light;
    vec3 over = max(lit - 1.0, 0.0);
    lit = min(lit + (over.r + over.g + over.b) / 3.0, 1.0);
    fragColor = vec4(lit, how.y < 1.5 ? 0.0 : max(lit.r, max(lit.g, lit.b))) * how.z;
}
