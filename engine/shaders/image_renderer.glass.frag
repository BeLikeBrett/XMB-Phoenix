#version 450

layout(location = 0) out vec4 FragColor;

layout(push_constant) uniform PushConsts {
    mat4 matrix; // unused here, kept for layout parity
    vec4 color;
    uint index;   // unused here for glass variant
} pc;

layout(set = 0, binding = 0) uniform sampler2D uIcon;

layout(location = 0) in vec2 vUV;

/*
 * Lit glass for flat icon art.
 *
 * What this replaced: a radial blur plus chromatic dispersion, which softened
 * the icon and did nothing else. It was the wrong tool for the XMB — the
 * console's icons are not blurry, they are *moulded*, and blurring a crisp
 * glyph only ever loses information.
 *
 * The problem it solves: the icon art available to us is a flat silhouette —
 * one alpha value across the whole glyph, no interior shading whatsoever
 * (measured: luminance p25 238.3, p75 239.0 across the shape). The console's
 * are lit: bright along the top, falling away toward the bottom, with a
 * highlight on the upper edge. That interior range is the entire "glassy"
 * difference, and it is worth about 4x in effective alpha from one side of a
 * glyph to the other.
 *
 * How this gets it without new art: the alpha channel is the only shape
 * information there is, so treat it as a height field. Blurring alpha turns a
 * hard-edged silhouette into a smooth dome — zero outside, rising through the
 * edge, flat across the middle — and the *gradient* of that dome is a surface
 * normal. Light that normal and the flat glyph becomes a rounded, moulded one
 * that catches light along its top edge, follows its own outline rather than a
 * canvas-space ramp, and does so at whatever resolution it is drawn.
 *
 * The alternative was baking a vertical gradient into the PNGs offline. This is
 * better on three counts: it follows each glyph's actual shape instead of
 * assuming a top-to-bottom ramp, it costs nothing at asset-build time, and it
 * cannot clip, because the lighting is applied after the alpha rather than
 * multiplied into it.
 */

const int   BLUR_TAPS   = 12;     // ring samples for the height field
const float BLUR_RADIUS = 0.055;  // in UV; ~7 texels of a 128px icon
const float BEVEL       = 2.6;    // how strongly the dome curves
const float AMBIENT     = 0.62;   // the unlit floor, so nothing goes black
const float DIFFUSE     = 0.55;
const float SPEC_POWER  = 18.0;
const float SPEC_GAIN   = 0.85;
const float RIM_GAIN    = 0.30;

// Light from above and slightly in front, matching the console's top-lit look.
const vec3 LIGHT = vec3(0.0, -0.72, 0.70);

float heightAt(vec2 uv) {
    // A ring blur of the alpha channel. Cheap, and smooth enough at this size:
    // what matters is that it is monotonic from edge to interior, not that it
    // is a mathematically exact distance field.
    float h = texture(uIcon, uv).a;
    for(int i = 0; i < BLUR_TAPS; ++i) {
        float a = 6.2831853 * float(i) / float(BLUR_TAPS);
        vec2 off = vec2(cos(a), sin(a)) * BLUR_RADIUS;
        h += texture(uIcon, uv + off).a;
        h += texture(uIcon, uv + off * 0.5).a;
    }
    return h / (1.0 + 2.0 * float(BLUR_TAPS));
}

void main() {
    vec4 base = texture(uIcon, vUV);
    if(base.a <= 0.003) {
        discard;
    }

    // Central difference on the height field gives the slope of the dome.
    float e = BLUR_RADIUS * 0.55;
    float hx = heightAt(vUV + vec2(e, 0.0)) - heightAt(vUV - vec2(e, 0.0));
    float hy = heightAt(vUV + vec2(0.0, e)) - heightAt(vUV - vec2(0.0, e));
    vec3 n = normalize(vec3(-hx * BEVEL, -hy * BEVEL, 1.0));

    vec3 l = normalize(LIGHT);
    float diffuse = max(dot(n, l), 0.0);

    // Specular along the top edge, where the dome turns over.
    vec3 view = vec3(0.0, 0.0, 1.0);
    float spec = pow(max(dot(reflect(-l, n), view), 0.0), SPEC_POWER) * SPEC_GAIN;

    // A Fresnel-ish rim, brightest where the surface faces away from the viewer,
    // which is what gives glass its lit outline.
    float rim = pow(1.0 - max(n.z, 0.0), 2.0) * RIM_GAIN;

    float lightness = AMBIENT + DIFFUSE * diffuse + spec + rim;

    vec3 col = base.rgb * lightness;
    FragColor = vec4(col * pc.color.rgb, base.a * pc.color.a);
}
