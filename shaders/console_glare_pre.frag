#version 450

/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
 *
 * Taken over into XMB Phoenix in December 2026 from OpenXMB 0.4.2-beta.4.2
 * (https://github.com/phenom64/OpenXMB), where it is called the firmware wave.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D u_Scene;

layout(push_constant) uniform Push {
    vec4 hdr; // x=exposure, y=white_sqr_rcp, z=0, w=column step
} pc;

void main() {
    // Averaged along the row: one tap per texel lets thin lines blink.
    vec3 glare = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec4 tap = texture(u_Scene, in_uv + vec2((float(i) - 1.5) * pc.hdr.w, 0.0));
        glare += 0.25 * tap.rgb * (tap.a * 8.0);
    }
    vec4 s = texture(u_Scene, in_uv);
    // Exact inverse Extended Reinhard -> linear luminance in A (round-trip err 5.3e-15)
    vec3 disc = (1.0 - s.rgb) * (1.0 - s.rgb) + 4.0 * pc.hdr.y * s.rgb;
    vec3 lin = (s.rgb - 1.0 + sqrt(max(disc, vec3(0.0)))) / max(2.0 * pc.hdr.y, 1e-6);
    float luma = dot(lin / max(pc.hdr.x, 1e-5), vec3(0.27, 0.67, 0.06));
    out_color = vec4(glare, luma);
}
