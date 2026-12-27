/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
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

#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <ranges>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include <version>

// gettext
#include <libintl.h>
#include <cstdlib>

#include <unistd.h>

#include <ctime>
#include <sstream>
#include <SDL2/SDL_mouse.h>

#include <glm/vec2.hpp>

module phoenix.app;

import i18n;
import spdlog;
import dreamrender;
import glm;
import vulkan_hpp;
import vma;
import sdl2;
import phoenix.config;
import phoenix.session;
import phoenix.stage;
import phoenix.overlay;
import phoenix.steam;
import phoenix.constants;
import phoenix.render;
import phoenix.debug;
import phoenix.friends;
import phoenix.messages;
import phoenix.utils;
import :startup_overlay;
import :message_overlay;

using namespace mfk::i18n::literals;

namespace app
{
    namespace {
        events::logical_controller_button to_logical_button(sdl::GameControllerButton button)
        {
            return static_cast<events::logical_controller_button>(std::to_underlying(button));
        }

        events::logical_mouse_button to_logical_mouse_button(int button)
        {
            switch(button) {
                case SDL_BUTTON_LEFT:
                    return events::logical_mouse_button::left;
                case SDL_BUTTON_MIDDLE:
                    return events::logical_mouse_button::middle;
                case SDL_BUTTON_RIGHT:
                    return events::logical_mouse_button::right;
                case SDL_BUTTON_X1:
                    return events::logical_mouse_button::x1;
                case SDL_BUTTON_X2:
                    return events::logical_mouse_button::x2;
                default:
                    return events::logical_mouse_button::left;
            }
        }

        std::filesystem::path existing_asset_or_fallback(std::filesystem::path path, std::filesystem::path fallback)
        {
            std::error_code ec;
            if(std::filesystem::exists(path, ec) && !ec) {
                return path;
            }
            ec.clear();
            if(std::filesystem::exists(fallback, ec) && !ec) {
                return fallback;
            }
            return path;
        }
    }

    struct BlurConstants {
        int axis = 0;
        int size = 20;
    };

    void component::render_controller_buttons(app::shell* xmb, dreamrender::gui_renderer& renderer, std::span<const std::pair<::action, std::string_view>> buttons) const
    {
        xmb->render_controller_buttons(renderer, buttons);
    }

    shell::shell(window* window) : phase(window)
    {
    }

    shell::~shell()
    {
    }

    void shell::preload()
    {
        phase::preload();

        font_render = std::make_unique<font_renderer>(config::CONFIG.fontPath.string(), 32, device, allocator, win->swapchainExtent, win->gpuFeatures);
        image_render = std::make_unique<image_renderer>(device, win->swapchainExtent, win->gpuFeatures);
        simple_render = std::make_unique<simple_renderer>(device, allocator, win->swapchainExtent, win->gpuFeatures);
        wave_render = std::make_unique<render::console_wave_renderer>(device, allocator);
        wave_render->set_fine(config::CONFIG.backgroundFine);

        {
            std::array<vk::AttachmentDescription, 2> attachments = {
                vk::AttachmentDescription({}, win->swapchainFormat.format, win->config.sampleCount,
                    vk::AttachmentLoadOp::eClear, vk::AttachmentStoreOp::eDontCare,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
                    vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal),
                vk::AttachmentDescription({}, win->swapchainFormat.format, vk::SampleCountFlagBits::e1,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eStore,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
                    vk::ImageLayout::eUndefined, vk::ImageLayout::eShaderReadOnlyOptimal)
            };
            vk::AttachmentReference ref(0, vk::ImageLayout::eColorAttachmentOptimal);
            vk::AttachmentReference rref(1, vk::ImageLayout::eColorAttachmentOptimal);
            vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, ref, rref);
            std::array<vk::SubpassDependency, 2> deps{
                vk::SubpassDependency(vk::SubpassExternal, 0,
                    vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eColorAttachmentOutput,
                    vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eColorAttachmentWrite),
                vk::SubpassDependency(0, vk::SubpassExternal,
                    vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eFragmentShader,
                    vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eShaderRead)
            };
            vk::RenderPassCreateInfo renderpass_info({}, attachments, subpass, deps);
            backgroundRenderPass = device.createRenderPassUnique(renderpass_info);
            debugName(device, backgroundRenderPass.get(), "Background Render Pass");
        }
        {
            std::array<vk::AttachmentDescription, 2> attachments = {
                vk::AttachmentDescription({}, win->swapchainFormat.format, win->config.sampleCount,
                    vk::AttachmentLoadOp::eClear, vk::AttachmentStoreOp::eDontCare,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
                    vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal),
                vk::AttachmentDescription({}, win->swapchainFormat.format, vk::SampleCountFlagBits::e1,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eStore,
                    vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
                    vk::ImageLayout::eUndefined, win->swapchainFinalLayout)
            };
            vk::AttachmentReference ref(0, vk::ImageLayout::eColorAttachmentOptimal);
            vk::AttachmentReference rref(1, vk::ImageLayout::eColorAttachmentOptimal);
            vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, ref, rref);
            vk::SubpassDependency dep(vk::SubpassExternal, 0,
                vk::PipelineStageFlagBits::eTransfer | vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eColorAttachmentOutput,
                vk::AccessFlagBits::eTransferWrite | vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eColorAttachmentWrite);
            vk::RenderPassCreateInfo renderpass_info({}, attachments, subpass, dep);
            shellRenderPass = device.createRenderPassUnique(renderpass_info);
            debugName(device, shellRenderPass.get(), "Shell Render Pass");
        }
        {
            std::array<vk::DescriptorSetLayoutBinding, 2> bindings = {
                vk::DescriptorSetLayoutBinding(0, vk::DescriptorType::eStorageImage, 1, vk::ShaderStageFlagBits::eCompute),
                vk::DescriptorSetLayoutBinding(1, vk::DescriptorType::eStorageImage, 1, vk::ShaderStageFlagBits::eCompute),
            };
            vk::DescriptorSetLayoutCreateInfo info({}, bindings);
            blurDescriptorSetLayout = device.createDescriptorSetLayoutUnique(info);
        }
        {
            vk::PushConstantRange range{vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants)};
            vk::PipelineLayoutCreateInfo info({}, blurDescriptorSetLayout.get(), range);
            blurPipelineLayout = device.createPipelineLayoutUnique(info);
        }
        {
            vk::UniqueShaderModule compShader = render::shaders::blur::comp(device);
            vk::PipelineShaderStageCreateInfo shader({}, vk::ShaderStageFlagBits::eCompute, compShader.get(), "main");
            vk::ComputePipelineCreateInfo info({}, shader, blurPipelineLayout.get());
            blurPipeline = device.createComputePipelineUnique({}, info).value;
            debugName(device, blurPipeline.get(), "Blur Pipeline");
        }
        {
            vk::UniqueShaderModule compShader = render::shaders::downsample::comp(device);
            vk::PipelineShaderStageCreateInfo shader({}, vk::ShaderStageFlagBits::eCompute, compShader.get(), "main");
            vk::ComputePipelineCreateInfo info({}, shader, blurPipelineLayout.get());
            downsamplePipeline = device.createComputePipelineUnique({}, info).value;
            debugName(device, downsamplePipeline.get(), "Downsample Pipeline");
        }
        {
            vk::UniqueShaderModule compShader = render::shaders::upsample::comp(device);
            vk::PipelineShaderStageCreateInfo shader({}, vk::ShaderStageFlagBits::eCompute, compShader.get(), "main");
            vk::ComputePipelineCreateInfo info({}, shader, blurPipelineLayout.get());
            upsamplePipeline = device.createComputePipelineUnique({}, info).value;
            debugName(device, upsamplePipeline.get(), "Upsample Pipeline");
        }

        add_task(font_render->preload(loader, {shellRenderPass.get()}, win->config.sampleCount, win->pipelineCache.get(), nullptr, 0x20, 0x1ff));
        image_render->preload({backgroundRenderPass.get(), shellRenderPass.get()}, win->config.sampleCount, win->pipelineCache.get());
        simple_render->preload({shellRenderPass.get()}, win->config.sampleCount, win->pipelineCache.get());
        wave_render->preload({backgroundRenderPass.get()}, win->config.sampleCount, win->swapchainFormat.format, win->pipelineCache.get());

        if(config::CONFIG.backgroundType == config::config::background_type::image) {
            backgroundTexture = std::make_unique<texture>(device, allocator);
            loader->loadTexture(backgroundTexture.get(), config::CONFIG.backgroundImage);
        }
        ensure_video_background();
        config::CONFIG.addCallback("background-type", [this](const std::string&){
            if(config::CONFIG.backgroundType == config::config::background_type::image) {
                reload_background();
            } else {
                backgroundTexture.reset();
            }
            if(config::CONFIG.backgroundType == config::config::background_type::video) {
                ensure_video_background();
            } else if(video_render) {
                /* Its staging buffers may still be referenced by frames in
                 * flight, so let the queue drain before they go away. */
                device.waitIdle();
                video_render.reset();
            }
        });
        config::CONFIG.addCallback("background-image", [this](const std::string&){
            if(config::CONFIG.backgroundType == config::config::background_type::image) {
                reload_background();
            } else {
                backgroundTexture.reset();
            }
        });
        config::CONFIG.addCallback("background-video-sharpness", [this](const std::string&){
            if(video_render) {
                video_render->set_sharpness(config::CONFIG.backgroundVideoSharpness);
            }
        });
        config::CONFIG.addCallback("controller-type", [this](const std::string&){
            reload_button_icons();
        });
        config::CONFIG.addCallback("language", [this](const std::string&){
            reload_language();
        });
        /* Max FPS took effect only on restart: main.cpp copies it into the
         * window's config once at construction and nothing updated it after.
         * The limiter reads that field live every frame, so a callback is all
         * it needed (2026-08-15). */
        config::CONFIG.addCallback("max-fps", [this](const std::string&){
            const int limit = static_cast<int>(config::CONFIG.maxFPS);
            spdlog::info("Max FPS changed to {}", limit);
            win->config.fpsLimit = limit;
        });
        config::CONFIG.addCallback("fullscreen-mode", [this](const std::string& mode){
            const auto wanted = mode == "on"  ? dreamrender::fullscreen_mode::exclusive
                              : mode == "off" ? dreamrender::fullscreen_mode::windowed
                                              : dreamrender::fullscreen_mode::borderless;
            if(win->set_fullscreen(wanted)) {
                spdlog::info("Fullscreen mode changed to {}", mode);
            } else {
                /* Layer-shell and headless cannot restyle a live surface. Say
                 * so rather than leaving the user to wonder. */
                spdlog::info("Fullscreen mode set to {}; applies on restart on this surface", mode);
            }
        });
        config::CONFIG.addCallback("ingame-mode", [this](const std::string&){
            set_ingame_mode(config::CONFIG.ingameMode);
            ensure_video_background();
        });
        config::CONFIG.addCallback("vsync", [this](const std::string&){
            spdlog::info("VSync changed to {}", config::CONFIG.preferredPresentMode == vk::PresentModeKHR::eFifoRelaxed ? "on" : "off");
            win->config.preferredPresentMode = config::CONFIG.preferredPresentMode;
            win->recreateSwapchain();
        });

        if(!background_only) {
            preload_fixed_components();
        }
    }

    void shell::preload_fixed_components()
    {
        if(fixed_components_loaded) {
            return;
        }

        menu.preload(device, allocator, *loader);

        /* Decided up here because the ambience needs to know: with a splash
         * coming, the music is the splash's to start. */
        bool splash = !win->config.headless && !ingame_mode;
        if(const char* c = std::getenv("PHOENIX_HEADLESS_SPLASH"); c && std::string_view{c} == "1") {
            splash = true;
        }

        /* Sounds normally load only with a window. `DREAMRENDER_HEADLESS_AUDIO=1`
         * pairs with the engine's hook of the same name so a headless run can be
         * recorded with its audio (docs/TESTING.md). */
        bool want_sound = !win->config.headless;
        if(const char* c = std::getenv("DREAMRENDER_HEADLESS_AUDIO"); c && std::string_view{c} == "1") {
            want_sound = true;
        }
        if(want_sound) {
            ok_sound = sdl::mix::unique_chunk{sdl::mix::LoadWAV((config::CONFIG.asset_directory/"sounds/ok.wav").string().c_str())};
            if(!ok_sound) {
                spdlog::warn("sdl::mix::LoadWAV: {}", sdl::mix::GetError());
            }
            auto load_sound_multi = [&](sdl::mix::unique_chunk& slot, std::initializer_list<const char*> names){
                for(const char* n : names) {
                    auto p = (config::CONFIG.asset_directory/"sounds"/n).string();
                    slot = sdl::mix::unique_chunk{sdl::mix::LoadWAV(p.c_str())};
                    if(slot) { spdlog::debug("Loaded sound {}", p); return; }
                }
                // final fallback to ok.wav so UX isn't silent
                auto fallback = (config::CONFIG.asset_directory/"sounds/ok.wav").string();
                slot = sdl::mix::unique_chunk{sdl::mix::LoadWAV(fallback.c_str())};
                if(!slot) spdlog::debug("Failed to load any sound from list; last error: {}", sdl::mix::GetError());
            };
            /* The confirmation page's own sound: the console's snd_system_ok
             * (SE12_System_OK, 301 ms) — the high beep the power button makes.
             * the author's mapping, 2026-08-15; §2.6 lists this sound under "system
             * operation succeeded" and does not say a confirm dialog plays it,
             * so the *sound* is the console's but the *event* is ours.
             * interfaceFX's NSE.questionMark is the fallback. */
            load_sound_multi(question_sound, {"system_ok.wav", "NSE.questionMark.wav", "NSE.questionMark.ogg"});
            load_sound_multi(confirm_sound,  {"NSE.ui.Confirm.wav",   "NSE.ui.Confirm.ogg"});
            load_sound_multi(cancel_sound,   {"NSE.ui.Cancel.wav",    "NSE.ui.Cancel.ogg"});
            load_sound_multi(back_sound,     {"NSE.clicker.Cancel.wav","NSE.clicker.Cancel.ogg"});
            /* The keyboard's own two, extracted from `osk_plugin.rco` by
             * scripts/fetch-ps3-assets.sh. Without a firmware tree these fall back
             * through load_sound_multi to the generic pair, which is what the OSK
             * used to play unconditionally (§7.5g). */
            /* The trophy jingle, `system_plugin/snd_trophy` — the only sound a
             * notification makes (see shell::notify). No fallback: without a
             * firmware tree there is simply no trophy sound, and silence is
             * better than the wrong noise. */
            {
                auto path = (config::CONFIG.asset_directory/"sounds/trophy.wav").string();
                trophy_sound = sdl::mix::unique_chunk{sdl::mix::LoadWAV(path.c_str())};
                if(!trophy_sound) {
                    spdlog::debug("No trophy sound at {}: {}", path, sdl::mix::GetError());
                }
            }
            load_sound_multi(osk_enter_sound,  {"snd_oskenter.wav",  "NSE.ui.Confirm.wav"});
            load_sound_multi(osk_cancel_sound, {"snd_oskcancel.wav", "NSE.clicker.Cancel.wav"});
        }

        /*
         * The keyboard's skin, from `assets/ps3/osk/` (scripts/fetch-ps3-assets.sh).
         * Loaded outside the `!headless` guard above because textures are wanted in
         * a frame dump too — only *audio* is pointless without a window.
         *
         * Names are the firmware's own, so the mapping from key to texture stays
         * legible against docs/research/PS3-XMB-REFERENCE.md §7.5f: the grid is
         * BUTTON_BASE_WHITE, the character-set keys BUTTON_BASE_E, the cursor
         * BUTTON_FORCUS. Anything missing is simply absent from the map and the
         * overlay draws that element itself.
         */
        {
            const auto osk_dir = config::CONFIG.asset_directory / "osk";
            std::error_code ec;
            if(std::filesystem::is_directory(osk_dir, ec) && !ec) {
                for(const auto& entry : std::filesystem::directory_iterator(osk_dir, ec)) {
                    if(!entry.is_regular_file() || entry.path().extension() != ".png") {
                        continue;
                    }
                    auto tex = std::make_unique<dreamrender::texture>(device, allocator);
                    loader->loadTexture(tex.get(), entry.path());
                    oskTextures.emplace(entry.path().stem().string(), std::move(tex));
                }
                spdlog::debug("OSK skin: {} texture(s) from {}", oskTextures.size(), osk_dir.string());
            }

            /* The message screens' art, the same way. */
            const auto msg_dir = config::CONFIG.asset_directory / "msg";
            if(std::filesystem::is_directory(msg_dir, ec) && !ec) {
                for(const auto& entry : std::filesystem::directory_iterator(msg_dir, ec)) {
                    if(!entry.is_regular_file() || entry.path().extension() != ".png") {
                        continue;
                    }
                    auto tex = std::make_unique<dreamrender::texture>(device, allocator);
                    loader->loadTexture(tex.get(), entry.path());
                    msgTextures.emplace(entry.path().stem().string(), std::move(tex));
                }
                spdlog::debug("Message art: {} texture(s) from {}", msgTextures.size(), msg_dir.string());
            }

            /* The friend profile screen's art, from `profile_plugin`. */
            const auto prof_dir = config::CONFIG.asset_directory / "prof";
            if(std::filesystem::is_directory(prof_dir, ec) && !ec) {
                for(const auto& entry : std::filesystem::directory_iterator(prof_dir, ec)) {
                    if(!entry.is_regular_file() || entry.path().extension() != ".png") {
                        continue;
                    }
                    auto tex = std::make_unique<dreamrender::texture>(device, allocator);
                    loader->loadTexture(tex.get(), entry.path());
                    profTextures.emplace(entry.path().stem().string(), std::move(tex));
                }
                spdlog::debug("Profile art: {} texture(s) from {}", profTextures.size(), prof_dir.string());
            }

            /* The notification toasts' art, from `system_plugin` — the plate
             * and its icon set (§7.2). */
            const auto notif_dir = config::CONFIG.asset_directory / "notif";
            if(std::filesystem::is_directory(notif_dir, ec) && !ec) {
                for(const auto& entry : std::filesystem::directory_iterator(notif_dir, ec)) {
                    if(!entry.is_regular_file() || entry.path().extension() != ".png") {
                        continue;
                    }
                    auto tex = std::make_unique<dreamrender::texture>(device, allocator);
                    loader->loadTexture(tex.get(), entry.path());
                    notifTextures.emplace(entry.path().stem().string(), std::move(tex));
                }
                spdlog::debug("Notification art: {} texture(s) from {}",
                    notifTextures.size(), notif_dir.string());
            }

            /* The console's background ambience. It is a separate mixer track
             * from the UI chunks, so navigation sounds play over it rather
             * than stealing a channel from it. */
            auto ambience_path = (config::CONFIG.asset_directory/"sounds/background.flac").string();
            background_music = sdl::mix::unique_music{sdl::mix::LoadMUS(ambience_path.c_str())};
            if(background_music) {
                sdl::mix::VolumeMusic(background_music_volume);
                /* Not yet if the boot splash is up: it brings the ambience in
                 * under its own dissolve, as the chime goes out. Starting it
                 * here would have the XMB's music playing over a black screen
                 * and under the console's chime. */
                if(!splash) {
                    apply_background_music();
                }
            } else {
                spdlog::info("No background ambience at {}: {}", ambience_path, sdl::mix::GetError());
            }
            config::CONFIG.addCallback("background-music", [this](const std::string&){
                apply_background_music(std::chrono::milliseconds(800));
            });
        }

        reload_button_icons();

        cursorTexture = std::make_unique<texture>(device, allocator);
        loader->loadTexture(cursorTexture.get(), existing_asset_or_fallback(
            config::CONFIG.asset_directory/"icons/icon_cursor.png",
            config::CONFIG.asset_directory/"icons/icon_category_settings.png"));

        /* No fallback for the clock glyph: without the firmware asset the bar
         * simply carries the time and no glyph, which is better than standing
         * an unrelated icon next to it. */
        clockTexture = std::make_unique<texture>(device, allocator);
        {
            /* tex_busy's ring, drawn: the firmware's is 36 pixels across. */
            constexpr int n = 64;
            clockTexture->create_image(n, n);
            loader->loadTexture(clockTexture.get(), LoaderFunction([](uint8_t* p, size_t size) {
                for(int i = 0; i < n*n && static_cast<size_t>(i)*4 + 3 < size; i++) {
                    const float d = std::hypot(static_cast<float>(i % n) - (n - 1)/2.0f, static_cast<float>(i / n) - (n - 1)/2.0f);
                    const float outer = std::clamp(n/2.0f - d, 0.0f, 1.0f);
                    const float inner = std::clamp(d - (n/2.0f - 6.0f), 0.0f, 1.0f);
                    p[i*4] = p[i*4 + 1] = p[i*4 + 2] = 255;
                    p[i*4 + 3] = static_cast<uint8_t>(255.0f*std::min(outer, inner));
                }
            }));
        }

        /* Push the startup splash. Headless runs skip it, because they exist to
         * dump frames of the shell and nobody wants ten seconds of black first
         * — but that also makes the boot screen the one thing the frame dump
         * cannot check, so PHOENIX_HEADLESS_SPLASH=1 forces it on. */
        if(splash) {
            emplace_overlay<app::startup_overlay>();
        }

        /* The OSK harness hook; see phoenix::debug::osk_demo. Pushed last so it
         * sits on top of the splash if both are on. */
        if(phoenix::debug::osk_demo) {
            emplace_overlay<app::osk_overlay>(
                std::string{"Message"}, std::string{},
                [](std::string entered) {
                    spdlog::info("OSK demo: accepted \"{}\"", entered);
                },
                []() { spdlog::info("OSK demo: cancelled"); });
        }

        /* The compose-card harness hook; see phoenix::debug::compose_demo. Filled
         * in as a reply would be — a recipient and a "Re:" subject — so the demo
         * shows the screen in the state the Reply path actually produces. Its
         * sender logs and nothing else. */
        /* The same hook in **read** mode, so the screen the hardware capture shows
         * can be rendered and compared. Nothing here can send: `message_view` in
         * read mode has no sender at all. */
        if(phoenix::debug::message_demo) {
            ::messages::message_info m{};
            m.correspondent_name = "Kestrel";
            m.subject = "";
            m.body = "Thanks for the game earlier - same time tomorrow?\n"
                     "Bring the good controller this time.";
            emplace_overlay<app::message_view>(std::move(m),
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{});
        }

        /* The friend-profile harness hook; see phoenix::debug::profile_demo. The
         * cast is chosen to exercise the row's conditions: a Friend in a game,
         * with messages both ways, so the row shows Menu(...), Message List,
         * Create Message, Compare Trophies, Start New Chat and Add to Block
         * List — six of the nine at once. */
        if(phoenix::debug::profile_demo) {
            app::friend_profile::info who{};
            who.id = "demo-id";
            who.online_id = "onlineBOB";
            who.comment = "Hello!";
            who.status = ::friends::friend_status::in_game;
            who.game_title = "Travel the Solar System";
            who.received = 12;
            who.sent = 9;
            /* Level 1, no trophy count — the defaults, because XMB Phoenix has no
             * trophy store and the demo must not imply one. Pages 2 and 3 are
             * given just enough to be *looked at*: the grade counts stay unknown
             * (they draw blank, which is the case that matters), while About Me,
             * Languages and the game lines are filled so the third page's layout
             * can be judged. */
            /* Long on purpose: the About Me slot marquees anything that does not
             * fit, and a short string would never exercise it. */
            who.about_me = "She's been through much worse, followed always by a thin "
                           "trail from a bleeding wound she never could completely repair";
            who.steam_name = "brett";
            who.played = "8/19/2026 2:14 AM";
            who.game_info = {"Chapter 3 - 42%"};
            emplace_overlay<app::friend_profile>(std::move(who),
                std::shared_ptr<dreamrender::texture>{},
                [](app::friend_profile::option opt, const app::friend_profile::info& f) {
                    spdlog::info("Profile demo: chose option {} for {}",
                        static_cast<int>(opt), f.online_id);
                });
        }

        /* The toast harness hook; see phoenix::debug::notify_demo. One of each
         * shape and a spread of icons, queued — which also exercises the queue,
         * since only one is on screen at a time. */
        if(phoenix::debug::notify_demo) {
            using kind = app::notification_center::kind;
            notify(kind::friend_, "AcidBurn is now online.");
            notify(kind::friend_, std::vector<std::string>{
                "A message has been received.", "Sender: AcidBurn",
                "Subject: you around later?"});
            notify(kind::info, "Download completed.");
            notify(kind::caution, "The battery for controller 1 is low.");
            /* `system_plugin/msg_trophy_obtain` — and the console's trophy toast
             * is **two** lines, the label then the trophy's name, which is what
             * the hardware capture in §3a shows word for word. */
            notify(kind::trophy_gold, std::vector<std::string>{
                "You have earned a trophy.", "Does everything a spider can!"});
            /* A burst, to exercise the policy: twenty at once, of which the
             * duplicates collapse and the rest hit the rolling-minute cap. */
            for(int i = 0; i < 20; i++) {
                notify(kind::info, std::format("Burst {}", i % 4));
            }
        }

        /* The Comment screen's harness hook; see phoenix::debug::comment_demo.
         * Pre-filled, because an empty field says nothing about where the text
         * sits in it, and its OK only logs — nothing is published. */
        if(phoenix::debug::comment_demo) {
            emplace_overlay<app::comment_view>(std::string{"Hello Youtube !"},
                [this](std::string title, std::string current,
                    std::function<void(std::string)> done,
                    std::function<void(const std::string&)> live,
                    std::function<void()> cancelled) {
                    std::string original = current;
                    emplace_overlay<app::osk_overlay>(std::move(title), std::move(current),
                        [done](std::string v) { done(std::move(v)); },
                        [live, original, cancelled]() {
                            live(original);
                            if(cancelled) { cancelled(); }
                        },
                        512, live);
                },
                [](const std::string& v) {
                    spdlog::info("Comment demo: would publish \"{}\"", v);
                });
        }

        if(phoenix::debug::compose_demo) {
            emplace_overlay<app::message_view>(
                app::message_view::compose_init{
                    "demo-id", "onlineBOB", "Re: Good game", std::string{}},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                [this](std::string title, std::string current,
                    std::function<void(std::string)> done,
                    std::function<void(const std::string&)> live,
                    std::function<void()> cancelled) {
                    std::string original = current;
                    emplace_overlay<app::osk_overlay>(std::move(title), std::move(current),
                        [done](std::string v) { done(std::move(v)); },
                        [live, original, cancelled]() {
                            live(original);
                            if(cancelled) { cancelled(); }
                        },
                        512, live);
                },
                [](const std::string& id, const std::string& name,
                    const std::string& subject, const std::string& body) {
                    spdlog::info("Compose demo: would send to {} ({}) subject \"{}\" body \"{}\"",
                        name, id, subject, body);
                });
        }
    }

    void shell::prepare(std::vector<vk::Image> swapchainImages, std::vector<vk::ImageView> swapchainViews)
    {
        phase::prepare(swapchainImages, swapchainViews);

        const auto imageCount = static_cast<std::uint32_t>(swapchainImages.size());
        this->swapchainImages = swapchainImages;

        framebuffers.clear();
        backgroundFramebuffers.clear();
        blurDescriptorSets.clear();
        blurDescriptorPool.reset();
        blurExtraDescriptorPool.reset();
        renderImages.clear();
        backgroundResolve.clear();
        blurFrames.clear();

        if(imageCount == 0) {
            font_render->prepare(0);
            image_render->prepare(0);
            simple_render->prepare(0);
            wave_render->prepare(0, {});
            if(video_render) {
                video_render->prepare(0);
            }
            return;
        }

        const auto extent = win->swapchainExtent;
        const vk::Extent2D halfExtent{
            std::max(1u, extent.width/2u),
            std::max(1u, extent.height/2u)
        };
        const vk::Extent2D quarterExtent{
            std::max(1u, halfExtent.width/2u),
            std::max(1u, halfExtent.height/2u)
        };
        const auto blurUsage = vk::ImageUsageFlagBits::eStorage
            | vk::ImageUsageFlagBits::eTransferSrc
            | vk::ImageUsageFlagBits::eTransferDst
            | vk::ImageUsageFlagBits::eSampled;
        auto makeBlurTexture = [&](vk::Extent2D imageExtent) {
            return std::make_unique<texture>(device, allocator,
                imageExtent, blurUsage,
                vk::Format::eR16G16B16A16Sfloat, vk::SampleCountFlagBits::e1,
                false, vk::ImageAspectFlagBits::eColor);
        };

        framebuffers.reserve(imageCount);
        backgroundFramebuffers.reserve(imageCount);
        renderImages.reserve(imageCount);
        backgroundResolve.reserve(imageCount);
        blurFrames.reserve(imageCount);

        for(std::uint32_t i=0; i<imageCount; i++)
        {
            debugName(device, swapchainImages[i], "Swapchain Image #"+std::to_string(i));
            {
                renderImages.push_back(std::make_unique<texture>(device, allocator,
                    extent, vk::ImageUsageFlagBits::eColorAttachment,
                    win->swapchainFormat.format, win->config.sampleCount,
                    false, vk::ImageAspectFlagBits::eColor));
                debugName(device, renderImages.back()->image, "Shell Render Image #"+std::to_string(i));
            }
            {
                // Create per-frame background resolve target (single-sample, sampled + transfer)
                auto tex = std::make_unique<texture>(device, allocator,
                    extent,
                    vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferSrc,
                    win->swapchainFormat.format, vk::SampleCountFlagBits::e1, false, vk::ImageAspectFlagBits::eColor);
                debugName(device, tex->image, ("Background Resolve #"+std::to_string(i)).c_str());
                backgroundResolve.push_back(std::move(tex));
            }
            {
                blurFrames.emplace_back();
                auto& blurFrame = blurFrames.back();

                blurFrame.fullSrc = makeBlurTexture(extent);
                debugName(device, blurFrame.fullSrc->image, "Blur Image Source #"+std::to_string(i));

                blurFrame.fullDst = makeBlurTexture(extent);
                debugName(device, blurFrame.fullDst->image, "Blur Image Destination #"+std::to_string(i));

                blurFrame.halfSrc = makeBlurTexture(halfExtent);
                debugName(device, blurFrame.halfSrc->image, "Blur Half Source #"+std::to_string(i));

                blurFrame.halfDst = makeBlurTexture(halfExtent);
                debugName(device, blurFrame.halfDst->image, "Blur Half Destination #"+std::to_string(i));

                blurFrame.quarterSrc = makeBlurTexture(quarterExtent);
                debugName(device, blurFrame.quarterSrc->image, "Blur Quarter Source #"+std::to_string(i));

                blurFrame.quarterDst = makeBlurTexture(quarterExtent);
                debugName(device, blurFrame.quarterDst->image, "Blur Quarter Destination #"+std::to_string(i));
            }
            {
                std::array<vk::ImageView, 2> attachments = {renderImages[i]->imageView.get(), swapchainViews[i]};
                vk::FramebufferCreateInfo framebuffer_info({}, shellRenderPass.get(), attachments,
                    extent.width, extent.height, 1);
                framebuffers.push_back(device.createFramebufferUnique(framebuffer_info));
                debugName(device, framebuffers.back().get(), "XMB Shell Framebuffer #"+std::to_string(i));
            }
            {
                std::array<vk::ImageView, 2> attachments = {renderImages[i]->imageView.get(), backgroundResolve[i]->imageView.get()};
                vk::FramebufferCreateInfo framebuffer_info({}, backgroundRenderPass.get(), attachments,
                    extent.width, extent.height, 1);
                backgroundFramebuffers.push_back(device.createFramebufferUnique(framebuffer_info));
                debugName(device, backgroundFramebuffers.back().get(), "XMB Shell Background Framebuffer #"+std::to_string(i));
            }
        }

        {
            vk::DescriptorPoolSize size(vk::DescriptorType::eStorageImage, 2*imageCount);
            vk::DescriptorPoolCreateInfo pool_info({}, imageCount, size);
            blurDescriptorPool = device.createDescriptorPoolUnique(pool_info);

            std::vector<vk::DescriptorSetLayout> layouts(imageCount, blurDescriptorSetLayout.get());
            vk::DescriptorSetAllocateInfo alloc_info(blurDescriptorPool.get(), layouts);
            blurDescriptorSets = device.allocateDescriptorSets(alloc_info);
        }
        {
            vk::DescriptorPoolSize size(vk::DescriptorType::eStorageImage, 12*imageCount);
            vk::DescriptorPoolCreateInfo pool_info({}, 6*imageCount, size);
            blurExtraDescriptorPool = device.createDescriptorPoolUnique(pool_info);

            std::vector<vk::DescriptorSetLayout> layouts(6*imageCount, blurDescriptorSetLayout.get());
            vk::DescriptorSetAllocateInfo alloc_info(blurExtraDescriptorPool.get(), layouts);
            auto sets = device.allocateDescriptorSets(alloc_info);

            for(std::uint32_t i=0; i<imageCount; i++) {
                auto& blurFrame = blurFrames[i];
                const auto setBase = 6*i;
                blurFrame.downsampleSet  = sets[setBase + 0]; // full -> half
                blurFrame.halfBlurSet    = sets[setBase + 1]; // half -> half
                blurFrame.upsampleSet    = sets[setBase + 2]; // half -> full
                blurFrame.downsample2Set = sets[setBase + 3]; // half -> quarter
                blurFrame.quarterBlurSet = sets[setBase + 4]; // quarter -> quarter
                blurFrame.upsample2Set   = sets[setBase + 5]; // quarter -> half
            }
        }

        std::vector<vk::DescriptorImageInfo> imageInfos(2*imageCount);
        std::vector<vk::WriteDescriptorSet> writes(imageCount);
        std::vector<vk::DescriptorImageInfo> extraInfos(12*imageCount);
        std::vector<vk::WriteDescriptorSet> extraWrites(6*imageCount);

        for(std::uint32_t i=0; i<imageCount; i++)
        {
            auto& blurFrame = blurFrames[i];
            const auto imageInfoBase = 2*i;
            imageInfos[imageInfoBase] = vk::DescriptorImageInfo({}, blurFrame.fullSrc->imageView.get(), vk::ImageLayout::eGeneral);
            imageInfos[imageInfoBase+1] = vk::DescriptorImageInfo({}, blurFrame.fullDst->imageView.get(), vk::ImageLayout::eGeneral);
            writes[i] = vk::WriteDescriptorSet(blurDescriptorSets[i], 0, 0, 2, vk::DescriptorType::eStorageImage, &imageInfos[imageInfoBase]);

            const auto extraInfoBase = 12*i;
            const auto extraWriteBase = 6*i;
            // Downsample: input full src -> output half src
            extraInfos[extraInfoBase+0] = vk::DescriptorImageInfo({}, blurFrame.fullSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+1] = vk::DescriptorImageInfo({}, blurFrame.halfSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+0] = vk::WriteDescriptorSet(blurFrame.downsampleSet, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+0]);
            // Half blur: input half src -> output half dst
            extraInfos[extraInfoBase+2] = vk::DescriptorImageInfo({}, blurFrame.halfSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+3] = vk::DescriptorImageInfo({}, blurFrame.halfDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+1] = vk::WriteDescriptorSet(blurFrame.halfBlurSet, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+2]);
            // Upsample: input half dst -> output full dst
            extraInfos[extraInfoBase+4] = vk::DescriptorImageInfo({}, blurFrame.halfDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+5] = vk::DescriptorImageInfo({}, blurFrame.fullDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+2] = vk::WriteDescriptorSet(blurFrame.upsampleSet, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+4]);
            // Downsample2: input half src -> output quarter src
            extraInfos[extraInfoBase+6] = vk::DescriptorImageInfo({}, blurFrame.halfSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+7] = vk::DescriptorImageInfo({}, blurFrame.quarterSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+3] = vk::WriteDescriptorSet(blurFrame.downsample2Set, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+6]);
            // Quarter blur: input quarter src -> output quarter dst
            extraInfos[extraInfoBase+8] = vk::DescriptorImageInfo({}, blurFrame.quarterSrc->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+9] = vk::DescriptorImageInfo({}, blurFrame.quarterDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+4] = vk::WriteDescriptorSet(blurFrame.quarterBlurSet, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+8]);
            // Upsample2: input quarter dst -> output half dst
            extraInfos[extraInfoBase+10] = vk::DescriptorImageInfo({}, blurFrame.quarterDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraInfos[extraInfoBase+11] = vk::DescriptorImageInfo({}, blurFrame.halfDst->imageView.get(), vk::ImageLayout::eGeneral);
            extraWrites[extraWriteBase+5] = vk::WriteDescriptorSet(blurFrame.upsample2Set, 0, 0, 2, vk::DescriptorType::eStorageImage, &extraInfos[extraInfoBase+10]);
        }
        device.updateDescriptorSets(writes, {});
        device.updateDescriptorSets(extraWrites, {});

        font_render->prepare(swapchainViews.size());
        image_render->prepare(swapchainViews.size());
        simple_render->prepare(swapchainViews.size());
        wave_render->prepare(swapchainViews.size(), win->swapchainExtent);
        if(video_render) {
            video_render->prepare(swapchainViews.size());
        }
    }

    void shell::reload_language() {
        // Apply LANGUAGE env and rebind gettext domain
        try {
            const std::string& lang = config::CONFIG.language;
            if(lang.empty() || lang == "auto") {
                // Let system locale decide
                unsetenv("LANGUAGE");
                unsetenv("LC_MESSAGES");
                unsetenv("LC_ALL");
            } else {
                setenv("LANGUAGE", lang.c_str(), 1);
                // Be more explicit so gettext reloads catalogs reliably
                setenv("LC_MESSAGES", lang.c_str(), 1);
                setenv("LC_ALL", lang.c_str(), 1);
            }
            // Reinitialize locale from environment or set to specific language
            if(lang.empty() || lang == "auto") {
                setlocale(LC_ALL, "");
            } else {
                // Try direct set first (may fail if locale not generated); fallback to env-driven
                if(!setlocale(LC_ALL, lang.c_str())) {
                    setlocale(LC_ALL, "");
                }
            }
            bindtextdomain(constants::name, config::CONFIG.locale_directory.string().c_str());
            bind_textdomain_codeset(constants::name, "UTF-8");
            textdomain(constants::name);
            spdlog::info("Language set to '{}'; reloading menus", lang);

            // Rebuild main menu to refresh translated strings
            menu = app::main_menu(this);
            menu.preload(device, allocator, *loader);
        } catch(const std::exception& e) {
            spdlog::error("reload_language failed: {}", e.what());
        }
    }

    /* What the wave should look like now. The console follows the calendar and
     * the clock: a palette a month, and the light of the hour. */
    render::console_wave_input shell::wave_moment() const
    {
        render::console_wave_input in;
        const auto local = utils::local_now();
        in.month = local.tm_mon + 1;
        in.day = local.tm_mday;
        in.hour = static_cast<float>(local.tm_hour) + static_cast<float>(local.tm_min)/60.0f + static_cast<float>(local.tm_sec)/3600.0f;
        in.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - shader_time_zero).count();
        /* "month day hour [seconds the wave has run]", for tests and for
         * comparing with a recording. */
        if(static const char* fixed = std::getenv("PHOENIX_WAVE_TIME"); fixed) {
            double already = 0.0;
            std::istringstream(fixed) >> in.month >> in.day >> in.hour >> already;
            in.month = std::clamp(in.month, 1, 12);
            in.day = std::clamp(in.day, 1, 31);
            in.hour = std::clamp(in.hour, 0.0f, 23.999f);
            in.seconds += already;
            if(static bool run = false; !run) {
                run = true;
                wave_render->run_ahead(in, already);
            }
        }
        in.sparkles = config::CONFIG.backgroundType == config::config::background_type::original;
        in.fine = config::CONFIG.backgroundFine;
        in.custom_colour = !config::CONFIG.themeOriginalColour;
        in.colour = config::CONFIG.themeCustomColour;
        return in;
    }

    void shell::render(int frame, vk::Semaphore imageAvailable, vk::Semaphore renderFinished, vk::Fence fence)
    {
        tick();

        vk::CommandBuffer commandBuffer = commandBuffers[frame];
        auto& blurFrame = blurFrames[frame];
        auto now = std::chrono::steady_clock::now();

        commandBuffer.begin(vk::CommandBufferBeginInfo());

        /*
         * Glyphs the preloaded range does not cover.
         *
         * The font atlas is built over 0x20..0x1ff (see preload above), and
         * renderText silently skips any glyph that is not in it -- there is no
         * tofu box, the character simply does not appear. "PlayStation(TM)Network"
         * and its Discord counterpart need U+2122, which is far outside that
         * range, so it has to be staged explicitly.
         *
         * This has to happen here, outside the render pass: staging is a
         * buffer-to-image copy. It is cheap to repeat -- stage_glyphs works out
         * what is missing and returns immediately once the atlas has them.
         */
        if(font_render) {
            font_render->stage_glyphs(commandBuffer, "™");
        }

        const bool background_hidden = std::ranges::any_of(overlays,
            [](const auto& overlay) { return overlay->covers_background(); });
        if(video_render && !background_hidden) {
            /* Outside the render pass: this is a transfer. */
            video_render->upload(commandBuffer, frame);
        }
        const auto backgroundType = config::CONFIG.backgroundType;
        /* The wave also stands in for a recording until its first frame arrives,
         * and for good if the file turns out to be unusable. */
        const bool draw_wave = !ingame_mode && !background_hidden && (
            backgroundType == config::config::background_type::original ||
            backgroundType == config::config::background_type::classic ||
            (backgroundType == config::config::background_type::video && !(video_render && video_render->showing())));
        if(draw_wave) {
            const auto moment = wave_moment();
            wave_render->set_fine(moment.fine);
            wave_render->prerender(commandBuffer, frame, moment);
        }
        for(auto& overlay : std::views::reverse(overlays)) {
            overlay->prerender(commandBuffer, frame, this);
        }
        {
            auto themeColour = utils::xmb_resolve_theme_colour(std::chrono::system_clock::now());
            glm::vec3 baseThemeColour = themeColour.base_colour;
            float brightness = themeColour.brightness;
            // Always tint the background clear colour (for both Original and Classic)
            vk::ClearValue color(std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f});
            {
                glm::vec3 c = themeColour.shaded_colour;
                color = vk::ClearColorValue(std::array<float, 4>{ c.r, c.g, c.b, 1.0f });
            }
            if(ingame_mode) {
                color = vk::ClearColorValue(std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.5f * ingame_fade()});
            }
            commandBuffer.beginRenderPass(vk::RenderPassBeginInfo(backgroundRenderPass.get(), backgroundFramebuffers[frame].get(),
                vk::Rect2D({0, 0}, win->swapchainExtent), color), vk::SubpassContents::eInline);
            vk::Viewport viewport(0.0f, 0.0f,
                static_cast<float>(win->swapchainExtent.width),
                static_cast<float>(win->swapchainExtent.height), 0.0f, 1.0f);
            vk::Rect2D scissor({0,0}, win->swapchainExtent);
            commandBuffer.setViewport(0, viewport);
            commandBuffer.setScissor(0, scissor);

            if(!ingame_mode && !background_hidden) {
                if(draw_wave) {
                    wave_render->render(commandBuffer, backgroundRenderPass.get());
                }
                else if(backgroundType == config::config::background_type::video) {
                    video_render->render(commandBuffer, backgroundRenderPass.get());
                }
                else if(backgroundType == config::config::background_type::image) {
                    if(backgroundTexture) {
                        image_render->renderImageSized(commandBuffer, frame, backgroundRenderPass.get(), *backgroundTexture,
                            0.0f, 0.0f,
                            static_cast<int>(win->swapchainExtent.width),
                            static_cast<int>(win->swapchainExtent.height)
                        );
                    }
                }
            }

            commandBuffer.endRenderPass();
        }
        {
            const float dt = std::min(0.1f, std::chrono::duration<float>(now - last_eased).count());
            last_eased = now;
            const auto ease = [dt](float& v, float goal, float tau) {
                v += (goal - v)*(1.0f - std::exp(-dt/tau));
                if(std::abs(goal - v) < 0.004f) { v = goal; }
            };
            ease(blur_level, blur_background || menu.wants_blur() ? 1.0f : 0.0f, ease_time_constant);
            /* Slower than the window it is behind, and gone with it. */
            const float dark = wanted_darkness();
            ease(darkness, dark, dark > darkness ? 0.15f : ease_time_constant);
        }
        const bool use_blur_background = blur_level > 0.02f;
        /* What the last frame's components asked for; see request_blur_region.
         * Taken before the GUI draws, so this frame composites last frame's
         * request and this frame's request lands on the next one. */
        blur_region = next_blur_region;
        next_blur_region.reset();
        /* Whole-screen blur wins: if the background is already blurred there is
         * nothing left for a region to frost. */
        const bool use_blur_region = blur_region.has_value() && !use_blur_background;
        vk::ImageView compositedBackgroundView = backgroundResolve[frame]->imageView.get();
        if(use_blur_background || use_blur_region) {
            /* A region blur runs the same pass but leaves the composited
             * background sharp — only the plate's rectangle is drawn from the
             * blurred copy, further down. */
            if(use_blur_background) {
                compositedBackgroundView = blurFrame.fullDst->imageView.get();
            }
            commandBuffer.pipelineBarrier(
                vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eFragmentShader,
                vk::PipelineStageFlagBits::eTransfer,
                {}, {}, {},
                {
                    // Make resolved background available for transfer
                    vk::ImageMemoryBarrier(
                        vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eShaderRead,
                        vk::AccessFlagBits::eTransferRead,
                        vk::ImageLayout::eShaderReadOnlyOptimal, vk::ImageLayout::eTransferSrcOptimal,
                        vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                        backgroundResolve[frame]->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                    ),
                    // Prepare blur source for copy destination
                    vk::ImageMemoryBarrier(
                        {}, vk::AccessFlagBits::eTransferWrite,
                        vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                        vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                        blurFrame.fullSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                    ),
                }
            );

            // Copy the current swapchain image into our working src image (no scaling needed, copy is cheaper than blit)
            {
                // Blit allows format conversion (e.g., B8G8R8A8 -> R16G16B16A16)
                vk::ImageBlit blit{
                    vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                    { vk::Offset3D{0,0,0}, vk::Offset3D{static_cast<int>(win->swapchainExtent.width), static_cast<int>(win->swapchainExtent.height), 1} },
                    vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                    { vk::Offset3D{0,0,0}, vk::Offset3D{static_cast<int>(blurFrame.fullSrc->width), static_cast<int>(blurFrame.fullSrc->height), 1} }
                };
                commandBuffer.blitImage(backgroundResolve[frame]->image, vk::ImageLayout::eTransferSrcOptimal,
                                        blurFrame.fullSrc->image, vk::ImageLayout::eTransferDstOptimal,
                                        blit, vk::Filter::eLinear);
            }

            commandBuffer.pipelineBarrier(
                vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eComputeShader,
                {}, {}, {},
                {
                    vk::ImageMemoryBarrier(
                        vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                        vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eGeneral,
                        vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                        blurFrame.fullSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                    ),
                    vk::ImageMemoryBarrier(
                        {}, vk::AccessFlagBits::eShaderWrite,
                        vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                        vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                        blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                    ),
                }
            );

            // Decide path: full-res separable Gaussian for small radius; downsampled pipeline for larger
            BlurConstants constants{};
            /* A region blur is not a transition — the plate is either there or
             * it is not — so it asks for the full radius outright rather than
             * riding the background fade. */
            const int targetRadius = use_blur_region
                ? 23
                : std::max(1, static_cast<int>(std::lround(20.0f*blur_level)));

            if(targetRadius <= 4) {
                int groupCountX = static_cast<int>(std::ceil(blurFrame.fullSrc->width/16.0));
                int groupCountY = static_cast<int>(std::ceil(blurFrame.fullSrc->height/16.0));

                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, blurPipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurDescriptorSets[frame]}, {});
                constants.size = targetRadius;
                // Pass 1: horizontal blur into blurFrame.fullDst
                constants.axis = 0;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(groupCountX, groupCountY, 1);

                // Prepare to copy blurFrame.fullDst -> blurFrame.fullSrc (ping-pong)
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eTransfer,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eTransferRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferSrcOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eTransferWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferDstOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                    }
                );
                // Copy into src for the second pass to read
                vk::ImageCopy ic{};
                ic.setSrcSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1});
                ic.setDstSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1});
                ic.setExtent(vk::Extent3D{
                    static_cast<uint32_t>(blurFrame.fullSrc->width),
                    static_cast<uint32_t>(blurFrame.fullSrc->height),
                    1u
                });
                commandBuffer.copyImage(blurFrame.fullDst->image, vk::ImageLayout::eTransferSrcOptimal,
                                        blurFrame.fullSrc->image, vk::ImageLayout::eTransferDstOptimal,
                                        ic);

                // Prepare images for second compute pass (vertical): src=GENERAL (read), dst=GENERAL (write)
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                    }
                );

                // Pass 2: vertical blur into blurFrame.fullDst
                constants.axis = 1;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(groupCountX, groupCountY, 1);

                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eFragmentShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eShaderReadOnlyOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                    }
                );
            } else if(targetRadius <= 8) {
                // Downsample to half-res, blur there, upsample back
                int halfX = static_cast<int>(std::ceil(blurFrame.halfSrc->width/16.0));
                int halfY = static_cast<int>(std::ceil(blurFrame.halfSrc->height/16.0));

                // Ensure half images are in GENERAL layout before their first storage use.
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );

                // Pass A: downsample full->half into blurFrame.halfSrc
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, downsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.downsampleSet}, {});
                commandBuffer.dispatch(halfX, halfY, 1);

                // Prepare halfSrc for read, halfDst for write
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );

                // Pass B: horizontal blur (half) into blurFrame.halfDst
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, blurPipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.halfBlurSet}, {});
                constants.size = std::max(1, targetRadius / 2);
                constants.axis = 0;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(halfX, halfY, 1);

                // Ping-pong: copy halfDst -> halfSrc
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eTransfer,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eTransferRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferSrcOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eTransferWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferDstOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );
                {
                    vk::ImageCopy ic2{};
                    ic2.setSrcSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1});
                    ic2.setDstSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1});
                    ic2.setExtent(vk::Extent3D{
                        static_cast<uint32_t>(blurFrame.halfSrc->width),
                        static_cast<uint32_t>(blurFrame.halfSrc->height),
                        1u
                    });
                    commandBuffer.copyImage(blurFrame.halfDst->image, vk::ImageLayout::eTransferSrcOptimal,
                                            blurFrame.halfSrc->image, vk::ImageLayout::eTransferDstOptimal,
                                            ic2);
                }
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );

                // Pass C: vertical blur (half) into blurFrame.halfDst
                constants.axis = 1;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(halfX, halfY, 1);

                // Prepare for upsample: halfDst read, fullDst write
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );

                // Pass D: upsample half -> full into blurFrame.fullDst
                int fullX = static_cast<int>(std::ceil(blurFrame.fullDst->width/16.0));
                int fullY = static_cast<int>(std::ceil(blurFrame.fullDst->height/16.0));
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, upsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.upsampleSet}, {});
                commandBuffer.dispatch(fullX, fullY, 1);

                // Transition for sampling
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eFragmentShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eShaderReadOnlyOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
                        )
                    }
                );
            } else {
                // Two-level: Full -> Half -> Quarter, blur at quarter, then upsample back
                int halfX = static_cast<int>(std::ceil(blurFrame.halfSrc->width/16.0));
                int halfY = static_cast<int>(std::ceil(blurFrame.halfSrc->height/16.0));
                int qX = static_cast<int>(std::ceil(blurFrame.quarterSrc->width/16.0));
                int qY = static_cast<int>(std::ceil(blurFrame.quarterSrc->height/16.0));

                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );

                // A: downsample full->half
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, downsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.downsampleSet}, {});
                commandBuffer.dispatch(halfX, halfY, 1);
                // make halfSrc readable
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {}, { vk::ImageMemoryBarrier(
                        vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                        vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                        vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                        blurFrame.halfSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)) });

                // B: downsample half->quarter
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, downsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.downsample2Set}, {});
                commandBuffer.dispatch(qX, qY, 1);
                // Make quarterSrc read, quarterDst write
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );

                // C: horizontal blur (quarter) into quarterDst
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, blurPipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.quarterBlurSet}, {});
                constants.size = std::max(1, targetRadius / 4);
                constants.axis = 0;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(qX, qY, 1);

                // Ping-pong quarter: copy dst->src
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eTransfer,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eTransferRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferSrcOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eTransferWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eTransferDstOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );
                {
                    vk::ImageCopy ic{};
                    ic.setSrcSubresource({vk::ImageAspectFlagBits::eColor,0,0,1});
                    ic.setDstSubresource({vk::ImageAspectFlagBits::eColor,0,0,1});
                    ic.setExtent(vk::Extent3D{ static_cast<uint32_t>(blurFrame.quarterSrc->width), static_cast<uint32_t>(blurFrame.quarterSrc->height), 1u });
                    commandBuffer.copyImage(blurFrame.quarterDst->image, vk::ImageLayout::eTransferSrcOptimal,
                                            blurFrame.quarterSrc->image, vk::ImageLayout::eTransferDstOptimal,
                                            ic);
                }
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterSrc->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );

                // D: vertical blur (quarter) into quarterDst
                constants.axis = 1;
                commandBuffer.pushConstants(blurPipelineLayout.get(), vk::ShaderStageFlagBits::eCompute, 0, sizeof(BlurConstants), &constants);
                commandBuffer.dispatch(qX, qY, 1);

                // E: upsample quarter -> half (into halfDst) using compute
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.quarterDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, upsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.upsample2Set}, {});
                commandBuffer.dispatch(halfX, halfY, 1);

                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eComputeShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.halfDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        ),
                        vk::ImageMemoryBarrier(
                            {}, vk::AccessFlagBits::eShaderWrite,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );

                // G: upsample half -> full into blurFrame.fullDst
                int fullX = static_cast<int>(std::ceil(blurFrame.fullDst->width/16.0));
                int fullY = static_cast<int>(std::ceil(blurFrame.fullDst->height/16.0));
                commandBuffer.bindPipeline(vk::PipelineBindPoint::eCompute, upsamplePipeline.get());
                commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, blurPipelineLayout.get(), 0, {blurFrame.upsampleSet}, {});
                commandBuffer.dispatch(fullX, fullY, 1);

                // Transition for sampling
                commandBuffer.pipelineBarrier(
                    vk::PipelineStageFlagBits::eComputeShader, vk::PipelineStageFlagBits::eFragmentShader,
                    {}, {}, {},
                    {
                        vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eGeneral, vk::ImageLayout::eShaderReadOnlyOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                            blurFrame.fullDst->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor,0,1,0,1)
                        )
                    }
                );
            }
        }
        {
            vk::ClearValue color(std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f});
            // No manual transition needed; attachment initial/final layouts handle swapchain transitions in render pass
            commandBuffer.beginRenderPass(vk::RenderPassBeginInfo(shellRenderPass.get(), framebuffers[frame].get(),
                vk::Rect2D({0, 0}, win->swapchainExtent), color), vk::SubpassContents::eInline);
            vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(win->swapchainExtent.width), static_cast<float>(win->swapchainExtent.height), 0.0f, 1.0f);
            vk::Rect2D scissor({0,0}, win->swapchainExtent);
            commandBuffer.setViewport(0, viewport);
            commandBuffer.setScissor(0, scissor);

            image_render->renderImageSized(commandBuffer, frame, shellRenderPass.get(), compositedBackgroundView,
                0.0f, 0.0f, static_cast<int>(win->swapchainExtent.width), static_cast<int>(win->swapchainExtent.height));

            /*
             * The frosted plate: the same rectangle of the blurred background,
             * drawn straight over the sharp one. Screen fractions and texture
             * coordinates are the same numbers here because the blurred copy is
             * the whole frame at the same size. Drawn before the GUI so every
             * label and icon lands on top of it.
             *
             * renderImage divides scaleX by the aspect ratio internally, so the
             * width is handed over pre-multiplied by it.
             */
            if(use_blur_region) {
                const auto r = *blur_region;
                const auto aspect = static_cast<float>(win->swapchainExtent.width)
                                  / static_cast<float>(win->swapchainExtent.height);
                image_render->renderImage(commandBuffer, frame, shellRenderPass.get(),
                    blurFrame.fullDst->imageView.get(),
                    r.x, r.y, r.z*aspect, r.w, glm::vec4(1.0f),
                    glm::vec4(r.x, r.y, r.x + r.z, r.y + r.w));
            }

            gui_renderer ctx(commandBuffer, frame, shellRenderPass.get(), win->swapchainExtent, font_render.get(), image_render.get(), simple_render.get());
            // Interface/FX debug overlays: draw font atlas for verification
            if(phoenix::debug::interfacefx_debug) {
                const dreamrender::texture* atlas = font_render->get_atlas();
                if(atlas && atlas->loaded) {
                    if(!phoenix::debug::interfacefx_debug_once_atlas_logged) {
                        spdlog::info("[InterfaceFXDEBUG] Font atlas: {}x{}", atlas->width, atlas->height);
                        phoenix::debug::interfacefx_debug_once_atlas_logged = true;
                    }
                    int dw = std::min(256, atlas->width);
                    int dh = std::min(256, atlas->height);
                    ctx.draw_image_sized(*atlas, 0.02f, 0.02f, dw, dh);
                }
                // Text probe: ensure font rendering path emits visible geometry
                ctx.draw_text("InterfaceFX TEXT PROBE: The quick brown fox jumps over the lazy dog.", 0.02f, 0.14f, 0.06f, glm::vec4(1.0f, 1.0f, 0.0f, 1.0f));
            }
            if(!background_only) {
                if(ingame_mode) {
                    ctx.push_color(glm::vec4(1.0f, 1.0f, 1.0f, ingame_fade()));
                }
                render_gui(ctx);
                if(ingame_mode) {
                    ctx.pop_color();
                }
            }

            commandBuffer.endRenderPass();
        }
        font_render->finish(frame);
        image_render->finish(frame);
        simple_render->finish(frame);
        commandBuffer.end();

        vk::PipelineStageFlags waitFlags = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        vk::SubmitInfo submit_info(imageAvailable, waitFlags, commandBuffer, renderFinished);
        graphicsQueue.submit(submit_info, fence);
    }

    float shell::inline_overlay_progress() const {
        const bool top_inline = !overlays.empty() && overlays.back()->is_inline();
        const bool old_inline = overlays.empty() && old_overlay && old_overlay->is_inline();
        if(!top_inline && !old_inline) {
            return 0.0f;
        }
        auto p = static_cast<float>(utils::progress(std::chrono::steady_clock::now(),
            overlay_fade_time, overlay_fade_length));
        /* In: a straight line of 200 ms, starting 50 ms after the press. The
         * console waits longer, but that is it loading the list. */
        return top_inline ? std::clamp((p - 0.2f)/0.8f, 0.0f, 1.0f) : 1.0f - p;
    }

    void shell::render_clock_glyph(gui_renderer& renderer, float alpha, bool busy, glm::vec2 centre) {
        /* In 1080-line pixels, measured (docs/research/CLOCK-AND-REPEAT.md §3). The hands
         * are tex_busy_l and tex_busy_s: bars 4 wide, 15 and 10 long. */
        constexpr float unit = 1.0f/1080.0f;
        const float aspect = static_cast<float>(renderer.aspect_ratio);
        const bool placed = centre.x > 0.0f;
        const float cy = placed ? centre.y : 104.0f*unit;
        const float x = placed ? centre.x : 0.940104f - 16.0f*unit/aspect;

        if(clockTexture && clockTexture->loaded) {
            const float size = 32.0f*unit;
            renderer.draw_image(*clockTexture, x - size/2.0f/aspect, cy - size/2.0f, size, size,
                glm::vec4(1.0f, 1.0f, 1.0f, alpha));
        }

        float minute = 0.0f;
        float hour = 0.0f;
        if(busy) {
            const auto t = std::chrono::duration<float>(std::chrono::steady_clock::now().time_since_epoch() % std::chrono::seconds(12)).count();
            minute = t;
            hour = t/12.0f;
        } else {
            const auto local = utils::local_now();
            minute = static_cast<float>(local.tm_min)/60.0f;
            hour = (static_cast<float>(local.tm_hour % 12) + minute)/12.0f;
        }
        const auto hand = [&](float turn, float length) {
            const float a = 6.2831853f*turn;
            const glm::vec2 along{std::sin(a), -std::cos(a)};
            const glm::vec2 across{-along.y, along.x};
            const auto at = [&](float l, float w) {
                const glm::vec2 p = (along*l + across*w)*unit;
                return glm::vec2{x + p.x/aspect, cy + p.y};
            };
            const glm::vec4 white(1.0f, 1.0f, 1.0f, alpha);
            renderer.draw_quad(std::array{
                simple_renderer::vertex_data{at(-1.5f, -1.75f), white, {0.0f, 0.0f}},
                simple_renderer::vertex_data{at(-1.5f, 1.75f), white, {1.0f, 0.0f}},
                simple_renderer::vertex_data{at(length, -1.75f), white, {0.0f, 1.0f}},
                simple_renderer::vertex_data{at(length, 1.75f), white, {1.0f, 1.0f}},
            });
        };
        hand(minute, 13.5f);
        hand(hour, 9.5f);
    }

    bool shell::question_over_program() const {
        return overlays.size() > 1 && overlays[overlays.size() - 2]->covers_background()
            && dynamic_cast<const app::message_overlay*>(overlays.back().get()) != nullptr;
    }

    float shell::wanted_darkness() const {
        if(overlays.empty()) {
            return 0.0f;
        }
        return question_over_program() ? 0.84f : overlays.back()->darkens();
    }

    void shell::render_gui(gui_renderer& renderer) {
        bool render_menu = true;
        unsigned int overlay_begin = 0;
        bool has_overlay = !overlays.empty();
        bool top_is_message = has_overlay && (dynamic_cast<app::message_overlay*>(overlays.back().get()) != nullptr);
        /* An inline overlay is drawn *into* the shell rather than over it, so
         * the shell must not fade out behind one -- see component::is_inline. */
        bool top_is_inline = has_overlay && overlays.back()->is_inline();
        bool fading_out_inline = !has_overlay && old_overlay && old_overlay->is_inline();
        bool inline_overlay = top_is_inline || fading_out_inline;

        if(has_overlay) {
            for(int i=static_cast<int>(overlays.size())-1; i >= 0; i--) {
                if(i > 0 && i == static_cast<int>(overlays.size())-1 && question_over_program()) {
                    continue;
                }
                if(overlays[i]->is_opaque()) {
                    overlay_begin = i;
                    render_menu = false;
                    break;
                }
            }
        }

        auto now = std::chrono::steady_clock::now();
        // TODO: somehow fix this.... god this is gonna be a huge mess
        double overlay_progress = utils::progress(now, overlay_fade_time, overlay_fade_length);
        const auto arriving = [&] {
            const double t = overlay_progress*std::chrono::duration<double>(overlay_fade_length).count();
            const double end = 1.0 - std::exp(-std::chrono::duration<double>(overlay_fade_length).count()/ease_time_constant);
            return (1.0 - std::exp(-t/ease_time_constant))/end;
        };
        double dir_progress = inline_overlay ? inline_overlay_progress()
            : overlay_fade_direction == transition_direction::in ? arriving() : 1.0 - overlay_progress;
        bool overlay_transition = overlay_progress < 1.0;
        // Consider fade-out of a message overlay (stored as old_overlay) as part of the transition too
        bool fading_out_message = (!has_overlay && overlay_transition && old_overlay && (dynamic_cast<app::message_overlay*>(old_overlay.get()) != nullptr));
        // If a message overlay is appearing/disappearing, still render menu during transition
        /* An overlay may ask for the shell to be drawn underneath it at a
         * strength of its own choosing -- the boot splash does, so the crossbar
         * is already there when its black lifts. */
        float overlay_visibility = has_overlay ? overlays.back()->shell_visibility() : -1.0f;
        bool allow_menu = render_menu || overlay_visibility >= 0.0f
            || ((top_is_message || fading_out_message) && overlay_transition);
        bool fade_menu = !inline_overlay && (overlay_transition || has_overlay || fading_out_message);
        if(allow_menu){
            if(overlay_visibility >= 0.0f) {
                renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, overlay_visibility));
                fade_menu = true;   // so the matching pop still happens below
            } else if(fade_menu) {
                /* Opacity alone: the blend is straight, and taking the colour down
                 * as well sends every fade through a dark patch. */
                float s = 1.0f - static_cast<float>(dir_progress);
                renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, s));
            }
            // Quick zoom via gui_renderer helper so viewport/scissor are applied per draw
            const bool pushed_zoom = (top_is_message || fading_out_message);
            if(pushed_zoom) {
                float scale = static_cast<float>(glm::mix(1.0, 0.85, dir_progress));
                renderer.push_zoom(scale);
            }
            // Render the entire XMB UI (menu and clock) within the zoom scope
            menu.render(renderer);

            /*
             * The option list takes the right-hand band of the screen and the
             * clock sits in it, so the clock stands down while one is open. See
             * shell::has_inline_overlay.
             *
             * **A notification stands it down too.** The console's toast lands in
             * the clock's own corner — top edge 0.075 against a bar occupying
             * 0.069..0.123 — and in every frame of every capture where a toast is
             * up, there is no clock behind it (docs/NOTIFICATIONS.md §3a). Two
             * things do share that corner; the notification simply wins it.
             */
            if(!has_inline_overlay() && !notifications.visible()) {
            /*
             * The clock, on the console's glass bar.
             *
             * Re-measured off a cleaner reference (2026-08-15, a 623x114
             * crop) and the numbers corrected the first attempt twice over:
             *
             *   - The fill is *almost nothing*. Inside reads 46,57,84 against an
             *     outside of 50,60,87 — four levels. The bar is a rim with a
             *     breath of shade behind it, not a dark plate, and drawing it as
             *     a plate is what made it look painted on.
             *   - The rim is the same brightness the whole way round,
             *     ~111,119,138 along the top, the bottom and the left alike. The
             *     earlier "lit from above" reading came from a smaller, dimmer
             *     crop and is withdrawn.
             *   - The corners really are rounded: sampling inward from one, the
             *     edge ramps 88, 112, 130, 138 before settling at ~131, i.e. a
             *     radius of about four pixels on a 58-pixel bar, which is where
             *     the stepped corner below comes from.
             *
             * Everything goes through srgb_colour(): the swapchain is sRGB and
             * the shaders are linear.
             */
            const auto clock_text = utils::clock_text(config::CONFIG.dateTimeFormat);
            const float aspect = static_cast<float>(renderer.aspect_ratio);
            const float px = 1.0f/static_cast<float>(renderer.frame_size.width);
            const float py = 1.0f/static_cast<float>(renderer.frame_size.height);

            /*
             * Every figure below is measured off the real console under RPCS3 —
             * see docs/research/CLOCK-AND-REPEAT.md, which records the method and the
             * evidence for each one. The bar this replaced was drawn from a
             * photograph and was wrong in five separate ways (§2.6): a hard
             * bright rim where the console has a soft gradient, a blue fill
             * three times too strong where the console's is near-black, a dark
             * line outside the rim that does not exist, a closed right end, and
             * the wrong corner radius.
             */
            constexpr float bar_top    = 0.06944f;    // 75 of 1080
            constexpr float bar_h      = 0.05370f;    // 58
            constexpr float bar_left   = 0.69219f;    // 1329 of 1920
            constexpr float bar_radius = 0.086f;      // 5 px on a 58 px bar
            /*
             * **The bar has no right end.** At the top and bottom rows the rim
             * runs unbroken to the last column of the frame; there is no cap and
             * no rounded right corner anywhere on screen. It is anchored off the
             * right edge and clipped by it, so it is drawn past 1.0 and the
             * right-hand corners simply never appear.
             */
            const float bar_y = bar_top;
            const float bar_x = bar_left;
            const float bar_w = 1.0f - bar_left;

            /*
             * **Two layers, nine numbers** — the console's bar decomposes into a
             * black fill with a white glow over it, and §2.4 solves both per row.
             *
             * The glow is emphatically **not a linear ramp**. It falls away
             * steeply, and an earlier attempt here that ramped 0.353 linearly
             * over eight pixels put roughly twice the light through the middle
             * of the gradient — which is what made the bar read as a lit tube
             * rather than as glass (the author: *"the outline glass refraction looks
             * weird as fuck"*). These are the measured figures.
             *
             * The fill does **not** cover the outermost row: §2.4 solves it to
             * s = -0.0005 there, i.e. the rim sits outside the fill.
             */
            /*
             * **In linear light, not sRGB.** §2.4's figures are sRGB alphas from
             * a console that blended in sRGB; this renderer's shaders blend in
             * linear because the swapchain is sRGB and converts on write. Handing
             * 0.3529 straight to a linear blend puts 166 of 255 on screen where
             * the console puts 90 — the bar glowed like a lit tube.
             *
             * A single draw cannot match an sRGB blend over every background, so
             * this matches the one that matters: **over black**. §2.2 shows the
             * fill is completely invisible at night and the rim is the only part
             * of the bar there is, and §2.4 notes the night frame is a direct
             * readout of the module's premultiplied white — so the console's
             * alpha *is* its over-black value, and converting that through
             * sRGB->linear makes the night case exact.
             */
            const auto to_linear = [](float c) {
                return c <= 0.04045f ? c/12.92f
                                     : std::pow((c + 0.055f)/1.055f, 2.4f);
            };
            const std::array<float, 9> glow{
                to_linear(0.3529f), to_linear(0.2659f), to_linear(0.1910f),
                to_linear(0.1275f), to_linear(0.0776f), to_linear(0.0408f),
                to_linear(0.0129f), to_linear(0.0055f), to_linear(0.0051f),
            };
            constexpr float fill_alpha = 0.049f;

            /*
             * Drawn as nested outlines of the bar, one per 1080-line pixel of the
             * gradient, each a strip whose colour runs from one figure to the
             * next. So it scales with the screen, and the corners carry the same
             * falloff as the edges. A rectangle per row and column took 750 draws.
             */
            constexpr float unit = 1.0f/1080.0f;
            constexpr int corner_steps = 4;
            using outline = std::array<glm::vec2, 2*(corner_steps + 1) + 2>;
            const auto outline_at = [&](float d) {
                outline o{};
                std::size_t n = 0;
                const float radius = std::max(0.0f, bar_radius*bar_h - d);
                const float left = bar_x*aspect + d;
                const float top = bar_y + d;
                const float bottom = bar_y + bar_h - d;
                o[n++] = {1.0f + 8.0f*px, top};
                for(int k = 0; k <= corner_steps; k++) {
                    const float a = 1.5707963f*static_cast<float>(k)/corner_steps;
                    o[n++] = {(left + radius - radius*std::sin(a))/aspect, top + radius - radius*std::cos(a)};
                }
                for(int k = 0; k <= corner_steps; k++) {
                    const float a = 1.5707963f*static_cast<float>(k)/corner_steps;
                    o[n++] = {(left + radius - radius*std::cos(a))/aspect, bottom - radius + radius*std::sin(a)};
                }
                o[n++] = {1.0f + 8.0f*px, bottom};
                return o;
            };
            const auto strip = [&](const outline& a, const outline& b, glm::vec4 ca, glm::vec4 cb) {
                for(std::size_t k = 0; k + 1 < a.size(); k++) {
                    renderer.draw_quad(std::array{
                        simple_renderer::vertex_data{a[k], ca, {0.0f, 0.0f}},
                        simple_renderer::vertex_data{a[k + 1], ca, {1.0f, 0.0f}},
                        simple_renderer::vertex_data{b[k], cb, {0.0f, 1.0f}},
                        simple_renderer::vertex_data{b[k + 1], cb, {1.0f, 1.0f}},
                    });
                }
            };
            renderer.draw_rect(glm::vec2{bar_x + unit/aspect, bar_y + unit}, glm::vec2{bar_w, bar_h - 2.0f*unit},
                glm::vec4(0.0f, 0.0f, 0.0f, fill_alpha));
            auto outer = outline_at(0.0f);
            const auto white = [](float a) { return glm::vec4(1.0f, 1.0f, 1.0f, a); };
            for(std::size_t k = 0; k < glow.size(); k++) {
                /* A figure is a whole pixel's, so it belongs to the pixel's middle. */
                const auto inner = outline_at((static_cast<float>(k) + 0.5f)*unit);
                strip(outer, inner, white(glow[k == 0 ? 0 : k - 1]), white(glow[k]));
                outer = inner;
            }

            /*
             * The type: Rodin Regular at 0.023611 H. The fit closes three ways
             * (§3) — it reproduces the measured ink box to zero error, it is the
             * same 17 px at 720p that §5.4 reached from an unrelated capture,
             * and 20/25.5 = 0.784 em against Rodin's documented 0.780 cap.
             *
             * The glyph is 32 px square, centred on the bar's centre, 12 px right
             * of the text's ink. Both are laid out from the *right*, because the
             * console anchors this module to the frame's right edge.
             */
            constexpr float glyph_size   = 0.02963f;                  // 32 of 1080
            constexpr float glyph_right  = 0.940104f;                 // 1805 of 1920
            constexpr float text_gap     = 0.00625f;                  // 12 of 1920
            /*
             * **Twice the measured em**, because this renderer's `scale` is not
             * the em: `font_renderer::text_bounds` returns `scale * 0.5` as the
             * height, so a scale of s draws an em of s/2 in screen-height
             * fractions. The console's face is 0.023611 H (25.5 px at 1080p,
             * §3), so the scale that produces it is 0.047222. Passing the
             * measured figure straight in drew the clock at half size.
             */
            constexpr float clock_em     = 2.0f*0.023611f;

            const float text_w = renderer.measure_text(clock_text, clock_em).x;
            const float glyph_x = glyph_right - glyph_size/aspect;
            const float text_x  = glyph_x - text_gap - text_w
                + static_cast<float>(config::CONFIG.dateTimeOffset);
            /*
             * **The measured ink top**, not a computed centre. `draw_text`
             * takes the top of the ink rather than a baseline or a centre, and
             * deriving this from the bar's middle minus half the em put the
             * clock 15 px high — the em is not the cap band. §3 measures the
             * string's ink at y 94..115 of 1080, whose top is this fraction, and
             * that lands the 20 px cap band centred on the bar's own centre
             * (104) to within the one pixel the console itself sits low.
             */
            constexpr float text_ink_top = 0.087037f;   // y = 94 of 1080
            const float text_y = text_ink_top;

            /*
             * The shadow is a **soft halo, not an offset copy** (§4): offset
             * +4,+4, reaching about 8 px, surrounding every glyph rather than
             * trailing it.
             *
             * **Black, not the firmware's 0.25 grey.** The RCO declares
             * `shadowRed/Green/Blue="0.25"` at α 1, and §7 records that neither
             * capture fits it: over black the halo measures 0.07..0.30 of 255,
             * i.e. *invisible*, while over the day background it darkens by a
             * flat ~18. A 0.25 grey cannot do the first — drawn over a black
             * XMB corner it *lightens*, which is exactly the grey ghost this
             * replaced. Source-over black reproduces the invisibility exactly
             * and the darkening in the right direction; the flatness across
             * channels is the part §7 leaves open, and a darken blend this
             * renderer does not have is the hypothesis for it.
             *
             * Three passes rather than a blur, weighted to the measured radial
             * profile (peak two pixels out, gone by eight).
             */
            {
                constexpr std::array<std::tuple<float, float, float>, 3> halo{{
                    {2.0f, 2.0f, 0.05f}, {4.0f, 4.0f, 0.10f}, {6.0f, 6.0f, 0.04f},
                }};
                for(const auto& [ox, oy, a] : halo) {
                    renderer.draw_text(clock_text, text_x + ox*px, text_y + oy*py,
                        clock_em, glm::vec4(0.0f, 0.0f, 0.0f, a));
                }
            }

            render_clock_glyph(renderer);
            renderer.draw_text(clock_text, text_x, text_y, clock_em,
                glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
            }

            /* No news ticker. The PS3's XMB carries only the clock up here, and
             * a marquee scrolling through a narrow clip window reads as a
             * rendering fault rather than a feature. The component is kept so
             * it can be reinstated deliberately. */
            if(pushed_zoom) renderer.pop_zoom();
            if(fade_menu) {
                renderer.pop_color();
            }

        }

        /* Right under the window that wants it: over any screen that is open below. */
        const auto darken = [&] {
            if(darkness > 0.0f) {
                renderer.draw_rect({0.0f, 0.0f}, {1.0f, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, darkness));
            }
        };
        const bool window_open = wanted_darkness() > 0.0f;
        /* See component::is_window. */
        const auto window_scale = [&](const component& c) {
            return c.is_window() ? 1.0f + 0.10f*static_cast<float>(1.0 - dir_progress) : 1.0f;
        };
        bool enable_cursor = false;
        for(unsigned int i=overlay_begin; i < overlays.size(); i++) {
            if(window_open && i == overlays.size()-1) {
                darken();
            }
            if(i == overlays.size()-1 && overlay_transition) {
                renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, static_cast<float>(dir_progress)));
                renderer.push_zoom(window_scale(*overlays[i]));
                overlays[i]->render(renderer, this);
                renderer.pop_zoom();
                renderer.pop_color();
            } else {
                overlays[i]->render(renderer, this);
            }
            enable_cursor = overlays[i]->enable_cursor();
        }
        if(!window_open) {
            darken();
        }
        if(overlay_transition && overlay_fade_direction == transition_direction::out && old_overlay) {
            renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, static_cast<float>(dir_progress)));
            renderer.push_zoom(window_scale(*old_overlay));
            old_overlay->render(renderer, this);
            renderer.pop_zoom();
            renderer.pop_color();
        } else if(old_overlay) {
            // Fade-out finished; if it was a message overlay, drop background blur now
            if(dynamic_cast<app::message_overlay*>(old_overlay.get()) != nullptr) {
                set_blur_background(false);
            }
            old_overlay.reset();
        }

        if(enable_cursor) {
            constexpr float cursor_size = 0.05f;
            if(cursorTexture && cursorTexture->loaded) {
                renderer.draw_image(*cursorTexture,
                    cursor_position.x - (cursor_size/2.0f)/renderer.aspect_ratio,
                    cursor_position.y - cursor_size/2.0f,
                    cursor_size, cursor_size);
            } else {
                renderer.draw_rect(glm::vec2{
                        cursor_position.x - (cursor_size/6.0f)/renderer.aspect_ratio,
                        cursor_position.y - cursor_size/6.0f
                    },
                    glm::vec2{(cursor_size/3.0f)/renderer.aspect_ratio, cursor_size/3.0f},
                    glm::vec4{1.0f, 1.0f, 1.0f, 0.85f});
            }
        }

        /* **Last, over everything.** A toast is not on the overlay stack: it
         * outlives the screen that raised it and belongs on top of whatever is
         * up, exactly as the clock bar does (docs/NOTIFICATIONS.md §5.1). */
        notifications.render(renderer, this);

        float debug_y = 0.0;
        if(config::CONFIG.showFPS) {
            renderer.draw_text("FPS: {:.2f}"_(win->currentFPS), 0, debug_y, 0.05f, glm::vec4(0.7f, 0.7f, 0.7f, 1.0f));
            debug_y += 0.025f;
        }
        if(config::CONFIG.showMemory) {
            vk::DeviceSize budget{}, usage{};
            for(const auto& b : allocator.getHeapBudgets()) {
                budget += b.budget;
                usage += b.usage;
            }
            constexpr double mb = 1024.0*1024.0;
            auto u = static_cast<double>(usage)/mb;
            auto b = static_cast<double>(budget)/mb;
            renderer.draw_text("Video Memory: {:.2f}/{:.2f} MB"_(u, b), 0, debug_y, 0.05f, glm::vec4(0.7f, 0.7f, 0.7f, 1.0f));
            debug_y += 0.025f;
        }
    }

    /*
     * Watch the providers for the two things the console notifies about.
     *
     * The firmware states its own trigger list, in the text for the setting that
     * turns these off: *"Sets whether or not to notify when Friends are online
     * or when a message has been received from a Friend"*
     * (`sysconf_plugin/msg_notification_message_explanation`). Those two, and
     * nothing else invented alongside them.
     *
     * Cheap enough to run every tick: both providers answer `revision()` with a
     * counter, and the snapshot is only taken when that counter moves.
     *
     * **Each trigger has its own switch**, under Settings > System Settings >
     * Notification Messages. The snapshot is still taken and the seen-sets still
     * updated when a switch is off — only the toast is skipped — so turning one
     * back on does not then announce everything that happened while it was off.
     */
    void shell::poll_notifications() {
        using kind = app::notification_center::kind;

        /* A Friend coming online. Offline -> anything-else is the transition;
         * going the other way is not (Sony's manual lists sign-out too, but the
         * firmware's own setting text does not — docs/NOTIFICATIONS.md §5.3). */
        auto& friends_provider = ::friends::current();
        if(const auto rev = friends_provider.revision(); rev != friends_revision_seen) {
            friends_revision_seen = rev;

            /* Otherwise signing in just never finishes, and nothing says why. */
            if(auto detail = friends_provider.detail(); detail != friends_detail_seen) {
                friends_detail_seen = std::move(detail);
                if(friends_detail_seen == "no-plugin") {
                    notify(kind::caution, "Discord needs the XMB plugin."_());
                }
            }

            std::map<std::string, bool, std::less<>> now;
            for(const auto& f : friends_provider.list()) {
                /*
                 * **Never toast yourself.** The provider's list carries your own
                 * record alongside the Friends (`is_me`, docs/FRIENDS.md §1.4c),
                 * and it transitions exactly like theirs — so signing in, or
                 * setting your own status to Offline from the Status screen, was
                 * announcing "you are now online" to yourself (2026-08-20).
                 *
                 * The firmware's trigger list is *"when Friends are online"*
                 * (§1.4); you are not one of your own Friends. Skipped before the
                 * seen-map is written as well as before the toast, so your row can
                 * never hold a transition for a later pass to find.
                 */
                if(f.is_me) {
                    continue;
                }
                const bool online = f.status != ::friends::friend_status::offline;
                now.emplace(f.id, online);

                if(!friends_seeded) {
                    continue;
                }
                const auto it = friend_was_online.find(f.id);
                if(it == friend_was_online.end() || it->second == online) {
                    continue;
                }
                /*
                 * **Going offline is a notification too.** Sony's manual lists
                 * signing out as a trigger while the setting's own text mentions
                 * only coming online, and that conflict was left open — until
                 * `msg_friend_offline` ("%1 is now offline.") turned up beside
                 * `msg_friend_online` in `system_plugin`. The console would not
                 * ship the string if it never drew it.
                 */
                if(!online) {
                    if(config::CONFIG.notifyFriendOffline) {
                        notify(kind::friend_, f.display_name + " is now offline.");
                    }
                    continue;
                }
                if(!config::CONFIG.notifyFriendOnline) {
                    continue;
                }
                /*
                 * **Sony's own words**, `system_plugin/msg_friend_online` —
                 * found 2026-08-20 in the very RCO the toast art comes from,
                 * after an earlier pass here guessed "%1 has signed in." and
                 * said so. It is "%1 is now online."
                 */
                notify(kind::friend_, f.display_name + " is now online.");
            }
            friend_was_online = std::move(now);
            friends_seeded = true;
        }

        /* A message arriving. New id in the Received box, unread. */
        auto& messages_provider = ::messages::current();
        if(const auto rev = messages_provider.revision(); rev != messages_revision_seen) {
            messages_revision_seen = rev;

            std::set<std::string, std::less<>> now;
            for(const auto& m : messages_provider.list()) {
                if(m.which != ::messages::box::received) {
                    continue;
                }
                now.insert(m.id);

                if(!messages_seeded || m.read || messages_seen.contains(m.id)
                    || !config::CONFIG.notifyMessage) {
                    continue;
                }
                /*
                 * **`system_plugin/msg_got_msg`, verbatim — and it is literally
                 * three lines**, which is what `notification_b`'s three labels
                 * are *for*:
                 *
                 *     A message has been received.
                 *     Sender: %1
                 *     Subject: %2
                 *
                 * Ours used to invent "Message received" / name / subject, which
                 * was the right shape by luck and the wrong words.
                 */
                notify(kind::friend_, std::vector<std::string>{
                    "A message has been received.",
                    "Sender: " + m.correspondent_name,
                    "Subject: " + m.subject});
            }
            messages_seen = std::move(now);
            messages_seeded = true;
        }
    }

    /*
     * Raise a toast, and make the sound the console makes. `snd_system_ok` is
     * the console's own 301 ms beep and is already installed; which of the three
     * system samples a *notification* plays is an assumption until a capture
     * with audio settles it (docs/NOTIFICATIONS.md §1.3).
     */
    void shell::notify(app::notification_center::kind icon, std::string line) {
        notify(icon, std::vector<std::string>{std::move(line)});
    }

    void shell::notify(app::notification_center::kind icon, std::vector<std::string> lines) {
        using kind = app::notification_center::kind;
        const bool was_idle = !notifications.busy();
        notifications.raise(icon, std::move(lines));

        /*
         * **Only a trophy makes a noise** (2026-08-20: *"turn off sounds
         * for when people come online as well. it should only have a sound for
         * trophies"*).
         *
         * `snd_trophy` is the console's own, straight out of `system_plugin.rco`
         * — and it is verifiably the right sample: its partials come out at 524,
         * 784, 1049, 1571 and 2099 Hz, and a reference recording of a real PS3
         * trophy pop has the same five to the hertz. Nothing was downloaded; the
         * firmware had it.
         *
         * A queued toast makes its noise when it *comes up*, not when it was
         * asked for — hence `was_idle`.
         */
        const bool is_trophy = icon == kind::trophy_bronze || icon == kind::trophy_silver
            || icon == kind::trophy_gold || icon == kind::trophy_platinum;
        if(is_trophy && was_idle && notifications.busy() && trophy_sound) {
            if(sdl::mix::PlayChannel(-1, trophy_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(trophy): {}", sdl::mix::GetError());
            }
        }
    }

    /* Starts or stops the looping ambience to match the config. -1 loops
     * forever, which is what "on repeat" means here: the shell is running for
     * as long as the desktop is. */
    void shell::apply_background_music(std::chrono::milliseconds fade) {
        if(!background_music) {
            return;
        }
        /* Not over a game: that has its own sound. */
        if(config::CONFIG.backgroundMusic && !ingame_mode && !media_playing) {
            /* Music that is on its way *out* still counts as playing, so
             * toggling the setting off and straight back on would return here
             * and then let the fade finish into silence. Cut it and start
             * again instead. */
            if(sdl::mix::FadingMusic() == sdl::mix::fading_out) {
                sdl::mix::HaltMusic();
            } else if(sdl::mix::PlayingMusic() != 0) {
                return;
            }
            const int result = fade > std::chrono::milliseconds(0)
                ? sdl::mix::FadeInMusic(background_music.get(), -1, static_cast<int>(fade.count()))
                : sdl::mix::PlayMusic(background_music.get(), -1);
            if(result == -1) {
                spdlog::warn("sdl::mix::PlayMusic: {}", sdl::mix::GetError());
            } else {
                spdlog::debug("Background ambience started with a {} ms fade", fade.count());
            }
        } else {
            /* Faded, not cut: switching the setting off mid-note is a click. */
            sdl::mix::FadeOutMusic(600);
        }
    }

    void shell::ensure_video_background() {
        if(config::CONFIG.backgroundType != config::config::background_type::video || video_render) {
            return;
        }
        /* Over a game there is no background to draw, and decoding one would
         * cost the game frames for nothing. */
        if(ingame_mode) {
            return;
        }
        const auto& path = config::CONFIG.backgroundVideo;
        if(path.empty()) {
            spdlog::error("background-type is \"video\" but background-video is not set");
            return;
        }
        if(!std::filesystem::exists(path)) {
            spdlog::error("Background video {} does not exist", path.string());
            return;
        }
        video_render = std::make_unique<render::video_background>(device, allocator, path,
            config::CONFIG.backgroundVideoRect, config::CONFIG.backgroundVideoSharpness);
        video_render->preload({backgroundRenderPass.get()}, win->config.sampleCount, win->pipelineCache.get());
        video_render->prepare(swapchainImages.size());
    }

    void shell::reload_background() {
        if(config::CONFIG.backgroundType == config::config::background_type::image) {
            backgroundTexture = std::make_unique<texture>(device, allocator);
            loader->loadTexture(backgroundTexture.get(), config::CONFIG.backgroundImage);
        }
    }
    void shell::reload_button_icons() {
        auto controller_type = get_controller_type();

        if(!promptDisc) {
            promptDisc = std::make_unique<texture>(device, allocator);
            constexpr int n = 96;
            promptDisc->create_image(n, n);
            loader->loadTexture(promptDisc.get(), LoaderFunction([](uint8_t* p, size_t size) {
                for(int y = 0; y < n; y++) {
                    for(int x = 0; x < n; x++) {
                        const auto i = static_cast<size_t>(y*n + x)*4;
                        if(i + 3 >= size) { return; }
                        const float d = std::hypot(static_cast<float>(x) - (n - 1)/2.0f, static_cast<float>(y) - (n - 1)/2.0f);
                        p[i] = p[i + 1] = p[i + 2] = 255;
                        p[i + 3] = static_cast<uint8_t>(255.0f*std::clamp((n/2.0f - 1.0f - d)/5.0f, 0.0f, 1.0f));
                    }
                }
            }));
        }

        for(std::underlying_type_t<action> i = std::to_underlying(action::none)+1; i < std::to_underlying(action::_length); i++) {
            auto a = static_cast<action>(i);
            if(controller_type == "none") {
                continue;
            }

            std::string_view name = utils::enum_name(a);
            std::filesystem::path icon_name = config::CONFIG.asset_directory / "icons" / std::format("icon_button_{}_{}.png", controller_type, name);
            std::filesystem::path fallback_icon = config::CONFIG.asset_directory / "icons" / std::format("icon_button_default_{}.png", name);

            /*
             * Not every action has a face on the pad. The shoulder and
             * Start/Select actions the on-screen keyboard uses have no prompt
             * art in the icon set — nothing draws a prompt for them — so asking
             * the loader for one only produced four "Failed to load image"
             * errors at every start (2026-08-20). Leave the slot null,
             * which is what the fallback would have amounted to anyway.
             */
            std::error_code ec;
            if(!std::filesystem::is_regular_file(icon_name, ec)
                && !std::filesystem::is_regular_file(fallback_icon, ec)) {
                continue;
            }

            buttonTextures[i] = std::make_unique<texture>(device, allocator);
            loader->loadTexture(buttonTextures[i].get(), existing_asset_or_fallback(std::move(icon_name), std::move(fallback_icon)));
        }
    }
    std::string shell::get_controller_type() const {
        auto type = config::CONFIG.controllerType;
        if(type == "auto") {
            if(win->controllers.empty()) {
                return "keyboard";
            }
            for(const auto& [id, controller] : win->controllers) {
                sdl::GameControllerType ctype = sdl::GameControllerGetType(controller.get());
                if(ctype == sdl::GameControllerTypeValues::PS4 ||
                   ctype == sdl::GameControllerTypeValues::PS5) {
                    return "playstation";
                } else if(ctype == sdl::GameControllerTypeValues::XBOX360 ||
                          ctype == sdl::GameControllerTypeValues::XBOXONE) {
                    return "xbox";
                }
                std::string_view name = sdl::GameControllerName(controller.get());
                if(name == "Steam Virtual Gamepad" || name == "Steam Controller") {
                    return "steam";
                }
            }
            return "ouya"; // totally sensible default :P
        }
        return type;
    }

    /*
     * The shell is one process and the XMB over a game another: a window of its
     * own that waits out of sight, and the only thing that reads the pads whatever
     * has the focus (overlay.cppm). It is started from here and goes when we go.
     *
     * A moment after the start, so that neither it nor Steam gets in the way of
     * coming up.
     */
    void shell::tick_companions() {
        if(ingame_mode || win->config.headless) {
            return;
        }
        if(!companions_started && std::chrono::steady_clock::now() - began > std::chrono::seconds(6)) {
            companions_started = true;
            if(config::CONFIG.ingameXmb && (stage::inside() || std::getenv("WAYLAND_DISPLAY") != nullptr)) {
                std::error_code ec;
                const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
                if(!ec) {
                    stage::start({self.string(), "--overlay", "--with", std::to_string(::getpid())});
                }
            }
            if(config::CONFIG.steamInBackground && steam::installed()) {
                steam::start();
            }
        }
        if(!companions_started) {
            return;
        }
        pads.hold(!pads_word.empty() ? pads_word : stage::inside() || win->focused() ? "front" : "");
        if(pads.ps_pressed()) {
            session::show_game();
        }
    }

    void shell::tick() {
        if(background_only) {
            return;
        }

        /* Whatever is on screen: the menu is not drawn while a game is starting. */
        session::poll();
        tick_companions();
        poll_notifications();
        tick_hold();

        for(unsigned int i=0; i<overlays.size(); i++) {
            auto res = overlays[i]->tick(this);
            if(res & result::close) {
                remove_overlay(i);
                i--;
            }
            handle(res);
        }
        poll_mouse();
        tick_cursor();
    }

    void shell::dispatch(const event& event) {
        if(background_only) {
            return;
        }
        /* Nothing reacts until the shell has started: see startup_overlay. A key
         * still held then has to be pressed again. */
        for(const auto& overlay : overlays) {
            if(const auto* starting = dynamic_cast<app::startup_overlay*>(overlay.get()); starting && starting->holds_input()) {
                held_direction.reset();
                return;
            }
        }

        /*
         * Meaningful input restarts the button-prompt row's visible window, so
         * it comes back when you move and hides again when you stop.
         *
         * Only events that carry an action count. A connected pad streams
         * joystick_axis events continuously from stick noise alone — measured
         * here at tens per second with nothing touching the controller — and
         * counting those as activity pins the row on screen forever, which is
         * exactly what it did before this filter. Mouse motion is excluded for
         * the same reason: neither is a deliberate move to a row.
         */
        if(event.action != action::none) {
            note_activity();
            switch(event.action) {
                case action::left:  wave_render->stir(-1.0f, 0.0f); break;
                case action::right: wave_render->stir(1.0f, 0.0f); break;
                case action::up:    wave_render->stir(0.0f, 1.0f); break;
                case action::down:  wave_render->stir(0.0f, -1.0f); break;
                default: break;
            }
        }

        for(int i=static_cast<int>(overlays.size())-1; i >= 0; i--) {
            auto& e = overlays[i];
            if(e->enable_cursor() && handle_cursor(event)) {
                return;
            }

            result res = result::unsupported;
            if(auto* recv = dynamic_cast<event_receiver*>(e.get())) {
                res = recv->on_event(event);
            } else if(auto* recv = dynamic_cast<action_receiver*>(e.get())) {
                res = recv->on_action(event.action);
            }

            if(res == result::unsupported) {
                if(auto* d = event.get<events::joystick_axis>()) {
                    if(auto* recv = dynamic_cast<joystick_receiver*>(e.get())) {
                        res = recv->on_joystick(static_cast<unsigned int>(d->index), d->x, d->y);
                    }
                } else if(auto* d = event.get<events::mouse_move>()) {
                    if(auto* recv = dynamic_cast<mouse_receiver*>(e.get())) {
                        res = recv->on_mouse_move(d->x, d->y);
                    }
                } else if(auto* d = event.get<events::mouse_scroll>()) {
                    if(auto* recv = dynamic_cast<mouse_receiver*>(e.get())) {
                        res = recv->on_mouse_scroll(d->x);
                    }
                }
            }

            if(res != result::unsupported) {
                if(res & result::close) {
                    remove_overlay(i);
                    i--;
                }
                handle(res);
                return;
            }
        }

        const auto res = menu.on_action(event.action);
        if(on_back_out && event.action == action::cancel && (res & result::error_rumble)) {
            on_back_out();
            return;
        }
        handle(res);
    }

    void shell::poll_mouse()
    {
        int x = 0;
        int y = 0;
        std::uint32_t buttons = SDL_GetMouseState(&x, &y);
        glm::ivec2 position{x, y};

        const float width = static_cast<float>(std::max(1u, win->swapchainExtent.width));
        const float height = static_cast<float>(std::max(1u, win->swapchainExtent.height));
        const glm::vec2 normalized{
            glm::clamp(static_cast<float>(position.x) / width, 0.0f, 1.0f),
            glm::clamp(static_cast<float>(position.y) / height, 0.0f, 1.0f)
        };

        glm::ivec2 relative{0, 0};
        if(mouse_state_initialized) {
            relative = position - last_mouse_position;
        }

        /* The pointer is there while the mouse is being used, and not before that. When it
         * comes into the window its place jumps; that is not somebody moving it. */
        const bool inside = SDL_GetMouseFocus() != nullptr;
        const auto now = std::chrono::steady_clock::now();
        if(inside && mouse_was_inside && ((mouse_state_initialized && position != last_mouse_position) || buttons != last_mouse_buttons)) {
            mouse_used = now;
        }
        mouse_was_inside = inside;
        if(const bool show = mouse_used && now - *mouse_used < std::chrono::seconds(2); show != pointer_shown) {
            pointer_shown = show;
            SDL_ShowCursor(show ? 1 : 0);
        }

        if(!mouse_state_initialized || position != last_mouse_position) {
            dispatch(event{
                action::none,
                events::mouse_move{
                    normalized.x,
                    normalized.y,
                    static_cast<float>(relative.x) / width,
                    static_cast<float>(relative.y) / height
                }
            });
        }

        for(int button = SDL_BUTTON_LEFT; button <= SDL_BUTTON_X2; ++button) {
            const std::uint32_t mask = SDL_BUTTON(button);
            const bool was_down = (last_mouse_buttons & mask) != 0;
            const bool is_down = (buttons & mask) != 0;
            if(is_down && !was_down) {
                dispatch(event{
                    action::none,
                    events::mouse_button_down{to_logical_mouse_button(button)}
                });
            } else if(!is_down && was_down) {
                dispatch(event{
                    action::none,
                    events::mouse_button_up{to_logical_mouse_button(button)}
                });
            }
        }

        last_mouse_position = position;
        last_mouse_buttons = buttons;
        mouse_state_initialized = true;
    }

    void shell::tick_cursor()
    {
        const bool cursor_enabled = std::ranges::any_of(overlays, [](const auto& overlay) {
            return overlay->enable_cursor();
        });
        if(!cursor_enabled) {
            cursor_joystick_delta = glm::vec2{0.0f, 0.0f};
            return;
        }
        if(cursor_joystick_delta.x == 0.0f && cursor_joystick_delta.y == 0.0f) {
            return;
        }
        cursor_position = glm::clamp(cursor_position + cursor_joystick_delta, glm::vec2{0.0f}, glm::vec2{1.0f});
        dispatch<events::cursor_move>(action::none, cursor_position.x, cursor_position.y);
    }

    bool shell::handle_cursor(const event& event)
    {
        if(auto* d = event.get<events::mouse_move>()) {
            cursor_position = glm::vec2{d->x, d->y};
            dispatch<events::cursor_move>(action::none, cursor_position.x, cursor_position.y);
            return true;
        }
        if(auto* d = event.get<events::joystick_axis>()) {
            if(d->index == events::logical_joystick_index::right) {
                constexpr float controller_cursor_speed = 1.0f;
                cursor_joystick_delta = (glm::vec2{d->x, d->y} / 100.0f) * controller_cursor_speed;
                if(std::abs(d->x) < 0.1f) {
                    cursor_joystick_delta.x = 0.0f;
                }
                if(std::abs(d->y) < 0.1f) {
                    cursor_joystick_delta.y = 0.0f;
                }
                return true;
            }
        }
        return false;
    }

    void shell::handle(result result) {
        if(result & result::error_rumble) {
            if(config::CONFIG.controllerRumble) {
                for(const auto& [id, controller] : win->controllers) {
                    sdl::GameControllerRumble(controller.get(), 1000, 10000, 100);
                }
            }
        }
        if(result & result::ok_sound) {
            spdlog::debug("sound: ok");
            if(ok_sound && sdl::mix::PlayChannel(-1, ok_sound.get(), 0) == -1) {
                spdlog::error("sdl::mix::PlayChannel: {}", sdl::mix::GetError());
            }
        }
        if(result & result::confirm_sound) {
            spdlog::debug("sound: confirm");
            if(confirm_sound && sdl::mix::PlayChannel(-1, confirm_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(confirm): {}", sdl::mix::GetError());
            }
        }
        if(result & result::cancel_sound) {
            spdlog::debug("sound: cancel");
            if(cancel_sound && sdl::mix::PlayChannel(-1, cancel_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(cancel): {}", sdl::mix::GetError());
            }
        }
        if(result & result::osk_enter_sound) {
            spdlog::debug("sound: oskenter");
            if(osk_enter_sound && sdl::mix::PlayChannel(-1, osk_enter_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(oskenter): {}", sdl::mix::GetError());
            }
        }
        if(result & result::osk_cancel_sound) {
            spdlog::debug("sound: oskcancel");
            if(osk_cancel_sound && sdl::mix::PlayChannel(-1, osk_cancel_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(oskcancel): {}", sdl::mix::GetError());
            }
        }
        if(result & result::back_sound) {
            spdlog::debug("sound: back");
            if(back_sound && sdl::mix::PlayChannel(-1, back_sound.get(), 0) == -1) {
                spdlog::debug("PlayChannel(back): {}", sdl::mix::GetError());
            }
        }
    }

    /* The four directions repeat while held; everything else fires once. */
    std::optional<action> shell::direction_for_key(decltype(sdl::Keysym::sym) sym)
    {
        switch(sym) {
            case sdl::KeyCode::SDLK_LEFT:  return action::left;
            case sdl::KeyCode::SDLK_RIGHT: return action::right;
            case sdl::KeyCode::SDLK_UP:    return action::up;
            case sdl::KeyCode::SDLK_DOWN:  return action::down;
            default: return std::nullopt;
        }
    }

    void shell::mouse_wheel(float x, float y)
    {
        dispatch(event{action::none, events::mouse_scroll{y, x}});
    }

    void shell::key_up(sdl::Keysym key)
    {
        spdlog::trace("Key up: {}", key.sym);
        if(auto dir = direction_for_key(key.sym)) {
            end_hold(*dir);
        }
        if(key.sym == sdl::KeyCode::SDLK_RETURN) {
            end_hold(action::ok);
        }
        dispatch(event{
            action::none,
            events::key_up{static_cast<unsigned int>(std::to_underlying(key.scancode))}
        });
    }
    void shell::key_down(sdl::Keysym key)
    {
        spdlog::trace("Key down: {}", key.sym);
        const auto sc = static_cast<unsigned int>(std::to_underlying(key.scancode));

        if(auto dir = direction_for_key(key.sym)) {
            begin_hold(*dir, event{*dir, events::key_down{sc}});
            return;
        }

        switch(key.sym) {
            case sdl::KeyCode::SDLK_RETURN:
                /* Typing in the OSK repeats while held; a menu row does not.
                 * `action_repeats` asks whatever is on top. */
                if(action_repeats(action::ok)) {
                    begin_hold(action::ok, event{action::ok, events::key_down{sc}}, false);
                } else {
                    dispatch(event{action::ok, events::key_down{sc}});
                }
                break;
            case sdl::KeyCode::SDLK_ESCAPE:
                dispatch(event{action::cancel, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_TAB:
                dispatch(event{action::options, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_CAPSLOCK:
                dispatch(event{action::extra, events::key_down{sc}});
                break;
            /* L1 / R1 on the keyboard. Q and E because they sit where the
             * shoulder buttons do on a pad held in two hands. */
            case sdl::KeyCode::SDLK_q:
                dispatch(event{action::page_left, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_e:
                dispatch(event{action::page_right, events::key_down{sc}});
                break;
            /* L2, R2, SELECT and START. The function keys they drive are
             * printed with these very glyphs on the keyboard's own band, so
             * without a binding the print is a lie. F1-F4 on a keyboard because
             * nothing else claims them and the harness can drive them. */
            case sdl::KeyCode::SDLK_F1:
                dispatch(event{action::l2, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_F2:
                dispatch(event{action::r2, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_F3:
                dispatch(event{action::select_button, events::key_down{sc}});
                break;
            case sdl::KeyCode::SDLK_F4:
                dispatch(event{action::start_button, events::key_down{sc}});
                break;
            default:
                dispatch(event{action::none, events::key_down{sc}});
                break;
        }
    }

    std::optional<action> shell::direction_for_button(sdl::GameControllerButton button)
    {
        if(button == sdl::GameControllerButtonValues::DPAD_LEFT)  return action::left;
        if(button == sdl::GameControllerButtonValues::DPAD_RIGHT) return action::right;
        if(button == sdl::GameControllerButtonValues::DPAD_UP)    return action::up;
        if(button == sdl::GameControllerButtonValues::DPAD_DOWN)  return action::down;
        return std::nullopt;
    }

    void shell::begin_hold(action direction, const event& source, bool is_direction)
    {
        /* Already held means this is the compositor's own auto-repeat for a
         * key we are already repeating ourselves. Ours supersedes it, so that
         * a keyboard and a d-pad scroll at the same rate. */
        if(held_direction == direction) {
            return;
        }
        held_direction = direction;
        held_event = source;
        held_is_direction = is_direction;
        next_repeat_time = std::chrono::steady_clock::now() + repeat_delay;
        dispatch(source);
    }

    /*
     * Whether the thing on top wants this non-direction action repeated while it
     * is held. Only the on-screen keyboard says yes, and only for typing and
     * Backspace — holding ✕ on a menu row must not activate it over and over.
     */
    bool shell::action_repeats(action a) const
    {
        if(overlays.empty()) {
            return false;
        }
        return overlays.back()->repeats(a);
    }

    void shell::end_hold(action direction)
    {
        /* Only the direction actually released clears the hold: releasing one
         * direction must not cancel a different one still being held. */
        if(held_direction == direction) {
            held_direction.reset();
            held_event.reset();
        }
    }

    void shell::release_input()
    {
        held_direction.reset();
        held_event.reset();
        for(unsigned int i = 0; i < 2; i++) {
            stick_direction[i].reset();
            controller_axis_position[i] = {};
            trigger_held[i] = false;
        }
    }

    void shell::tick_hold()
    {
        if(!held_direction || !held_event) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if(now < next_repeat_time) {
            return;
        }
        /*
         * Horizontal movement, the keyboard's keys and spinners all repeat at
         * 3 frames; only vertical movement in a column is slower, at 4
         * (docs/research/CLOCK-AND-REPEAT.md §8.5). A non-direction hold is a keyboard
         * key, so it takes the fast one.
         */
        const bool vertical = held_is_direction
            && (*held_direction == action::up || *held_direction == action::down);
        const auto interval = vertical
            ? std::chrono::duration_cast<std::chrono::steady_clock::duration>(repeat_interval_vertical)
            : std::chrono::duration_cast<std::chrono::steady_clock::duration>(repeat_interval_horizontal);

        /* Advance from the deadline rather than from now, so the rate does not
         * drift with frame timing. If a hitch left us more than one interval
         * behind, resynchronise instead of firing a burst to catch up. */
        next_repeat_time += interval;
        if(next_repeat_time < now) {
            next_repeat_time = now + interval;
        }
        /* A stick has moved on since it was first pushed over. */
        if(auto* stick = held_event->get<events::joystick_axis>()) {
            stick->x = controller_axis_position[0].x;
            stick->y = controller_axis_position[0].y;
        }
        dispatch(*held_event);
    }

    void shell::add_controller(sdl::GameController* controller)
    {
        if(config::CONFIG.controllerType == "auto") {
            reload_button_icons();
        }
    }
    void shell::remove_controller(sdl::GameController* controller)
    {
        if(config::CONFIG.controllerType == "auto") {
            reload_button_icons();
        }
    }
    void shell::button_down(sdl::GameController* controller, sdl::GameControllerButton button)
    {
        spdlog::trace("Button down: {}", fmt::underlying(button));
        if(auto dir = direction_for_button(button)) {
            begin_hold(*dir, event{*dir, events::controller_button_down{to_logical_button(button)}});
        } else if(button == sdl::GameControllerButtonValues::A) {
            /* ✕ types in the OSK and repeats while held there; everywhere else
             * it activates once. See component::repeats. */
            const event e{action::ok, events::controller_button_down{to_logical_button(button)}};
            if(action_repeats(action::ok)) { begin_hold(action::ok, e, false); }
            else { dispatch(e); }
        } else if(button == sdl::GameControllerButtonValues::B) {
            dispatch(event{action::cancel, events::controller_button_down{to_logical_button(button)}});
        } else if(button == sdl::GameControllerButtonValues::Y) {
            dispatch(event{action::options, events::controller_button_down{to_logical_button(button)}});
        } else if(button == sdl::GameControllerButtonValues::X) {
            /* □ is Backspace on the OSK, and holding it deletes repeatedly. */
            const event e{action::extra, events::controller_button_down{to_logical_button(button)}};
            if(action_repeats(action::extra)) { begin_hold(action::extra, e, false); }
            else { dispatch(e); }
        } else if(button == sdl::GameControllerButtonValues::LEFTSHOULDER) {
            const event e{action::page_left, events::controller_button_down{to_logical_button(button)}};
            if(action_repeats(action::page_left)) { begin_hold(action::page_left, e, false); }
            else { dispatch(e); }
        } else if(button == sdl::GameControllerButtonValues::RIGHTSHOULDER) {
            const event e{action::page_right, events::controller_button_down{to_logical_button(button)}};
            if(action_repeats(action::page_right)) { begin_hold(action::page_right, e, false); }
            else { dispatch(e); }
        } else if(button == sdl::GameControllerButtonValues::START) {
            dispatch(event{action::start_button, events::controller_button_down{to_logical_button(button)}});
        } else if(button == sdl::GameControllerButtonValues::BACK) {
            dispatch(event{action::select_button, events::controller_button_down{to_logical_button(button)}});
        } else {
            dispatch(event{action::none, events::controller_button_down{to_logical_button(button)}});
        }
    }
    void shell::button_up(sdl::GameController* controller, sdl::GameControllerButton button)
    {
        spdlog::trace("Button up: {}", fmt::underlying(button));
        if(auto dir = direction_for_button(button)) {
            end_hold(*dir);
        }
        /* Release the OSK's typing/Backspace repeats too. */
        if(button == sdl::GameControllerButtonValues::A) { end_hold(action::ok); }
        if(button == sdl::GameControllerButtonValues::X) { end_hold(action::extra); }
        if(button == sdl::GameControllerButtonValues::LEFTSHOULDER) { end_hold(action::page_left); }
        if(button == sdl::GameControllerButtonValues::RIGHTSHOULDER) { end_hold(action::page_right); }
        dispatch(event{action::none, events::controller_button_up{to_logical_button(button)}});
    }
    void shell::axis_motion(sdl::GameController* controller, sdl::GameControllerAxis axis, int16_t value)
    {
        spdlog::trace("Axis motion: {} {}", fmt::underlying(axis), value);

        unsigned int stick_index = 0;
        float v = static_cast<float>(value) / std::numeric_limits<int16_t>::max();
        switch(axis) {
            case sdl::GameControllerAxisValues::LEFTX:
                stick_index = 0;
                controller_axis_position[0].x = v;
                break;
            case sdl::GameControllerAxisValues::LEFTY:
                stick_index = 0;
                controller_axis_position[0].y = v;
                break;
            case sdl::GameControllerAxisValues::RIGHTX:
                stick_index = 1;
                controller_axis_position[1].x = v;
                break;
            case sdl::GameControllerAxisValues::RIGHTY:
                stick_index = 1;
                controller_axis_position[1].y = v;
                break;
            /*
             * **L2 and R2 are analogue triggers**, which is why binding them as
             * buttons did nothing (2026-08-20). SDL reports them as axes
             * running 0..32767, so a press has to be latched: fire once when the
             * pull passes 60%, and do not re-arm until it falls back under 30%.
             * The gap between the two is what stops a trigger held near the edge
             * from chattering a stream of presses.
             */
            case sdl::GameControllerAxisValues::TRIGGERLEFT:
            case sdl::GameControllerAxisValues::TRIGGERRIGHT: {
                const bool left = axis == sdl::GameControllerAxisValues::TRIGGERLEFT;
                const std::size_t which = left ? 0 : 1;
                constexpr float on = 0.60f;
                constexpr float off = 0.30f;
                if(!trigger_held[which] && v >= on) {
                    trigger_held[which] = true;
                    /* No logical *button* for a trigger — the enum is SDL's
                     * button set and L2/R2 are not in it — so the payload says
                     * `invalid` rather than naming a button that was not pressed.
                     * Nothing downstream reads it for these two. */
                    dispatch(event{left ? action::l2 : action::r2,
                        events::controller_button_down{
                            events::logical_controller_button::invalid}});
                } else if(trigger_held[which] && v <= off) {
                    trigger_held[which] = false;
                }
                return;
            }
            default:
                break;
        }

        const auto default_dispatch = [&]() {
            dispatch<events::joystick_axis>(action::none, stick_index,
                controller_axis_position[stick_index].x,
                controller_axis_position[stick_index].y);
        };

        if(!config::CONFIG.controllerAnalogStick) {
            default_dispatch();
            return;
        }

        if(axis == sdl::GameControllerAxisValues::LEFTX || axis == sdl::GameControllerAxisValues::LEFTY) {
            unsigned int index = axis == sdl::GameControllerAxisValues::LEFTX ? 0 : 1;
            const auto release = [&] {
                if(stick_direction[index]) {
                    end_hold(*stick_direction[index]);
                    stick_direction[index].reset();
                }
            };
            if(std::abs(value) < controller_axis_input_threshold) {
                release();
                default_dispatch();
                return;
            }
            const action dir = axis == sdl::GameControllerAxisValues::LEFTX  ? (value > 0 ? action::right : action::left)
                : (value > 0 ? action::down : action::up);
            if(stick_direction[index] == dir) {
                default_dispatch();
                return;
            }
            /* Held over, it repeats just as the d-pad does. */
            release();
            stick_direction[index] = dir;
            begin_hold(dir, event{dir, events::joystick_axis{0u,
                controller_axis_position[0].x, controller_axis_position[0].y}});
        } else {
            default_dispatch();
        }
    }
}
