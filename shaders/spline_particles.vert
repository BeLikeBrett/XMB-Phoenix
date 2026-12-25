/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Sparkle particles, ported from linkev/PlayStation-3-XMB (MIT).
 *
 * Each particle is one point sprite driven entirely by a three-component seed:
 * it drifts horizontally by wrapping fract(), rides a sine vertically, and
 * twinkles by beating two sines against each other. Nothing is simulated, so
 * there is no per-frame CPU work and no state to keep.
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

layout(location = 0) in vec3 aSeed;
layout(location = 0) out float vAlpha;

void main() {
  float uTime = pc.params.x;
  float flowSpeed = pc.params.y;
  float ratio = pc.params.z;
  float ptSizeBase = pc.params2.x;
  float ptSizeVar = pc.params2.y;
  float offsetY = pc.params2.z;

  gl_PointSize = aSeed.z * ptSizeVar + ptSizeBase;

  float time = uTime * flowSpeed;
  float x = fract(time * (aSeed.x - 0.5) / 15.0 + aSeed.y * 50.0) * 2.0 - 1.0;
  float y = sin(sign(aSeed.y) * time * (aSeed.y + 1.5) / 4.0 + aSeed.x * 100.0)
          / ((6.0 - aSeed.x * 4.0 * aSeed.y) / ratio);

  float opVar = mix(
    sin(time * (aSeed.x + 0.5) * 12.0 + aSeed.y * 10.0),
    sin(time * (aSeed.y + 1.5) * 6.0 + aSeed.x * 4.0),
    y * 0.5 + 0.5) * aSeed.x + aSeed.y;
  vAlpha = opVar * opVar * (1.0 - fract(aSeed.x + time * 0.00285));

  /* Vulkan's y axis is inverted relative to GL's. The offset raises the whole
   * field: the console centres its sparkles above the middle of the screen,
   * not on it. */
  gl_Position = vec4(x, -y + offsetY, 0.0, 1.0);
}
