/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Wave mesh fragment stage, ported from linkev/PlayStation-3-XMB (MIT).
 *
 * The wave is white; only its alpha varies, driven by how edge-on the surface
 * is. That is what produces the PS3's wide, soft, translucent ribbons rather
 * than drawn lines — and it matches a capture of the real XMB, where the
 * ribbons' excess over the background is near-neutral (+69,+63,+66 of 255)
 * rather than tinted.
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
  vec4 ffdScale1;
  vec4 ffdScale2;
  vec4 ffdOffset;
  vec4 waveParams;
  vec4 waveParams2;
  vec4 perturbParams;
  vec4 shading;        // opacity, brightness, fresnelPower, fresnelScale
  vec4 extra;          // waveOffsetY, unused
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 FragColor;

void main() {
  float opacity = pc.shading.x;
  float brightness = pc.shading.y;
  float fresnelPower = pc.shading.z;
  float fresnelScale = pc.shading.w;

  /* The surface normal comes from screen-space derivatives, so the mesh needs
   * no normal attribute and the displacement can change every frame freely. */
  vec3 dx = dFdx(vPos);
  vec3 dy = dFdy(vPos);
  vec3 N = normalize(cross(dx, dy));

  float F = fresnelScale * pow(max(1.0 + dot(vec3(0.0, 0.0, -1.0), N), 0.0), fresnelPower);
  FragColor = vec4(vec3(1.0), clamp(F * opacity * brightness, 0.0, 1.0));
}
