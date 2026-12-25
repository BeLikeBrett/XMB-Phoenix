#version 450

/* Puts the finished console picture on the screen. The console worked in screen
 * values throughout, so where the target encodes on write they are taken back to
 * light first; that way they come out as they went in. */
layout(location = 0) out vec4 out_color;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(push_constant) uniform Push { float decode; } pc;

void main() {
    vec3 c = texelFetch(picture, ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 light = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    out_color = vec4(pc.decode > 0.5 ? light : c, 1.0);
}
