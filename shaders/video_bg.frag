/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Draws the recorded console background, optionally sharpened.
 *
 * Placement: the recording is a crop of the console's frame, not a whole one --
 * the crossbar icons forced it -- so `rect` says where that crop sits. The
 * default is the whole screen; see docs/research/RESEARCH.md §9.1 for why, and for what
 * placing it properly would cost. Outside the crop the sampler clamps and the
 * edge is averaged along its length, so a continuation fades rather than
 * drawing a hard streak.
 *
 * Sharpening: the shell shows the file's pixels exactly, so anything soft is
 * soft in the file -- two generations of HEVC over a diffuse wave. Sharpening
 * here rather than in the file costs no encode generation, no disk, and can be
 * retuned without re-rendering hours of video.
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
  vec2 offset;      // where the recording's top-left sits, in screen UV
  vec2 scale;       // how much of the screen the recording covers
  float sharpness;  // 0 = off
  float pad;
} pc;

layout(binding = 0) uniform sampler2D videoImage;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 FragColor;

/* How fast the edge continuation blurs with distance from the crop, and how
 * far that blur is allowed to grow, both in crop-heights. */
const float blur_rate = 0.5;
const float blur_max = 0.10;
const int taps = 5;

/* Below this much local contrast, in 0-1 units, a neighbourhood is treated as
 * noise and left alone; sharpening fades in over the range above it.
 *
 * CAS measures contrast as a *ratio*, so a one-level wobble in near-flat dark
 * sky looks as significant to it as a real edge and gets amplified into a
 * visible speck. The re-centred captures seed exactly that: their synthesised
 * sky carries residual grain lifted from the bottom of the same frame.
 *
 * The 3x3 neighbourhood alone cannot separate the two, because the ribbons are
 * smooth enough that their 3x3 contrast looks like grain. What separates them
 * is *coherence*: grain is isolated pixels, a ribbon edge is sustained across
 * several. So the gate measures range over a wider sparse probe -- the 3x3 plus
 * a ring at radius 2-3, 17 taps. Measured on the shipped file
 * (docs/research/RESEARCH.md §9.4): a 3-level floor holds the top-of-screen speck count
 * to 1.2-1.5x the source's own, where ungated CAS multiplied it by 116.
 * 3/255 = 0.0118, fading in to 6/255. */
const float noise_floor = 0.0118;
const float noise_knee  = 0.0235;

/* AMD FidelityFX Contrast Adaptive Sharpening, with an absolute noise floor.
 *
 * Chosen over an unsharp mask because it is adaptive: the boost is scaled by
 * how much headroom the local neighbourhood has, so flat gradient gets left
 * alone while the sparkle stars and ribbon edges get the contrast. That is the
 * right bias for this content -- an unsharp mask with enough strength to make
 * the stars pop would also ring the ribbons and lift compression noise out of
 * the sky. */
vec3 sharpen(vec2 uv) {
  vec3 a = textureOffset(videoImage, uv, ivec2(-1, -1)).rgb;
  vec3 b = textureOffset(videoImage, uv, ivec2( 0, -1)).rgb;
  vec3 c = textureOffset(videoImage, uv, ivec2( 1, -1)).rgb;
  vec3 d = textureOffset(videoImage, uv, ivec2(-1,  0)).rgb;
  vec3 e = texture(videoImage, uv).rgb;
  vec3 f = textureOffset(videoImage, uv, ivec2( 1,  0)).rgb;
  vec3 g = textureOffset(videoImage, uv, ivec2(-1,  1)).rgb;
  vec3 h = textureOffset(videoImage, uv, ivec2( 0,  1)).rgb;
  vec3 i = textureOffset(videoImage, uv, ivec2( 1,  1)).rgb;

  vec3 mn = min(min(min(d, e), min(f, b)), h);
  mn += min(min(mn, a), min(min(c, g), i));
  vec3 mx = max(max(max(d, e), max(f, b)), h);
  mx += max(max(mx, a), max(max(c, g), i));

  /* Headroom either side of the neighbourhood, whichever is tighter. */
  vec3 amplitude = sqrt(clamp(min(mn, 2.0 - mx) / max(mx, 1e-4), 0.0, 1.0));
  vec3 w = amplitude * -(1.0 / mix(8.0, 5.0, clamp(pc.sharpness, 0.0, 1.0)));

  /* Gate on absolute local contrast over a wider probe, so isolated grain in
   * the near-flat sky is not amplified into specks while coherent ribbon edges
   * still are. Luma only -- chroma noise should not open the gate. */
  const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
  float l = dot(e, luma);
  float lo = l, hi = l;
  #define PROBE(X, Y) { float s = dot(textureOffset(videoImage, uv, ivec2(X, Y)).rgb, luma); \
                        lo = min(lo, s); hi = max(hi, s); }
  PROBE(-1, -1) PROBE( 0, -1) PROBE( 1, -1)
  PROBE(-1,  0)               PROBE( 1,  0)
  PROBE(-1,  1) PROBE( 0,  1) PROBE( 1,  1)
  PROBE(-3,  0) PROBE( 3,  0) PROBE( 0, -3) PROBE( 0,  3)
  PROBE(-2, -2) PROBE(-2,  2) PROBE( 2, -2) PROBE( 2,  2)
  #undef PROBE
  w *= smoothstep(noise_floor, noise_knee, hi - lo);

  return clamp((b * w + d * w + f * w + h * w + e) / (1.0 + 4.0 * w), 0.0, 1.0);
}

void main() {
  vec2 t = (vUV - pc.offset) / pc.scale;

  /* How far outside the crop this pixel is. Zero inside, so the recording is
   * untouched wherever it actually covers the screen. */
  float outside = length(max(abs(t - 0.5) - 0.5, vec2(0.0)));
  if(outside <= 0.0) {
    vec3 colour = pc.sharpness > 0.0
      ? sharpen(t)
      : texture(videoImage, t).rgb;
    FragColor = vec4(colour, 1.0);
    return;
  }

  /* Outside, the sampler clamps, which alone would draw the edge row as a hard
   * horizontal streak wherever a ribbon meets the boundary. Averaging along the
   * edge, by more the further out we are, turns that streak into the soft
   * falloff the wave already has. */
  float radius = min(outside * blur_rate, blur_max);
  vec3 sum = vec3(0.0);
  for(int i = -taps; i <= taps; ++i) {
    sum += texture(videoImage, vec2(t.x, t.y + radius * float(i) / float(taps))).rgb;
  }
  FragColor = vec4(sum / float(2 * taps + 1), 1.0);
}
