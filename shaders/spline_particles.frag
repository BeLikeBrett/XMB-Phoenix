/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Sparkle particles, ported from linkev/PlayStation-3-XMB (MIT).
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

#version 450

layout(push_constant) uniform Push {
  vec4 params;   // time, flowSpeed, ratio, opacity
  vec4 params2;  // sizeBase, sizeVar, pad, pad
} pc;

layout(location = 0) in float vAlpha;
layout(location = 0) out vec4 FragColor;

void main() {
  float particleOpacity = pc.params.w;

  /* Round the square point sprite off into a soft dot. */
  vec2 c = gl_PointCoord * 2.0 - 1.0;
  float d = dot(c, c);
  if(d > 1.0) discard;

  float sparkle = (1.0 - d) * (1.0 - d);
  float a = vAlpha * particleOpacity * sparkle;

  /* Additive: the blend is ONE/ONE, so the colour carries the intensity and
   * alpha is unused. */
  FragColor = vec4(vec3(clamp(a, 0.0, 1.0)), 1.0);
}
