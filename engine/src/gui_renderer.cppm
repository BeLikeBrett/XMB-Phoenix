/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <cstdint>
#include <string_view>
#include <vector>
#include <algorithm>
#include <cmath>

export module dreamrender:gui_renderer;

import :components.font_renderer;
import :components.image_renderer;
import :components.simple_renderer;

import glm;
import vulkan_hpp;

namespace dreamrender {

export class gui_renderer {
    public:
        gui_renderer(vk::CommandBuffer commandBuffer, int frame, vk::RenderPass renderPass,
            vk::Extent2D frameSize,
            font_renderer* fontRenderer, image_renderer* imageRenderer, simple_renderer* simpleRenderer)
            :
            commandBuffer(commandBuffer), frame(frame), renderPass(renderPass),
            frame_size(frameSize), aspect_ratio(static_cast<double>(frameSize.width) / frameSize.height),
            font_renderer(fontRenderer), image_renderer(imageRenderer), simple_renderer(simpleRenderer)
        {}

        const vk::Extent2D frame_size;
        const double aspect_ratio;

        [[deprecated("ignores the color stack; use push_color_direct instead")]]
        void set_color(glm::vec4 color) {
            this->color = color;
        }
        [[deprecated("ignores the color stack; use pop_color instead")]]
        void reset_color() {
            this->color = glm::vec4(1.0f);
            color_stack.clear();
        }
        void push_color(glm::vec4 color) {
            color_stack.push_back(this->color);
            set_color(this->color*color);
        }
        void push_color_direct(glm::vec4 color) {
            color_stack.push_back(this->color);
            set_color(color);
        }
        void pop_color() {
            if(color_stack.empty())
                return;
            set_color(color_stack.back());
            color_stack.pop_back();
        }

        void set_clip(float x, float y, float width, float height) {
            /*
             * Clamp to the framebuffer. A Vulkan scissor's offset must be >= 0 and
             * its extent must not run past the attachment; a *negative* offset or a
             * negative width/height cast to uint32_t (which wraps to a huge extent)
             * is invalid, and drivers respond by ignoring the scissor entirely — so
             * a caller that clips near a screen edge (a row scrolling off the top,
             * say) would get NO clipping and any "clip one band of a shape" trick
             * would draw the whole shape instead. That is what filled the avatar
             * frames into solid boxes over the picture at the top of the Friends
             * column (Brett, 2026-08-16). Clamp both corners into range and the band
             * simply shrinks to the visible part.
             */
            const float fw = static_cast<float>(frame_size.width);
            const float fh = static_cast<float>(frame_size.height);
            const int32_t x0 = static_cast<int32_t>(std::clamp(std::floor(x*fw), 0.0f, fw));
            const int32_t y0 = static_cast<int32_t>(std::clamp(std::floor(y*fh), 0.0f, fh));
            const int32_t x1 = static_cast<int32_t>(std::clamp(std::ceil((x+width)*fw), 0.0f, fw));
            const int32_t y1 = static_cast<int32_t>(std::clamp(std::ceil((y+height)*fh), 0.0f, fh));
            vk::Rect2D scissor{
                vk::Offset2D{x0, y0},
                vk::Extent2D{static_cast<uint32_t>(std::max(0, x1-x0)),
                             static_cast<uint32_t>(std::max(0, y1-y0))}
            };
            commandBuffer.setScissor(0, scissor);
        }
        void set_clip(vk::Rect2D scissor) {
            commandBuffer.setScissor(0, scissor);
        }
        void reset_clip() {
            vk::Rect2D scissor{
                vk::Offset2D{0, 0},
                frame_size
            };
            commandBuffer.setScissor(0, scissor);
        }

        // Zoom helpers: apply a temporary viewport/scissor scale centered on screen
        void push_zoom(float scale) {
            scale = std::clamp(scale, 0.1f, 2.0f);
            vk::Viewport vp(0.0f, 0.0f,
                static_cast<float>(frame_size.width),
                static_cast<float>(frame_size.height), 0.0f, 1.0f);
            float nw = vp.width * scale;
            float nh = vp.height * scale;
            vp.x = (vp.width - nw) * 0.5f;
            vp.y = (vp.height - nh) * 0.5f;
            vp.width = nw;
            vp.height = nh;
            viewport_stack.push_back(vp);
            commandBuffer.setViewport(0, vp);

            vk::Rect2D scissor({0,0}, frame_size);
            /* Larger than the screen, the view runs off it and the scissor cannot. */
            scissor.offset.x = static_cast<int32_t>(std::max(vp.x, 0.0f));
            scissor.offset.y = static_cast<int32_t>(std::max(vp.y, 0.0f));
            scissor.extent.width  = std::min(static_cast<uint32_t>(vp.width), frame_size.width);
            scissor.extent.height = std::min(static_cast<uint32_t>(vp.height), frame_size.height);
            scissor_stack.push_back(scissor);
            commandBuffer.setScissor(0, scissor);
        }
        void pop_zoom() {
            if(!viewport_stack.empty()) viewport_stack.pop_back();
            if(!scissor_stack.empty()) scissor_stack.pop_back();
            // Restore to previous or full
            if(!viewport_stack.empty()) {
                commandBuffer.setViewport(0, viewport_stack.back());
            } else {
                vk::Viewport vp(0.0f, 0.0f,
                    static_cast<float>(frame_size.width),
                    static_cast<float>(frame_size.height), 0.0f, 1.0f);
                commandBuffer.setViewport(0, vp);
            }
            if(!scissor_stack.empty()) {
                commandBuffer.setScissor(0, scissor_stack.back());
            } else {
                reset_clip();
            }
        }

        void draw_text(std::string_view text, float x, float y, float scale = 1.0f,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0),
            bool centerH = false, bool centerV = false)
        {
            if(centerH || centerV) {
                glm::vec2 size = measure_text(text, scale);
                if(centerH)
                    x -= size.x / 2.0f;
                if(centerV)
                    y -= size.y / 2.0f;
            }
            apply_view();
            font_renderer->renderText(commandBuffer, frame, renderPass, text, x, y, scale, color*this->color);
        }
        /* The light around a text, without the text. `reach` is in screen heights.
         * False when this GPU has to draw text the simple way, which cannot. */
        bool draw_text_glow(std::string_view text, float x, float y, float scale, glm::vec4 color, float reach) {
            if(!font_renderer->can_glow()) {
                return false;
            }
            apply_view();
            font_renderer->renderText(commandBuffer, frame, renderPass, text, x, y, scale, color*this->color, reach);
            return true;
        }
        glm::vec2 measure_text(std::string_view text, float scale) const {
            return font_renderer->measureText(text, scale);
        }

        void draw_image(const texture& texture, float x, float y, float scaleX = 1.0f, float scaleY = 1.0f,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImage(commandBuffer, frame, renderPass, texture, x, y, scaleX, scaleY, color*this->color);
        }
        /*
         * Draw one texture sub-rectangle into one screen rectangle. `x,y,w,h` are
         * plain screen fractions (top-left and size), and `uvRect` is the source
         * region as (uMin,vMin,uMax,vMax). This is the primitive the nine-slice
         * helpers below are built from; on its own it also crops a texture.
         *
         * The renderer divides scaleX by the aspect ratio internally, so to cover
         * a screen-x width of `w` we hand it `w*aspect`.
         */
        void draw_image_uv(const texture& texture, float x, float y, float w, float h,
            glm::vec4 uvRect, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            if(!texture.loaded) return;
            apply_view();
            image_renderer->renderImage(commandBuffer, frame, renderPass, texture.imageView.get(),
                x, y, w*static_cast<float>(aspect_ratio), h, color*this->color, uvRect);
        }
        /*
         * A horizontal **three-slice**: fixed-width left and right caps with a
         * stretched middle, so a rounded-rectangle button (the PS3 dialog plate)
         * keeps crisp rounded ends at any width instead of smearing when scaled.
         * `x,y,w,h` are the screen-fraction target rect; `cap_uv` is the fraction
         * of the texture width each cap occupies (its rounded corner). The caps
         * are drawn at their natural aspect so they are never distorted; only the
         * flat middle stretches. A full nine-slice is not needed here — the plate's
         * top and bottom edges are straight, so slicing the height buys nothing.
         */
        void draw_image_hslice(const texture& texture, float x, float y, float w, float h,
            float cap_uv, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            if(!texture.loaded) return;
            // On-screen cap width that preserves the cap's source aspect: the cap
            // source is (cap_uv * tw) wide by th tall, drawn at height h.
            const float src_aspect = static_cast<float>(texture.width) / static_cast<float>(texture.height);
            float cap_w = h * cap_uv * src_aspect / static_cast<float>(aspect_ratio);
            // Never let the two caps exceed the button; fall back to a plain split.
            if(cap_w*2.0f > w) {
                cap_w = w*0.5f;
            }
            const float mid_w = w - 2.0f*cap_w;
            draw_image_uv(texture, x,             y, cap_w, h, glm::vec4(0.0f,       0.0f, cap_uv,       1.0f), color);
            if(mid_w > 0.0f) {
                draw_image_uv(texture, x+cap_w,   y, mid_w, h, glm::vec4(cap_uv,     0.0f, 1.0f-cap_uv,  1.0f), color);
            }
            draw_image_uv(texture, x+w-cap_w,     y, cap_w, h, glm::vec4(1.0f-cap_uv, 0.0f, 1.0f,        1.0f), color);
        }
        void draw_image_a(const texture& texture, float x, float y, float scaleX = 1.0f, float scaleY = 1.0f,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0), bool center = true)
        {
            if(texture.width > texture.height) {
                if(center) {
                    y += scaleY*(1.0f - static_cast<float>(texture.height) / texture.width) / 2.0f;
                }
                scaleY *= static_cast<float>(texture.height) / texture.width;
            } else if(texture.height > texture.width) {
                if(center) {
                    x += scaleX*(1.0f - static_cast<float>(texture.width) / texture.height) / 2.0f;
                }
                scaleX *= static_cast<float>(texture.width) / texture.height;
            }
            apply_view();
            image_renderer->renderImage(commandBuffer, frame, renderPass, texture, x, y, scaleX, scaleY, color*this->color);
        }
        // Experimental: glass effect for icons (no background refraction; self-contained effect)
        void draw_image_glass(const texture& texture, float x, float y, float scaleX = 1.0f, float scaleY = 1.0f,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImageGlass(commandBuffer, frame, renderPass, texture.imageView.get(), x, y, scaleX, scaleY, color*this->color);
        }
        void draw_image(vk::ImageView view, float x, float y, float scaleX = 1.0f, float scaleY = 1.0f,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImage(commandBuffer, frame, renderPass, view, x, y, scaleX, scaleY, color*this->color);
        }
        /* An image turned clockwise by `angle` radians about its middle at (x, y).
         * The size is in screen heights both ways, as it is before turning. */
        void draw_image_turned(vk::ImageView view, float x, float y, float width, float height, float angle,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImageTurned(commandBuffer, frame, renderPass, view, x, y, width, height, angle, color*this->color);
        }
        void draw_image_sized(const texture& texture, float x, float y, int width = -1, int height = -1,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImageSized(commandBuffer, frame, renderPass, texture, x, y, width, height, color*this->color);
        }
        void draw_image_sized(vk::ImageView view, float x, float y, int width, int height,
            glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0))
        {
            apply_view();
            image_renderer->renderImageSized(commandBuffer, frame, renderPass, view, x, y, width, height, color*this->color);
        }

        void draw_generic(std::ranges::range auto vertices, simple_renderer::params p = {})
            requires(std::same_as<std::ranges::range_value_t<decltype(vertices)>, simple_renderer::vertex_data>)
        {
            std::vector<simple_renderer::vertex_data> vertices_vector(vertices.begin(), vertices.end());
            for(auto& v : vertices_vector) {
                v.color *= color;
            }
            apply_view();
            simple_renderer->renderGeneric(commandBuffer, frame, renderPass, vertices_vector, p);
        }
        void draw_quad(std::ranges::range auto vertices, simple_renderer::params p = {})
            requires(std::same_as<std::ranges::range_value_t<decltype(vertices)>, simple_renderer::vertex_data>)
        {
            std::vector<simple_renderer::vertex_data> vertices_vector(vertices.begin(), vertices.end());
            for(auto& v : vertices_vector) {
                v.color *= color;
            }
            apply_view();
            simple_renderer->renderQuad(commandBuffer, frame, renderPass, vertices_vector, p);
        }
        void draw_rect(glm::vec2 position, glm::vec2 size, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0), simple_renderer::params p = {}) {
            apply_view();
            simple_renderer->renderRect(commandBuffer, frame, renderPass, position, size, color*this->color, p);
        }

        void reset() {
            reset_color();
            reset_clip();
        }

        // allow users to access the raw parts as well
        font_renderer* get_font_renderer() {
            return font_renderer;
        }
        image_renderer* get_image_renderer() {
            return image_renderer;
        }
        simple_renderer* get_simple_renderer() {
            return simple_renderer;
        }
        vk::CommandBuffer get_command_buffer() {
            return commandBuffer;
        }
        int get_frame() {
            return frame;
        }
        vk::RenderPass get_render_pass() {
            return renderPass;
        }
    private:
        void apply_view() {
            if(!viewport_stack.empty()) {
                commandBuffer.setViewport(0, viewport_stack.back());
            }
            if(!scissor_stack.empty()) {
                commandBuffer.setScissor(0, scissor_stack.back());
            }
        }
        font_renderer* font_renderer;
        image_renderer* image_renderer;
        simple_renderer* simple_renderer;

        vk::CommandBuffer commandBuffer;
        int frame;
        vk::RenderPass renderPass;

        glm::vec4 color = glm::vec4(1.0f);
        std::vector<glm::vec4> color_stack;

        std::vector<vk::Viewport> viewport_stack;
        std::vector<vk::Rect2D> scissor_stack;
};

}
