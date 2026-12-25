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

export module phoenix.render:shaders;

import vulkan_hpp;

export namespace render::shaders {

namespace blur {
    vk::UniqueShaderModule comp(vk::Device device);
}

namespace downsample {
    vk::UniqueShaderModule comp(vk::Device device);
}

namespace upsample {
    vk::UniqueShaderModule comp(vk::Device device);
}

/* One triangle that covers the screen, shared by every background. */
namespace fullscreen {
    vk::UniqueShaderModule vert(vk::Device device);
}

namespace video_bg {
    vk::UniqueShaderModule frag(vk::Device device);
}

/* The console's own background, pass by pass; see console_wave_renderer.cppm. */
namespace console_fullscreen {
    vk::UniqueShaderModule vert(vk::Device device);
}

namespace console_bg {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_ribbon {
    vk::UniqueShaderModule vert(vk::Device device);
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_composite {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_glare_pre {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_glare_blur {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_glare_acc {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_present {
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_particles {
    vk::UniqueShaderModule vert(vk::Device device);
    vk::UniqueShaderModule frag(vk::Device device);
}

namespace console_out {
    vk::UniqueShaderModule frag(vk::Device device);
}

}
