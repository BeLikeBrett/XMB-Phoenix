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

layout(set = 0, binding = 0) uniform sampler2D u_Mip;

layout(push_constant) uniform Push {
    vec4 params; // x=weight, y=0, z=0, w=0
} pc;

void main() {
    out_color = vec4(texture(u_Mip, in_uv).rgb * pc.params.x, 0.0);
}
