/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
 *
 * The spline pipeline below is a port of the reverse-engineering work in
 * linkev/PlayStation-3-XMB (MIT, Copyright (c) 2025 Mart), which recovered the
 * structure of the PS3's own `spline.elf` with Ghidra. See docs/research/RESEARCH.md §8.6
 * for what in here is genuinely the console's and what is a stand-in.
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

module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

export module phoenix.render:ps3_spline;

import glm;

namespace render::ps3 {

/*
 * Structure recovered from the console's `spline.elf`: a 361-entry table of
 * vec4s, an eight-iteration kernel writing eight vectors per iteration at fixed
 * offsets, and a cubic B-spline basis whose coefficients are sixths.
 *
 * What is *not* recovered is the descriptor stream the console feeds the
 * kernel (`b380`, 0x2200 bytes) — it only exists at runtime, so it is
 * synthesised here. The motion is therefore PS3-shaped, not PS3-identical.
 */
export constexpr int table_entry_count = 0x169;   // 361
export constexpr int loop_iters = 8;
export constexpr int b380_size = 0x2200;
export constexpr int control_point_count = 28;

/* Displacement field resolution, as the reference implementation uses. */
export constexpr int field_width = 256;
export constexpr int field_height = 64;

export struct settings {
    float flow_speed = 0.18f;
    float tension = 0.12f;
    float damping = 0.0001f;
    float length = 0.306001f;
    float spacing = 407.658f;
    float time_step = 1.0f;

    float band_amplitude = 0.200f;
    float band_secondary_freq = 7.0f;
    float band_secondary_amp = 0.025f;

    float travel_speed1 = 0.25f;
    float travel_amp1 = 0.014f;
    float travel_speed2 = 0.15f;
    float travel_amp2 = 0.008f;

    float perturbation = 0.0998587f;
    float perturbation_scale = 0.07f;
    float wave_cos_amp = 0.09f;
    float wave_bias = -0.1f;
    float wave_height_scale = 0.5f;
    float wave_soft_clip = 0.22f;

    float pipeline_blend = 0.45f;
    float descriptor_strength = 0.7f;
    std::int32_t descriptor_seed = 1337;
    float descriptor_motion = 0.65f;
    float kernel_gain = 0.04f;
    float normalize_gain = 0.08f;
    float kernel_phase_step = 0.45f;
    float index_jitter = 0.006f;
    float temporal_smooth = 0.84f;

    /* The layered-sine ribbons (shaders/spline_wave.frag). Defaults are the
     * reference shader's own; centre_y places the band on screen. */
    float ribbon_speed = 1.0f;
    float ribbon_frequency = 1.15f;
    float ribbon_amplitude = 0.34f;
    float ribbon_width = 1.30f;
    float ribbon_intensity = 0.115f;
    float ribbon_centre_y = 0.47f;

    float fresnel_power = 4.0f;
    float fresnel_scale = 0.5f;
    /* The reference's 0.7 stacks ~100 overlapping mesh rows into a solid white
     * band. Fitted against a capture of the real XMB instead, where the
     * ribbons sit only about +69/255 above the background. */
    float opacity = 0.016f;
    float brightness = 0.98f;
    float z_detail_scale = 0.08f;

    glm::vec3 ffd_scale1{5.67726f, 1.00077f, 1.0f};
    glm::vec3 ffd_scale2{2.82755f, 1.27579f, 2.88782f};
    glm::vec3 ffd_offset{0.0f, -0.469999f, 0.0f};
    /* Shifts the whole wave down the screen. Fitted to a capture of the real
     * XMB, where the ribbons are centred around 0.69 of screen height rather
     * than the mesh's natural middle. */
    float wave_offset_y = -0.35f;
    float ffd_y_amp = 0.05f;
    float ffd_z_amp = 0.06f;
};

namespace detail {

constexpr std::array<float, 4> norm_a{0.39584f, -0.0052389996f, -0.58664495f, 0.189007f};
constexpr std::array<float, 4> norm_b{-0.003751f, -0.57536095f, 0.161975f, 0.417137f};
constexpr std::array<int, 4> r37_words{0x00, 0x11, 0x22, 0x33};

inline float fract(float v) { return v - std::floor(v); }

/* The reference uses GLSL's classic sin-hash; keep it bit-for-bit so the
 * synthesised descriptor stream matches. */
inline float hash01(float x) { return fract(std::sin(x) * 43758.5453123f); }

/* Cubic B-spline basis. The sixths are the `1/6` scalar (0x3E2A5556) found in
 * the console's basis-table constructor. */
inline std::array<float, 4> bspline_basis(float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return {
        (1.0f - 3.0f * t + 3.0f * t2 - t3) / 6.0f,
        (4.0f - 6.0f * t2 + 3.0f * t3) / 6.0f,
        (1.0f + 3.0f * t + 3.0f * t2 - 3.0f * t3) / 6.0f,
        t3 / 6.0f,
    };
}

inline float eval_spline(const std::array<float, control_point_count>& cp, float u) {
    constexpr int n = control_point_count - 3;
    const float s = std::clamp(u * static_cast<float>(n), 0.0f, static_cast<float>(n) - 1e-6f);
    const int seg = static_cast<int>(s);
    const auto b = bspline_basis(s - static_cast<float>(seg));
    return b[0] * cp[seg] + b[1] * cp[seg + 1] + b[2] * cp[seg + 2] + b[3] * cp[seg + 3];
}

inline int table_index_from_word(int word) {
    const int hi = (word >> 4) & 0xff;
    const int lo = word & 0xf;
    return (19 * hi + lo) % table_entry_count;
}

inline float wrap_index(float v, float len) {
    float out = std::fmod(v, len);
    if(out < 0.0f) out += len;
    return out;
}

} // namespace detail

/*
 * Generates the wave's displacement field. One instance holds the persistent
 * state (the table, the kernel and its temporal filter), so it must live across
 * frames — the temporal smoothing is what keeps the wave from boiling.
 */
export class spline_pipeline {
  public:
    spline_pipeline() {
        coeffs.resize(static_cast<std::size_t>(table_entry_count) * 16, 0.0f);
        table.resize(static_cast<std::size_t>(table_entry_count) * 4, 0.0f);
        kernel_packed.resize(static_cast<std::size_t>(loop_iters) * 8 * 4, 0.0f);
        kernel_packed_prev.resize(kernel_packed.size(), 0.0f);
        descriptors.resize(b380_size, 0);
    }

    /* Fills `out` with field_width*field_height single-channel heights. */
    void write_displacement_field(const settings& s, float time_sec, std::vector<float>& out) {
        out.resize(static_cast<std::size_t>(field_width) * field_height);
        build_descriptors(s);
        build_table(s, time_sec);
        run_kernel(s, time_sec);

        const float flow = time_sec * s.flow_speed * s.time_step;
        constexpr int kernel_vec_count = loop_iters * 8;

        for(int row = 0; row < field_height; row++) {
            const float z = (static_cast<float>(row) / (field_height - 1)) * 2.0f - 1.0f;
            const float row_phase = flow * 0.25f + z * 1.7f;

            for(int i = 0; i < control_point_count; i++) {
                const float x = static_cast<float>(i) / (control_point_count - 1);
                const float kvf = row * 0.93f + i * 0.61f + flow * 0.35f;
                const int kv0 = ((static_cast<int>(std::floor(kvf)) % kernel_vec_count) + kernel_vec_count) % kernel_vec_count;
                const int kv1 = (kv0 + 1) % kernel_vec_count;
                const float kt = kvf - std::floor(kvf);

                const float kx = std::lerp(kernel_packed[kv0 * 4 + 0], kernel_packed[kv1 * 4 + 0], kt);
                const float ky = std::lerp(kernel_packed[kv0 * 4 + 1], kernel_packed[kv1 * 4 + 1], kt);
                const float kz = std::lerp(kernel_packed[kv0 * 4 + 2], kernel_packed[kv1 * 4 + 2], kt);
                const float kw = std::lerp(kernel_packed[kv0 * 4 + 3], kernel_packed[kv1 * 4 + 3], kt);

                const float re_core =
                    (kx * 0.45f + ky * 0.25f + kz * 0.2f + kw * 0.1f) * s.kernel_gain +
                    std::sin(row_phase + x * 6.2f) * s.band_amplitude +
                    std::cos(z * s.band_secondary_freq + x * 4.8f + flow * 0.09f) * s.band_secondary_amp;

                const float legacy =
                    std::sin((x * 3.14159265f * 1.3f + z * 0.8f) - flow * s.travel_speed1) * s.travel_amp1 * s.tension +
                    std::sin((x * 3.14159265f * 2.8f - z * 1.2f) + flow * s.travel_speed2) * s.travel_amp2 +
                    s.perturbation * s.perturbation_scale *
                        std::sin((x * (4.0f + s.length * 2.0f) + z * 4.0f - flow * 0.6f) * (s.spacing * 0.01f));

                control_points[i] = re_core * s.pipeline_blend + legacy * (1.0f - s.pipeline_blend);
            }

            const std::size_t row_base = static_cast<std::size_t>(row) * field_width;
            for(int xi = 0; xi < field_width; xi++) {
                out[row_base + xi] = detail::eval_spline(control_points,
                    static_cast<float>(xi) / (field_width - 1));
            }
        }
    }

    /* Bilinear sample of the field, matching the GPU sampler the reference
     * uses. uv is in [0,1] with clamp-to-edge. */
    static float sample(const std::vector<float>& field, float u, float v) {
        const float fx = std::clamp(u, 0.0f, 1.0f) * (field_width - 1);
        const float fy = std::clamp(v, 0.0f, 1.0f) * (field_height - 1);
        const int x0 = static_cast<int>(fx);
        const int y0 = static_cast<int>(fy);
        const int x1 = std::min(x0 + 1, field_width - 1);
        const int y1 = std::min(y0 + 1, field_height - 1);
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);

        const float a = field[static_cast<std::size_t>(y0) * field_width + x0];
        const float b = field[static_cast<std::size_t>(y0) * field_width + x1];
        const float c = field[static_cast<std::size_t>(y1) * field_width + x0];
        const float d = field[static_cast<std::size_t>(y1) * field_width + x1];
        return std::lerp(std::lerp(a, b, tx), std::lerp(c, d, tx), ty);
    }

  private:
    void build_descriptors(const settings& s) {
        if(descriptors_built && descriptor_seed_cached == s.descriptor_seed) {
            return;
        }
        descriptor_seed_cached = s.descriptor_seed;
        descriptors_built = true;

        const auto len = static_cast<float>(b380_size);
        for(int i = 0; i < b380_size; i++) {
            const float f = static_cast<float>(i) / len;
            const float wave =
                std::sin((f * 97.0f) * (0.3f + s.length)) * 0.5f +
                std::sin((f * 211.0f) * (0.15f + s.tension * 3.0f)) * 0.3f +
                std::sin((f * 17.0f) * (0.2f + s.perturbation_scale * 2.0f)) * 0.2f;
            const float noise = detail::hash01(i * 13.37f + static_cast<float>(s.descriptor_seed) * 0.01f) * 2.0f - 1.0f;
            const float v = std::clamp((wave * s.descriptor_strength + noise * 0.35f + 1.0f) * 0.5f, 0.0f, 1.0f);
            descriptors[i] = static_cast<std::uint8_t>(v * 255.0f);
        }
    }

    void build_table(const settings& s, float time_sec) {
        constexpr int stride = 0x130;
        const float phase = time_sec * s.flow_speed * s.time_step * s.descriptor_motion;

        for(int entry = 0; entry < table_entry_count; entry++) {
            const int entry_base = entry * 16;
            const int desc_base = (entry * stride) % b380_size;
            for(int blk = 0; blk < 4; blk++) {
                for(int lane = 0; lane < 4; lane++) {
                    const int byte_idx = (desc_base + blk * 0x10 + lane * 4 + (entry % 7)) % b380_size;
                    const float b = static_cast<float>(descriptors[byte_idx]) / 255.0f;
                    const float harmonic = std::sin(entry * 0.07f + blk * 0.91f + lane * 1.37f + phase * 0.23f);
                    coeffs[entry_base + blk * 4 + lane] = (b * 2.0f - 1.0f) * 0.75f + harmonic * 0.25f;
                }
            }
        }

        const std::array<float, 4> b300{s.damping, s.length, s.tension, s.spacing * 0.001f};
        for(int i = 0; i < table_entry_count; i++) {
            const int c_base = i * 16;
            for(int lane = 0; lane < 4; lane++) {
                const float raw =
                    coeffs[c_base + lane] * b300[0] +
                    coeffs[c_base + 4 + lane] * b300[1] +
                    coeffs[c_base + 8 + lane] * b300[2] +
                    coeffs[c_base + 12 + lane] * b300[3];
                const float denom_abs = std::max(std::abs(detail::norm_b[lane]), 0.05f);
                const float denom = detail::norm_b[lane] < 0.0f ? -denom_abs : denom_abs;
                table[i * 4 + lane] = std::tanh(((raw - detail::norm_a[lane]) / denom) * s.normalize_gain);
            }
        }
    }

    void sample_table(float idx, std::array<float, 4>& out) const {
        const int i0 = static_cast<int>(std::floor(idx)) % table_entry_count;
        const int i1 = (i0 + 1) % table_entry_count;
        const float t = idx - std::floor(idx);
        for(int l = 0; l < 4; l++) {
            out[l] = std::lerp(table[i0 * 4 + l], table[i1 * 4 + l], t);
        }
    }

    void run_kernel(const settings& s, float time_sec) {
        for(int iter = 0; iter < loop_iters; iter++) {
            const float phase = time_sec * s.kernel_phase_step + iter * 0.37f;

            std::array<std::array<float, 4>, 4> v{};
            for(int lane = 0; lane < 4; lane++) {
                const int base_word = (detail::r37_words[lane] + iter * 0x13) & 0xff;
                const float base_idx = static_cast<float>(detail::table_index_from_word(base_word));
                const float jitter = std::sin(phase + lane * 0.77f) * s.index_jitter * table_entry_count;
                sample_table(detail::wrap_index(base_idx + jitter, table_entry_count), v[lane]);
            }

            const float mix_a = 0.5f + 0.5f * std::sin(phase * 0.7f);
            const float mix_b = 0.5f + 0.5f * std::cos(phase * 0.9f);

            std::array<std::array<float, 4>, 8> stores{};
            for(int l = 0; l < 4; l++) {
                stores[0][l] = std::lerp(v[0][l], v[1][l], mix_a);
                stores[1][l] = std::lerp(v[1][l], v[2][l], mix_b);
                stores[2][l] = std::lerp(v[2][l], v[3][l], mix_a);
                stores[3][l] = std::lerp(v[3][l], v[0][l], mix_b);
                stores[4][l] = v[1][l] - v[0][l];
                stores[5][l] = v[2][l] - v[1][l];
                stores[6][l] = v[3][l] - v[2][l];
                stores[7][l] = v[0][l] - v[3][l];
            }

            for(int st = 0; st < 8; st++) {
                const int packed_base = (iter * 8 + st) * 4;
                for(int l = 0; l < 4; l++) {
                    kernel_packed[packed_base + l] = stores[st][l];
                }
            }
        }

        /* Without this the field boils; it is the reference's own filter. */
        const float temporal = std::clamp(s.temporal_smooth, 0.0f, 0.999f);
        for(std::size_t i = 0; i < kernel_packed.size(); i++) {
            const float smoothed = kernel_packed_prev[i] * temporal + kernel_packed[i] * (1.0f - temporal);
            kernel_packed[i] = smoothed;
            kernel_packed_prev[i] = smoothed;
        }
    }

    std::vector<float> coeffs;
    std::vector<float> table;
    std::vector<float> kernel_packed;
    std::vector<float> kernel_packed_prev;
    std::vector<std::uint8_t> descriptors;
    std::array<float, control_point_count> control_points{};
    std::int32_t descriptor_seed_cached = 0;
    bool descriptors_built = false;
};

/*
 * The console's background is a two-stop linear gradient whose colours and
 * angle change with the month, and which has separate day and night variants.
 * These are the values the firmware's own .dds resources carry, recovered by
 * linkev/PlayStation-3-XMB. Month index is 1-based.
 *
 * This is why the "teal to violet" in earlier notes was misleading: that is
 * August, in daylight, and nothing more.
 */
export struct gradient {
    float angle_deg;
    glm::vec3 start;   // 0-1
    glm::vec3 end;
};

namespace detail {

constexpr glm::vec3 rgb(int r, int g, int b) {
    return glm::vec3(static_cast<float>(r) / 255.0f,
                     static_cast<float>(g) / 255.0f,
                     static_cast<float>(b) / 255.0f);
}

constexpr std::array<gradient, 12> day_gradients{{
    { 90.25f, rgb(197, 197, 197), rgb(201, 201, 201) },
    { 67.00f, rgb(203, 158,  13), rgb(219, 214,  41) },
    {106.00f, rgb(142, 190,  40), rgb(104, 168,  22) },
    {136.75f, rgb(216, 182, 182), rgb(231,  66, 117) },
    {  1.50f, rgb( 19, 108,  19), rgb( 24, 156,  24) },
    {148.75f, rgb(198, 120, 238), rgb(103,  77, 161) },
    { 26.50f, rgb(  0, 167, 146), rgb( 10, 240, 239) },
    { 62.50f, rgb(  0,   0,  95), rgb( 33, 217, 255) },
    {148.50f, rgb(146,  44, 155), rgb(217,  98, 236) },
    {128.50f, rgb(227, 151,  15), rgb(224, 187,   2) },
    { 90.00f, rgb(115,  68,  20), rgb(154, 118,  47) },
    {170.50f, rgb(236,  68,  45), rgb(214,  63,  43) },
}};

constexpr std::array<gradient, 12> night_gradients{{
    { 89.75f, rgb(181, 181, 181), rgb(  0,   0,   0) },
    { 93.75f, rgb(198, 188, 128), rgb(  0,   0,   0) },
    { 90.25f, rgb(152, 170, 113), rgb(  0,   0,   0) },
    { 90.25f, rgb(212, 174, 182), rgb( 10,   8,   8) },
    {116.00f, rgb( 48, 118,  48), rgb( 11,   3,  11) },
    { 91.00f, rgb(209, 163, 225), rgb(  0,   0,   0) },
    {109.75f, rgb( 16, 129, 124), rgb( 17,   0,   0) },
    { 69.50f, rgb( 20, 159, 176), rgb(  0,   0,  31) },
    { 51.00f, rgb(116,   0, 153), rgb( 12,   0,  11) },
    { 89.75f, rgb(216, 142,   0), rgb(  0,   0,   0) },
    { 90.00f, rgb(131,  86,  32), rgb( 18,  20,  17) },
    {118.25f, rgb(157,  59,  44), rgb(  0,   0,   3) },
}};

} // namespace detail

/* month is 1-12. Night is what the console shows outside roughly 06:00-18:00. */
/*
 * The firmware's .dds stops are not what ends up on screen. Measured against a
 * capture of the real XMB, the console's background is far darker and less
 * saturated than the raw stops: August daytime reads (69,125,151) at the top
 * where the raw stop is (33,217,255).
 *
 * Fitting both ends of that gradient in linear space gives a scale of about
 * 0.20 plus a constant lift. These two are therefore *fitted to the capture*,
 * not read out of the firmware like the stops themselves are.
 */
export constexpr float gradient_intensity = 0.20f;
export constexpr glm::vec3 gradient_ambient{0.060f, 0.047f, 0.143f};

/*
 * Which background the shell draws.
 *
 * `monthly` is what current firmware does: the gradient changes with the month
 * and has a separate after-dark variant.
 *
 * `original` is the dark, near-black look the console shipped with. Unlike the
 * monthly stops, this one is *not* firmware-derived — the launch resources are
 * not in the 4.93 dump used here, so it is an approximation of the black
 * background rather than a measurement, and should not be quoted as one.
 */
export enum class gradient_style {
    monthly,
    original,
    classic,
};

constexpr gradient original_gradient{
    90.0f, detail::rgb(24, 30, 46), detail::rgb(2, 2, 6)
};

/*
 * Classic, measured off the console rather than approximated.
 *
 * Captured from RPCS3 running vsh.self with Classic selected, 2026-08-12, and
 * sampled from the wave-free rows at the very top and bottom: the top 24 rows
 * average (22.8, 49.7, 66.2) and the bottom 20 average (67.2, 49.9, 95.7). A
 * dark teal-slate running to violet, vertically — nothing like Original's
 * near-black, and nothing like the monthly stops either.
 *
 * These are the *rendered* colours, so unlike the monthly table they are not
 * put through gradient_intensity and gradient_ambient — see gradient_for.
 */
constexpr gradient classic_gradient{
    /* start is the BOTTOM here: with angle 90 the shader runs the ramp up the
     * screen, so the teal top and violet bottom go in this order. */
    90.0f, detail::rgb(67, 50, 96), detail::rgb(23, 50, 66)
};

export gradient gradient_for(int month, bool night, gradient_style style = gradient_style::monthly) {
    if(style == gradient_style::original) {
        return original_gradient;
    }
    if(style == gradient_style::classic) {
        return classic_gradient;
    }
    const int idx = std::clamp(month, 1, 12) - 1;
    return night ? detail::night_gradients[idx] : detail::day_gradients[idx];
}

} // namespace render::ps3
