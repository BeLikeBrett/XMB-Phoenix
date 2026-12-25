/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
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
#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>

module phoenix.app;

import sdl2;
import spdlog;
import dreamrender;
import glm;
import phoenix.config;

import :startup_overlay;

namespace app {

using namespace std::string_view_literals;

namespace {
using namespace std::chrono;

/* Quintic smootherstep. Its first *and* second derivatives are zero at both
 * ends, where plain smoothstep's acceleration jumps, so a dissolve driven by it
 * neither kicks as it starts nor stops dead as it settles. That difference is
 * small on paper and the whole of why a fade reads as machinery or as a
 * console (2026-08-15). */
float smoother01(float value) {
  value = std::clamp(value, 0.0f, 1.0f);
  return value * value * value * (value * (value * 6.0f - 15.0f) + 10.0f);
}

float ramp(milliseconds t, milliseconds length) {
  if (length <= 0ms) {
    return 1.0f;
  }
  return smoother01(static_cast<float>(t.count()) / static_cast<float>(length.count()));
}

/* How long the black takes to let go of the screen at the end. */
constexpr auto dissolve = 1100ms;
/* The warning eases in rather than being there on the first frame, and is gone
 * before the crossbar is legible behind it -- text lingering over the emerging
 * wave reads as a fault, not a fade. */
constexpr auto notice_in = 500ms;
constexpr auto notice_out = 500ms;

milliseconds hold_for(milliseconds total) {
  return total > dissolve ? total - dissolve : 0ms;
}

/* Alpha of the black: solid under the boot sound, then a smootherstep dissolve
 * into the crossbar, which is drawn underneath at full strength (see
 * shell_visibility) so this is a genuine cross-fade rather than a reveal. */
float compute_opacity(milliseconds t, milliseconds total) {
  const auto hold = hold_for(total);
  if (t <= hold) {
    return 1.0f;
  }
  return 1.0f - ramp(t - hold, dissolve);
}

float compute_notice_opacity(milliseconds t, milliseconds total) {
  /* Gone *before* the black starts to lift, not alongside it: a warning still
   * legible over the emerging crossbar reads as something that failed to clear
   * rather than as a boot sequence. */
  const auto out_at = hold_for(total) > notice_out ? hold_for(total) - notice_out : 0ms;
  const float in = ramp(t, notice_in);
  const float out = t <= out_at ? 1.0f : 1.0f - ramp(t - out_at, notice_out);
  return std::min(in, out);
}
}

startup_overlay::~startup_overlay() {
  auto* chunk = static_cast<sdl::mix::Chunk*>(startup_sound);
  if(startup_channel >= 0 && sdl::mix::Playing(startup_channel)) {
    sdl::mix::HaltChannel(startup_channel);
  }
  if(chunk) {
    sdl::mix::FreeChunk(chunk);
  }
}

result startup_overlay::tick(app::shell* xmb) {
  // Start audio on first tick to ensure mixer is ready
  if (!started_audio) {
    /* The console's own chime first. It is coldboot_stereo.ac3 decoded whole,
     * silence and all: the file is a 10.016 s slot with the chime audible from
     * 0.50 s to 8.61 s, and the lead-in is deliberate — the audio and the boot
     * animation share one timeline and start together, so trimming it would
     * desynchronise the chime from the logo. Anything that "helpfully" strips
     * silence from this asset breaks it. */
    const std::array sound_paths{
      config::CONFIG.asset_directory/"sounds/coldboot.wav",
      config::CONFIG.asset_directory/"sounds/startup.ogg",
      config::CONFIG.asset_directory/"sounds/startup.wav",
      config::CONFIG.asset_directory/"sounds/NSE.startup.ogg",
      config::CONFIG.asset_directory/"sounds/NSE.startup.GameBoot.wav"
    };

    for(const auto& path : sound_paths) {
      auto path_string = path.string();
      auto* chunk = sdl::mix::LoadWAV(path_string.c_str());
      if(!chunk) {
        continue;
      }

      /* The splash has to outlast whichever sound actually loaded, or the
       * chime is cut off two seconds in. Sony masters this one quietly — its
       * peak is a fifth of full scale — so it plays at full volume where the
       * old placeholder was held back. */
      is_coldboot = path.filename() == "coldboot.wav";
      startup_sound = chunk;
      sdl::mix::VolumeChunk(chunk, is_coldboot ? 128 : 112);
      startup_channel = sdl::mix::FadeInChannel(-1, chunk, 0, 300);
      if(startup_channel == -1) {
        startup_channel = sdl::mix::PlayChannel(-1, chunk, 0);
      }
      if(startup_channel == -1) {
        spdlog::debug("startup_overlay: PlayChannel error for {}: {}", path_string, sdl::mix::GetError());
      } else {
        /* Which sound won matters enough to log: it decides how long the
         * splash stays up, and "no error" is not evidence that the console's
         * chime is the one playing. */
        spdlog::info("startup_overlay: playing {} on channel {}", path_string, startup_channel);
      }
      break;
    }
    if(!startup_sound) {
      spdlog::debug("startup_overlay: failed to load startup sound from {}", (config::CONFIG.asset_directory/"sounds").string());
    }
    started_audio = true;
  }

  auto now = std::chrono::steady_clock::now();
  auto t = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time);
  const auto splash = is_coldboot ? coldboot_duration : jingle_duration;

  /* Sound and picture come down together: the chime starts receding the moment
   * the black does and runs out with it, instead of being cut short at the end
   * with a 400 ms fade. The coldboot chime is audible to 8.61 s and the splash
   * is 4 s, so it is always still sounding here and always has to be taken
   * down rather than allowed to finish. */
  if(!fading_audio && t >= splash - dissolve) {
    if(startup_channel >= 0 && sdl::mix::Playing(startup_channel)) {
      sdl::mix::FadeOutChannel(startup_channel, static_cast<int>(dissolve.count()));
    }
    /* And the XMB's own ambience comes up underneath as it goes, which is why
     * it is not started when the shell loads: on the console the music belongs
     * to the XMB, not to the boot. */
    if(xmb) {
      xmb->apply_background_music(ambience_fade_in);
    }
    fading_audio = true;
  }
  if (t > splash) {
    return result::close;
  }
  return result::success;
}

float startup_overlay::black_alpha() const {
  auto t = std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now() - start_time);
  return std::clamp(compute_opacity(t, is_coldboot ? coldboot_duration : jingle_duration),
                    0.0f, 1.0f);
}

/* Nothing of the shell while the black is solid — there is nothing to see
 * through it — and all of it the moment the dissolve starts, so what lifts is
 * the black rather than the crossbar arriving separately afterwards. */
float startup_overlay::shell_visibility() const {
  return black_alpha() >= 1.0f ? -1.0f : 1.0f;
}

void startup_overlay::render(dreamrender::gui_renderer& renderer, app::shell*) {
  using namespace std::chrono;
  auto t = duration_cast<milliseconds>(std::chrono::steady_clock::now() - start_time);
  const auto total = is_coldboot ? coldboot_duration : jingle_duration;
  float alpha = std::clamp(compute_opacity(t, total), 0.0f, 1.0f);
  float notice = std::clamp(compute_notice_opacity(t, total), 0.0f, 1.0f);

  /* The PS3 boots to black and dissolves into the XMB. No vendor wordmark and
   * no progress bar — the console showed neither, and a loading bar in
   * particular reads as nothing the XMB ever did. */
  renderer.draw_rect(glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 1.0f),
                     glm::vec4(0.0f, 0.0f, 0.0f, alpha));

  /* What it does show is the health-warning notice, verbatim from
   * sysconf_plugin's msg_health_warning_start_scee, capitals and all
   * (docs/research/PS3-XMB-REFERENCE.md §7.4). It eases in over half a second and is
   * gone half a second into the dissolve, ahead of the black.
   *
   * Sizes and line spacing here are not measured — no capture of this screen
   * exists — so they are set from the dialog body size (§5.4) and marked as an
   * assumption in docs/research/IMPLEMENTATION-NOTES.md. */
  constexpr std::array lines{
    "PHOTOSENSITIVE EPILEPSY"sv,
    ""sv,
    "IF YOU HAVE A HISTORY OF EPILEPSY OR SEIZURES, CONSULT A DOCTOR BEFORE USE."sv,
    "CERTAIN PATTERNS MAY TRIGGER SEIZURES WITH NO PRIOR HISTORY. BEFORE USING"sv,
    "THIS PRODUCT, CAREFULLY READ THE INSTRUCTION MANUAL."sv,
  };
  constexpr float body = 2.0f*1.035f*(15.0f/720.0f);   // §5.4's dialog body, 15 px @720p
  constexpr float line_step = 0.030f;
  float y = 0.5f - line_step*static_cast<float>(lines.size() - 1)/2.0f;
  for(std::size_t i = 0; i < lines.size(); i++) {
    if(!lines[i].empty()) {
      renderer.draw_text(lines[i], 0.5f, y, body,
                         glm::vec4(1.0f, 1.0f, 1.0f, notice), true);
    }
    y += line_step;
  }
}

}
