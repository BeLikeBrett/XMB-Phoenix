/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * The XMB's ribbons, as layered sine bands.
 *
 * Ported from the widely-used Shadertoy XMB shader (shadertoy.com/view/7slcWj),
 * by way of Doprez's Stride translation
 * (gist.github.com/Doprez/a216881a4db49e2e327258b531e706d2). This is the
 * recreation most XMB wallpapers use, and it was chosen over reverse-engineered
 * geometry because it simply looks right.
 *
 * Each ribbon is a horizontal sine line. A pixel lights up according to its
 * distance from that line, through a smoothstep raised to a high exponent
 * (15-23), which is what gives a bright core with a fast, soft falloff instead
 * of a drawn stroke. `dir` widens the falloff on one side only, so a ribbon is
 * asymmetric — sharp on one edge, trailing on the other — which is the shape
 * the XMB actually has. Seven of them at different speeds, frequencies and
 * amplitudes sum additively, so crossings brighten and the gaps stay empty.
 *
 * This replaces a displaced mesh. That mesh was a real port of the console's
 * spline pipeline, but flat in clip space and unable to fold over itself, so it
 * could only ever produce a uniform veil: measured p99/p50 contrast 2.6 against
 * the console's 38.9. Grouping its rows into ribbons, and raymarching an SDF
 * sheet, both scored better and looked worse. The lesson recorded in
 * docs/research/IMPLEMENTATION-NOTES.md is that the metric could not judge this.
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
  vec4 p0;   // time, widthFactor, intensity, centreY
  vec4 p1;   // speed, frequency, amplitude, tint
  vec4 p2;
  vec4 p3;
  vec4 p4;
  vec4 p5;
  vec4 p6;
  vec4 p7;
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 FragColor;

/* One ribbon. `width` is its half-thickness, `exponent` how hard it falls off,
 * `dir` which side trails. */
/* `spatial` is how many wave periods the ribbon shows across the screen;
 * `speed` is how fast it flows. The reference conflates them into one
 * "frequency" that only ever multiplies the time term, which leaves every
 * ribbon a near-straight line drifting up and down — its per-ribbon multipliers
 * are 0.2 to 0.6, so applied spatially they give under a radian across the
 * whole width. They have to be separate numbers. */
float calc_sine(vec2 uv, float speed, float spatial, float amplitude,
                float shift, float offset, float width, float exponent, bool dir)
{
  float t = pc.p0.x;
  float widthFactor = pc.p0.y;

  float angle = t * speed * -1.0 + (shift + uv.x * spatial) * 2.0;
  float y = sin(angle) * amplitude + offset;
  float diffY = y - uv.y;
  float dsqr = distance(y, uv.y);
  if (dir && diffY > 0.0) {
    dsqr = dsqr * 4.0;
  } else if (!dir && diffY < 0.0) {
    dsqr = dsqr * 4.0;
  }
  return pow(smoothstep(width * widthFactor, 0.0, dsqr), exponent);
}

void main() {
  float speed = pc.p1.x;
  float frequency = pc.p1.y;
  float amplitude = pc.p1.z;
  float intensity = pc.p0.z;
  float centre = pc.p0.w;

  vec2 uv = vec2(vUV.x, vUV.y - (centre - 0.5));

  /* The seven ribbons, verbatim from the reference: three broad ones falling
   * one way and four finer ones falling the other. */
  float a = 0.0;
  /* speed, spatial, amplitude, shift, offset, width, exponent, trailing side.
   * Speeds and amplitudes are the reference's; the spatial frequencies are
   * spread around 1 so the ribbons cross rather than running parallel. */
  a += calc_sine(uv, speed*0.20, frequency*0.92, amplitude*1.00, 0.00, 0.56, 0.10, 15.0, false);
  a += calc_sine(uv, speed*0.40, frequency*1.00, amplitude*0.80, 0.35, 0.52, 0.10, 17.0, false);
  a += calc_sine(uv, speed*0.30, frequency*1.08, amplitude*0.70, 0.70, 0.48, 0.05, 23.0, false);
  a += calc_sine(uv, speed*0.10, frequency*0.88, amplitude*0.85, 0.15, 0.44, 0.10, 17.0, true);
  a += calc_sine(uv, speed*0.30, frequency*0.96, amplitude*0.60, 0.55, 0.40, 0.10, 17.0, true);
  a += calc_sine(uv, speed*0.50, frequency*1.04, amplitude*0.50, 0.90, 0.36, 0.05, 23.0, true);
  a += calc_sine(uv, speed*0.20, frequency*1.12, amplitude*0.90, 0.25, 0.60, 0.20, 15.0, true);

  /* White, and only white: the console's wave is neutral (its own contribution
   * measures RGB 1.000/0.990/0.967 over 77k bright pixels) and only reads blue
   * because it composites over a blue background. */
  FragColor = vec4(vec3(1.0), clamp(a * intensity, 0.0, 1.0));
}
