/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Wave mesh vertex stage, ported from linkev/PlayStation-3-XMB (MIT).
 *
 * The reference samples the spline displacement field from a texture here. We
 * sample it on the CPU instead and hand the result in as a vertex attribute:
 * the mesh is a fixed grid, so every sample position is known ahead of time,
 * and that removes the descriptor set, sampler and per-frame image transition
 * without changing the maths.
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
  vec4 ffdScale1;      // xyz + time
  vec4 ffdScale2;      // xyz + flowSpeed
  vec4 ffdOffset;      // xyz + timeStep
  vec4 waveParams;     // cosAmp, bias, heightScale, softClip
  vec4 waveParams2;    // tension, length, damping, spacing
  vec4 perturbParams;  // perturbation, perturbationScale, ffdYAmp, ffdZAmp
  vec4 shading;        // opacity, brightness, fresnelPower, fresnelScale
  vec4 extra;          // waveOffsetY, unused
} pc;

/* aPos is the grid position in [-1,1]; aDisp carries the CPU-sampled spline
 * field: .x at this vertex, .y at the scrolled uv the reference uses for the
 * z-detail sample. */
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aDisp;

layout(location = 0) out vec3 vPos;

void main() {
  float uTime = pc.ffdScale1.w;
  float flowSpeed = pc.ffdScale2.w;
  float timeStep = pc.ffdOffset.w;

  float waveCosAmp = pc.waveParams.x;
  float waveBias = pc.waveParams.y;
  float waveHeightScale = pc.waveParams.z;
  float waveSoftClip = pc.waveParams.w;

  float tension = pc.waveParams2.x;
  float splineLength = pc.waveParams2.y;
  float damping = pc.waveParams2.z;
  float spacing = pc.waveParams2.w;

  float perturbation = pc.perturbParams.x;
  float perturbationScale = pc.perturbParams.y;
  float ffdYAmp = pc.perturbParams.z;
  float ffdZAmp = pc.perturbParams.w;

  vec3 p = vec3(aPos.x, aDisp.x, aPos.y);

  vec3 ffd1 = p * pc.ffdScale1.xyz + pc.ffdOffset.xyz;
  vec3 ffd2 = p * pc.ffdScale2.xyz + pc.ffdOffset.xyz;
  p.y += sin(ffd1.x + uTime * flowSpeed) * ffdYAmp;
  p.z += cos(ffd2.z + uTime * flowSpeed) * ffdZAmp;

  float baseWave = cos(p.x * 2.0 - uTime * 0.5 * timeStep) * waveCosAmp + waveBias;
  baseWave *= (1.0 - damping);
  baseWave += tension * sin(p.x * splineLength + uTime * flowSpeed * timeStep * 0.25);

  float structured = perturbation * perturbationScale * (
    sin((p.x * splineLength * 6.0 + p.z * 0.5) * spacing * 0.01 + uTime * flowSpeed * timeStep * 0.7) * 0.5 +
    sin((p.x * splineLength * 10.0 - p.z * 0.8) * spacing * 0.005 - uTime * flowSpeed * timeStep * 0.35) * 0.25
  );

  float totalWave = (baseWave + structured) * waveHeightScale;
  /* Soft clip keeps the crests from spiking once several terms line up. */
  totalWave = waveSoftClip * tanh(totalWave / max(waveSoftClip, 1e-4));
  p.y -= totalWave;

  p.z -= aDisp.y;

  /* No projection matrix: the reference draws straight in clip space, which is
   * what gives the wave its flat, wide, almost-orthographic look. Vulkan's y
   * axis points the opposite way to GL's, so flip it here. */
  /* The console's wave sits lower than the mesh's natural centre; measured
   * against a capture it is centred near 0.69 of screen height. */
  gl_Position = vec4(p.x, -(p.y + pc.extra.x), 0.0, 1.0);
  vPos = p;
}
