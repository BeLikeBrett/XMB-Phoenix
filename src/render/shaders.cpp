/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
 *
 * Modified by Syndromatic Ltd for OpenXMB.
 * Portions Copyright (C) 2025 Syndromatic Ltd, Kavish Krishnakumar.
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
#include <cstdint>

module phoenix.render;

import dreamrender;
import vulkan_hpp;

namespace render::shaders {

namespace blur {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char comp_array[] = {
    #embed "shaders/blur.comp.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array comp_shader = dreamrender::convert<std::to_array(comp_array), uint32_t>();

    vk::UniqueShaderModule comp(vk::Device device) {
        return dreamrender::createShader(device, comp_shader);
    }
}

namespace downsample {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char comp_array[] = {
    #embed "shaders/downsample.comp.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array comp_shader = dreamrender::convert<std::to_array(comp_array), uint32_t>();

    vk::UniqueShaderModule comp(vk::Device device) {
        return dreamrender::createShader(device, comp_shader);
    }
}

namespace upsample {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char comp_array[] = {
    #embed "shaders/upsample.comp.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array comp_shader = dreamrender::convert<std::to_array(comp_array), uint32_t>();

    vk::UniqueShaderModule comp(vk::Device device) {
        return dreamrender::createShader(device, comp_shader);
    }
}

namespace fullscreen {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/fullscreen.vert.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array vert_shader = dreamrender::convert<std::to_array(vert_array), uint32_t>();

    vk::UniqueShaderModule vert(vk::Device device) { return dreamrender::createShader(device, vert_shader); }
}

namespace video_bg {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/video_bg.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) { return dreamrender::createShader(device, frag_shader); }
}

namespace console_fullscreen {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/console_fullscreen.vert.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array vert_shader = dreamrender::convert<std::to_array(vert_array), uint32_t>();

    vk::UniqueShaderModule vert(vk::Device device) {
        return dreamrender::createShader(device, vert_shader);
    }
}

namespace console_bg {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_bg.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_ribbon {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/console_ribbon.vert.spv"
    };
    constexpr char frag_array[] = {
    #embed "shaders/console_ribbon.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array vert_shader = dreamrender::convert<std::to_array(vert_array), uint32_t>();
    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule vert(vk::Device device) {
        return dreamrender::createShader(device, vert_shader);
    }
    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_composite {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_composite.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_glare_pre {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_glare_pre.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_glare_blur {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_glare_blur.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_glare_acc {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_glare_acc.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_present {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_present.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_particles {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/console_particles.vert.spv"
    };
    constexpr char frag_array[] = {
    #embed "shaders/console_particles.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array vert_shader = dreamrender::convert<std::to_array(vert_array), uint32_t>();
    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule vert(vk::Device device) {
        return dreamrender::createShader(device, vert_shader);
    }
    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

namespace console_out {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char frag_array[] = {
    #embed "shaders/console_out.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array frag_shader = dreamrender::convert<std::to_array(frag_array), uint32_t>();

    vk::UniqueShaderModule frag(vk::Device device) {
        return dreamrender::createShader(device, frag_shader);
    }
}

}
