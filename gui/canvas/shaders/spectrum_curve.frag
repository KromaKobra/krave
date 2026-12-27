// A spectrum as one filled outline: a curve, bars that flow out of the ground, or bars with
// round corners.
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
// FLUID BARS are a distance field: how far a fragment is from the nearest bar and from the
// ground, joined with a rounded corner. The ground is the curve above, turned down by `melt`,
// so it swells where the bars are tall and they grow out of a slope and not off a flat edge.
//
// ROUND BARS are a distance too, to the nearest of a row that has no ground. Their width is a
// share of the slot, and a slot is as long as the arc is this far out, so they taper. Once they
// touch they are one shape: a flat top at each bar's middle, and one step between two of those.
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
    // 0 the curve, 1 fluid bars. The rest is for those: how much of its slot a bar fills, and
    // how far the ground follows them, 0..1.
    float fluid;
    float barWidth;
    float melt;
    // 1 for round bars, and the radius of their corners. `barWidth` is for these as well.
    float rounded;
    float corner;
};

/// One texel per bar, its level in two bytes: eight bits of height are steps on a tall bar. The
/// third is 0 for a bar that is not drawn.
layout(binding = 1) uniform sampler2D levels;

const float kTau = 6.28318530718;

float levelOf(float bar)
{
    // Past either end of a row the last bar goes on. A ring has no ends.
    float i = form > 1.5 ? mod(bar, barCount) : clamp(bar, 0.0, barCount - 1.0);
    vec2 bytes = texture(levels, vec2((i + 0.5) / barCount, 0.5)).rg;
    return bytes.r + bytes.g / 255.0;
}

/// How high bar `bar` stands at `level`, or -1 where there is none: left out, or past an end.
float drawnTip(float bar, float level)
{
    if (bar < 0.0 || bar > barCount - 1.0
        || texture(levels, vec2((bar + 0.5) / barCount, 0.5)).b < 0.5)
        return -1.0;
    return max(1.0, restLength + (fullLength - restLength) * level);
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

/// Where `a` and `b` meet, a rounded corner of radius `r`. Both are distances, below 0 inside.
float joined(float a, float b, float r)
{
    return max(r, min(a, b)) - length(max(vec2(r - a, r - b), 0.0));
}

/// Where a bar's tip is drawn, for one standing on ground `ground` high. One no taller than the
/// ground would still round the corner between them, and leave a row of beads along a silent
/// spectrum. So it starts from `sunk` below, half a slot, and has caught up one slot above it.
float tipOf(float level, float ground, float sunk)
{
    float tip = restLength + (fullLength - restLength) * level;
    float behind = 1.0 - clamp(0.5 * (tip - ground) / sunk, 0.0, 1.0);
    return tip - sunk * behind * behind;
}

/// How far outside the fluid shape a fragment is, `up` from the base line and `f` of the way
/// from bar `i` to the next. `l` has the levels of the two and of one more on either side. The
/// ground is the curve, `ground` high here and climbing by `slope`.
float fluidDistance(float i, float f, float up, float slot, vec4 l, float ground, float slope)
{
    float halfBar = 0.5 * slot * clamp(barWidth, 0.05, 1.0);
    // Half the gap, so that the corners of two neighbours meet in one round valley.
    float corner = max(0.5 * slot - halfBar, 0.25);
    float sunk = halfBar + corner;

    // The ground at either bar and half way between: the same spline, where it is simple.
    float swell = (fullLength - restLength) * melt;
    float under0 = restLength + swell * dot(l, vec4(1.0, 4.0, 1.0, 0.0)) / 6.0;
    float under1 = restLength + swell * dot(l, vec4(0.0, 1.0, 4.0, 1.0)) / 6.0;
    float between = restLength + swell * dot(l, vec4(1.0, 23.0, 23.0, 1.0)) / 48.0;
    float tip0 = tipOf(l.y, under0, sunk);
    float tip1 = tipOf(l.z, under1, sunk);

    bool has0 = form > 1.5 || i >= 0.0;
    bool has1 = form > 1.5 || i + 1.0 <= barCount - 1.0;
    float bars = 1e6;
    if (has0) {
        vec2 q = vec2(f * slot, up - (tip0 - halfBar));
        bars = min(bars, (q.y > 0.0 ? length(q) : abs(q.x)) - halfBar);
    }
    if (has1) {
        vec2 q = vec2((1.0 - f) * slot, up - (tip1 - halfBar));
        bars = min(bars, (q.y > 0.0 ? length(q) : abs(q.x)) - halfBar);
    }

    // Between two bars that both stand clear of it the ground is level, or the valley there
    // would be a slanted notch. The step that makes from one valley to the next is inside a bar.
    float level = 0.0;
    if (has0 && has1) {
        float clear = min(tip0 - max(under0, between), tip1 - max(under1, between));
        level = smoothstep(0.0, 1.0, clear / sunk);
    }
    float climb = slope * (1.0 - level);
    float d = (up - mix(ground, between, level)) / sqrt(1.0 + climb * climb);
    return joined(d, bars, corner);
}

/// How far outside a bar `tip` high a fragment is, `x` from its middle and `up` from the base
/// line. It has no bottom: `main` cuts it off there, and leaves it square.
float barDistance(float x, float up, float tip, float halfBar)
{
    float r = min(corner, min(halfBar, tip));
    vec2 q = vec2(abs(x) - halfBar + r, up - tip + r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

/// How far outside a step a fragment is, from a bar `hi` high down to one `lo` high. `x` is
/// measured from the tall one's side, towards the short one. Both corners have the one radius, so
/// that where the step is too low for a quarter turn each, two shorter arcs still meet in a soft S.
float stepDistance(float x, float up, float hi, float lo, float r)
{
    float drop = hi - lo;
    if (drop >= 2.0 * r) {
        vec2 q = vec2(x + r, up - hi + r);
        float tall = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
        return joined(tall, up - lo, r);
    }
    // How far to either side of x = 0 the S reaches.
    float a = sqrt(max(r * drop - 0.25 * drop * drop, 0.0));
    if (x < -a)
        return up - hi;
    if (x > a)
        return up - lo;
    // Two discs, one filling the tall bar's corner and one keeping the short one's clear. Each
    // side has its own, but for what lies past the middle of that: there the outline is the other
    // disc's. Asked of its own, a step of nearly two corners would come out as close to the edge
    // all the way up and down its side, which is a faint line in the sky and one in the bars.
    float full = length(vec2(x + a, up - hi + r)) - r;
    float clear = r - length(vec2(x - a, up - lo - r));
    if (x < 0.0)
        return up > hi - r ? full : clear;
    return up < lo + r ? clear : full;
}

/// Whether round bars touch, and are one shape.
bool touching(vec2 tips)
{
    return barWidth >= 1.0 && min(tips.x, tips.y) >= 0.0;
}

/// How much of a fragment that far outside a shape is covered by it, `px` being its size.
float coverAt(float outside, float px)
{
    return clamp(0.5 - outside / px, 0.0, 1.0);
}

/// How much of a fragment the row covers, `f` of the way from one bar to the next. `tips` has how
/// high the two stand, below 0 for one that is not drawn.
float roundedCover(float f, float up, float slot, vec2 tips, float px)
{
    // Never under a pixel wide, as in BarLayerView. Past two slots a bar would reach over the
    // middle of the next, and there only the nearest two are asked.
    float halfBar = max(0.5 * slot * clamp(barWidth, 0.05, 2.0), 0.5);
    if (touching(tips)) {
        // Two slots wide, a bar covers its neighbours up to their middles, where the next pair
        // is asked instead. A side there would be a soft edge with nothing behind it: a crack.
        if (barWidth >= 2.0)
            return coverAt(up - max(tips.x, tips.y), px);
        // The inside corner has the room from the tall one's side to the short one's middle.
        // Not quite 0 where there is none, or nothing would soften the edge.
        float r = max(min(corner, slot - halfBar), 0.01);
        float fromTall = (tips.x >= tips.y ? f : 1.0 - f) * slot;
        return coverAt(stepDistance(fromTall - halfBar, up, max(tips.x, tips.y),
                                    min(tips.x, tips.y), r), px);
    }
    // Both and not the nearer one: across a gap thinner than a pixel, that has some of either in
    // it, and would come out too dark. A small preview is full of those and the video is not.
    float cover = 0.0;
    if (tips.x >= 0.0)
        cover += coverAt(barDistance(f * slot, up, tips.x, halfBar), px);
    if (tips.y >= 0.0)
        cover += coverAt(barDistance((1.0 - f) * slot, up, tips.y, halfBar), px);
    return min(cover, 1.0);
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

    if (fluid > 0.5) {
        float ground = max(1.0, restLength + reach * level * melt);
        inside = -fluidDistance(i, f, mirrored > 0.5 ? abs(away) : away, stretch / barCount,
                                vec4(a, b, c, d), ground, slope * melt);
    }

    float cover = coverAt(-inside, px);
    float t = barCount > 1.0 ? clamp(s / (barCount - 1.0), 0.0, 1.0) : 0.0;
    if (rounded > 0.5) {
        vec2 tips = vec2(drawnTip(i, b), drawnTip(i + 1.0, c));
        cover = roundedCover(f, mirrored > 0.5 ? abs(away) : away, stretch / barCount, tips, px);
        if (touching(tips)) {
            level = mix(b, c, smoothstep(0.0, 1.0, f));
        } else {
            // A bar is one colour all over: its own, up to where the next one's begins.
            float next = tips.x < 0.0 ? 1.0 : tips.y < 0.0 ? 0.0 : step(0.5, f);
            level = mix(b, c, next);
            t = barCount > 1.0 ? (i + next) / (barCount - 1.0) : 0.0;
        }
    }

    if (mirrored < 0.5)
        cover *= clamp(away / px + 0.5, 0.0, 1.0);
    // Not round bars, which have sides of their own and may reach past the end of the row.
    if (form < 1.5 && rounded < 0.5)
        cover *= clamp(min(u, 1.0 - u) * stretch / px + 0.5, 0.0, 1.0);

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
