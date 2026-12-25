/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * The console's background is a two-stop linear gradient at a per-month angle,
 * smoothstepped along that direction. Colours come from the firmware's own .dds
 * resources; see src/render/ps3_spline.cppm and docs/research/RESEARCH.md §8.6.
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
  vec4 colorStart;   // rgb + tMin
  vec4 colorEnd;     // rgb + tSpan
  vec2 dir;
  float brightness;
  float pad;
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 FragColor;

/* The swapchain is _SRGB, so the hardware encodes on write and everything here
 * has to be linear. The .dds stops are sRGB bytes, so they are converted on the
 * CPU before they reach this shader. */
void main() {
  /* The console's gradient angle is measured with y running downwards. */
  vec2 uvYDown = vec2(vUV.x, 1.0 - vUV.y);
  float t = dot(uvYDown, pc.dir);
  float u = clamp((t - pc.colorStart.w) / max(pc.colorEnd.w, 1e-6), 0.0, 1.0);
  float g = u * u * (3.0 - 2.0 * u);
  vec3 color = mix(pc.colorStart.rgb, pc.colorEnd.rgb, g) * pc.brightness;
  FragColor = vec4(color, 1.0);
}
