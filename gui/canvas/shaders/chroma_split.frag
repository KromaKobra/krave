// Chromatic aberration: red and blue pulled apart along the radius.
//
// R is sampled a little way out from the centre and B a little way in, with G
// left where it is. Because the direction is radial rather than fixed, the
// fringing reads as a lens artefact -- growing outward from the centre -- rather
// than as a flat colour offset.
//
// The centre is the blur mask's centre when the mask is on, so the sharp region
// and the fringe share an origin; the canvas centre otherwise.
//
// SMEAR BLURS EACH COLOUR ALONG THE SAME RADIUS. Three sharp copies read as a printing
// error: every edge in the picture appears three times. A real lens spreads each colour
// over a range, so here each of the three is a short Gaussian streak around its own place,
// and what overlaps adds back up to the picture. It is a zoom blur at the same time, which
// is why a hit that widens the separation reads as a push outward.
//
// KEEP PUTS THE LAYER'S OWN COLOUR BACK. The separation has only the layer's own light to
// make the fringe of, so on something thinner than the separation there is nothing left in the
// middle: a purple line becomes a red line and a blue one. And if the layer above covers one side
// of it, as the bars cover their rim, only one of the two is seen. With `keep` the layer is drawn
// where it was, over the separated copies, and those take on some of its colour as well. At 1 a
// picture without holes is itself again, and a line is itself with a glow of its own colour.
//
// SIDEWAYS IS FOR WHAT STANDS UPRIGHT. A spectrum is at the bottom of the picture, so from there
// the radius is mostly up and down, and the red goes along the top of every bar. Without the
// vertical part of it the tops slide along themselves, which is not seen, and only the sides of the
// bars get a fringe. Still away from the centre and not all one way, so that a mirrored spectrum
// stays mirrored.
//
// SEPARATION IS A FRACTION OF CANVAS HEIGHT, turned into pixels by the QML, for
// the same reason the blur radii are: the exported 4K frame has to match the
// preview.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // Half the distance between the red and blue samples, in PIXELS.
    float splitPx;
    // The source item's size in pixels: the pixel-to-uv step and the circle's
    // aspect correction both come from it.
    vec2 texSize;
    vec2 maskCentre;
    float maskRadius;
    float maskSoft;
    float maskInvert;
    float maskOn;
    // How far each colour is streaked, as a share of splitPx. 0 is the three copies.
    float smear;
    // How much of the layer's own colour stays. 0 is the plain separation.
    float keep;
    // How solid the separated copies are. 1 is the plain separation, 0 is the layer without any.
    float strength;
    // 1 to pull along the width only.
    float sideways;
};

layout(binding = 1) uniform sampler2D source;

/// Identical to blur_separable.frag's, deliberately: the two passes must agree
/// on the mask to the last fragment, or the edge of the sharp region would show
/// up twice in slightly different places.
float maskAmount(vec2 uv)
{
    if (maskOn < 0.5)
        return 1.0;

    float aspect = texSize.x / max(texSize.y, 1.0);
    vec2 d = vec2((uv.x - maskCentre.x) * aspect, uv.y - maskCentre.y);
    float soft = max(maskSoft * maskRadius, 1e-4);
    float m = 1.0 - smoothstep(maskRadius - soft, maskRadius + soft, length(d));
    return maskInvert > 0.5 ? 1.0 - m : m;
}

// Samples per side of each streak, cut where the weight has fallen to exp(-2), as in
// blur_separable.frag.
const int kTaps = 12;

/// The average of a streak of `reach` around `uv`, weighted to its middle.
vec4 streak(vec2 uv, vec2 reach)
{
    vec4 sum = texture(source, uv);
    float total = 1.0;
    for (int i = 1; i <= kTaps; ++i) {
        float t = float(i) / float(kTaps);
        float w = exp(-2.0 * t * t);
        sum += (texture(source, uv + reach * t) + texture(source, uv - reach * t)) * w;
        total += 2.0 * w;
    }
    return sum / total;
}

void main()
{
    vec2 uv = qt_TexCoord0;
    vec4 own = texture(source, uv);
    vec4 centre = own;

    float amount = splitPx * maskAmount(uv);
    if (amount < 0.01) {
        fragColor = centre * qt_Opacity;
        return;
    }

    // Radial direction worked out in PIXELS, where the axes are the same scale,
    // so no aspect correction is needed and the offset is the same number of
    // pixels in every direction.
    vec2 origin = maskOn > 0.5 ? maskCentre : vec2(0.5);
    vec2 fromCentre = (uv - origin) * texSize;
    float dist = length(fromCentre);
    // Exactly at the centre there is no radial direction; the separation is zero
    // there anyway, so any direction does.
    vec2 dir = dist > 0.0001 ? fromCentre / dist : vec2(0.0);
    // The full distance nearly everywhere, and not the radius with its height left out: that is
    // hardly anything for the bars in the middle. It turns round over a twentieth of the height to
    // either side of the centre, or there would be a seam there.
    if (sideways > 0.5)
        dir = vec2(clamp(fromCentre.x / (0.05 * texSize.y), -1.0, 1.0), 0.0);
    vec2 offset = dir * amount / texSize;

    vec4 outer;
    vec4 inner;
    if (smear * amount < 0.5) {
        outer = texture(source, uv + offset);
        inner = texture(source, uv - offset);
    } else {
        vec2 reach = offset * smear;
        outer = streak(uv + offset, reach);
        centre = streak(uv, reach);
        inner = streak(uv - offset, reach);
    }

    // All three samples are premultiplied, so taking one channel from each is
    // taking colour*alpha from each -- which is what makes the fringe fade out
    // with the layer's own edge instead of smearing opaque colour past it. The
    // alpha is the widest of the three, so the shifted channels are not clipped
    // against a silhouette that no longer covers them.
    vec4 split = vec4(outer.r, centre.g, inner.b,
                      max(centre.a, max(outer.a, inner.a)));
    if (strength < 1.0)
        split = mix(own, split, strength);
    if (keep > 0.0) {
        // The copies as they are beside the layer: the red one has all of its red and `keep` of
        // the rest, the blue one the same with blue. The larger of the two and not the sum, or
        // where they overlap would be brighter than the layer is.
        vec4 fringe = vec4(max(outer.rgb * vec3(1.0, keep, keep),
                               inner.rgb * vec3(keep, keep, 1.0)),
                           max(outer.a, inner.a)) * strength;
        // The layer over them, premultiplied: the fringe is seen only where the layer is not. Back
        // sooner than the fringe loses its red and blue, so that halfway is the layer's colour with
        // a fringe beside it, and not one mixture of the two all over.
        split = mix(split, own + fringe * (1.0 - own.a), keep * (2.0 - keep));
    }
    fragColor = split * qt_Opacity;
}
