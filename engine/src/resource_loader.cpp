/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <istream>
#include <mutex>
#include <sstream>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

module dreamrender;

import :debug;
import :resource_loader;
import :texture;
import :utils;

import glm;
import sdl2;
import spdlog;
import vulkan_hpp;
import vma;

namespace dreamrender {

    /* Shrinks an RGBA32 surface by averaging every source pixel that falls under
     * each destination pixel. SDL_BlitScaled picks one of them instead, which
     * turns fine detail into shimmer. Returns null if the surface cannot be made. */
    static sdl::unique_surface shrink(sdl::Surface* src, int width, int height) {
        sdl::unique_surface dst{sdl::CreateRGBSurfaceWithFormat(0, width, height, 32, src->format->format)};
        if(!dst) {
            return dst;
        }
        const auto* in = static_cast<const uint8_t*>(src->pixels);
        auto* out = static_cast<uint8_t*>(dst->pixels);
        for(int y = 0; y < height; y++) {
            const int y0 = static_cast<int>(static_cast<int64_t>(y) * src->h / height);
            const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<int64_t>(y + 1) * src->h / height));
            for(int x = 0; x < width; x++) {
                const int x0 = static_cast<int>(static_cast<int64_t>(x) * src->w / width);
                const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<int64_t>(x + 1) * src->w / width));
                uint64_t colour[3] = {0, 0, 0};
                uint64_t alpha = 0;
                for(int sy = y0; sy < y1; sy++) {
                    const uint8_t* p = in + static_cast<std::ptrdiff_t>(sy) * src->pitch + static_cast<std::ptrdiff_t>(x0) * 4;
                    for(int sx = x0; sx < x1; sx++, p += 4) {
                        // Weighted by alpha, or invisible pixels bleed into the edges.
                        colour[0] += static_cast<uint64_t>(p[0]) * p[3];
                        colour[1] += static_cast<uint64_t>(p[1]) * p[3];
                        colour[2] += static_cast<uint64_t>(p[2]) * p[3];
                        alpha += p[3];
                    }
                }
                uint8_t* q = out + static_cast<std::ptrdiff_t>(y) * dst->pitch + static_cast<std::ptrdiff_t>(x) * 4;
                for(int c = 0; c < 3; c++) {
                    q[c] = alpha ? static_cast<uint8_t>(colour[c] / alpha) : 0;
                }
                q[3] = static_cast<uint8_t>(alpha / (static_cast<uint64_t>(x1 - x0) * static_cast<uint64_t>(y1 - y0)));
            }
        }
        return dst;
    }

    /* What a camera wrote beside the picture. The file is a stranger's: every
     * offset in it is checked before it is followed. */
    photo_facts read_photo_facts(const std::filesystem::path& path) {
        photo_facts facts;
        std::ifstream in(path, std::ios::binary);
        std::vector<uint8_t> d(256*1024);
        in.read(reinterpret_cast<char*>(d.data()), static_cast<std::streamsize>(d.size()));
        d.resize(static_cast<size_t>(std::max<std::streamsize>(0, in.gcount())));
        if(d.size() < 4 || d[0] != 0xFF || d[1] != 0xD8) {
            return facts;       // not a JPEG
        }
        size_t base = 0, end = 0;
        for(size_t at = 2; at + 4 <= d.size() && d[at] == 0xFF && d[at + 1] != 0xDA;) {
            const size_t length = static_cast<size_t>(d[at + 2])*256 + d[at + 3];
            if(length < 2 || at + 2 + length > d.size()) {
                break;
            }
            const uint8_t kind = d[at + 1];
            if(kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC && length >= 8) {
                facts.height = static_cast<unsigned int>(d[at + 5])*256 + d[at + 6];
                facts.width = static_cast<unsigned int>(d[at + 7])*256 + d[at + 8];
                break;
            }
            if(base == 0 && kind == 0xE1 && length >= 16 && std::memcmp(d.data() + at + 4, "Exif\0\0", 6) == 0) {
                base = at + 10;
                end = at + 2 + length;
            }
            at += 2 + length;
        }
        if(base == 0 || (d[base] != 'I' && d[base] != 'M')) {
            return facts;
        }
        const bool little = d[base] == 'I';
        const size_t size = end - base;
        const auto number = [&](size_t at, int bytes) -> uint32_t {
            if(at > size || size - at < static_cast<size_t>(bytes)) {
                return 0;
            }
            uint32_t v = 0;
            for(int i = 0; i < bytes; i++) {
                v |= static_cast<uint32_t>(d[base + at + static_cast<size_t>(i)]) << 8*(little ? i : bytes - 1 - i);
            }
            return v;
        };
        const auto text = [&](size_t entry) {
            const size_t count = number(entry + 4, 4);
            const size_t at = count > 4 ? number(entry + 8, 4) : entry + 8;
            std::string s;
            for(size_t i = 0; i < std::min<size_t>(count, 64) && at < size && i < size - at; i++) {
                const char c = static_cast<char>(d[base + at + i]);
                if(c < 0x20 || c > 0x7E) {
                    break;
                }
                s += c;
            }
            while(!s.empty() && s.back() == ' ') {
                s.pop_back();
            }
            return s;
        };
        size_t more = 0;
        const auto directory = [&](size_t at) {
            if(at == 0 || at >= size) {
                return;
            }
            const uint32_t count = std::min<uint32_t>(number(at, 2), 200);
            for(uint32_t i = 0; i < count; i++) {
                const size_t entry = at + 2 + 12*static_cast<size_t>(i);
                switch(number(entry, 2)) {
                    case 0x0112: facts.orientation = static_cast<int>(number(entry + 8, 2)); break;
                    case 0x010F: facts.maker = text(entry); break;
                    case 0x0110: facts.model = text(entry); break;
                    case 0x9003: facts.taken = text(entry); break;
                    case 0x8769: more = number(entry + 8, 4); break;
                    default: break;
                }
            }
        };
        directory(number(4, 4));
        directory(more);
        if(facts.orientation < 1 || facts.orientation > 8) {
            facts.orientation = 1;
        }
        if(facts.orientation >= 5) {
            std::swap(facts.width, facts.height);
        }
        return facts;
    }

    /* A phone held on its side writes the picture sideways and says so. */
    static sdl::unique_surface turn_upright(sdl::Surface* src, int orientation) {
        const int W = src->w, H = src->h;
        const bool swapped = orientation >= 5;
        sdl::unique_surface dst{sdl::CreateRGBSurfaceWithFormat(0, swapped ? H : W, swapped ? W : H, 32, sdl::PixelFormatEnumVales::RGBA32)};
        if(!dst) {
            return dst;
        }
        const auto* in = static_cast<const uint8_t*>(src->pixels);
        auto* out = static_cast<uint8_t*>(dst->pixels);
        for(int y = 0; y < dst->h; y++) {
            for(int x = 0; x < dst->w; x++) {
                int sx = x, sy = y;
                switch(orientation) {
                    case 2: sx = W - 1 - x; break;
                    case 3: sx = W - 1 - x; sy = H - 1 - y; break;
                    case 4: sy = H - 1 - y; break;
                    case 5: sx = y; sy = x; break;
                    case 6: sx = y; sy = H - 1 - x; break;
                    case 7: sx = W - 1 - y; sy = H - 1 - x; break;
                    case 8: sx = W - 1 - y; sy = x; break;
                    default: break;
                }
                std::memcpy(out + static_cast<std::ptrdiff_t>(y)*dst->pitch + static_cast<std::ptrdiff_t>(x)*4,
                    in + static_cast<std::ptrdiff_t>(sy)*src->pitch + static_cast<std::ptrdiff_t>(sx)*4, 4);
            }
        }
        return dst;
    }

    static void upload_to_allocation(vma::Allocator allocator, vma::Allocation allocation, const void* src, vk::DeviceSize size) {
        if(size == 0) {
            return;
        }

        void* dst = allocator.mapMemory(allocation);
        std::memcpy(dst, src, static_cast<std::size_t>(size));
        allocator.flushAllocation(allocation, 0, size);
        allocator.unmapMemory(allocation);
    }

    std::string LoadTask::source_name() const {
        if(std::holds_alternative<std::filesystem::path>(src))
            return std::get<std::filesystem::path>(src).string();
        else if(std::holds_alternative<LoaderFunction>(src))
            return "dynamic data";
        else if(std::holds_alternative<LoadDataView>(src))
            return std::format("data at {}", static_cast<const void*>(std::get<LoadDataView>(src).data.data()));
        else
            return "unknown";
    }

    [[gnu::always_inline]] static bool check_state(unsigned int index, LoadTask& task) {
        loading_state state = loading_state::queued;
        if(!task.state->compare_exchange_strong(state, loading_state::loading, std::memory_order_acq_rel, std::memory_order_acquire)) {
            spdlog::debug("[Resource Loader {}] Task {} is already destroyed", index, task.source_name());
            return false;
        }
        return true;
    }

    bool load_texture(
        int index, LoadTask& task, std::mutex& lock,
        vk::Device device, vma::Allocator allocator, vma::Allocation allocation,
        vk::CommandBuffer commandBuffer,
        uint8_t* decodeBuffer, size_t stagingSize, vk::Buffer stagingBuffer)
    {
        std::string name = task.source_name();
        texture* tex = std::get<texture*>(task.dst);
        std::vector<vk::BufferImageCopy> copies;
        const auto add_copy = [&copies](vk::DeviceSize offset, int width, int height) {
            copies.emplace_back(offset, 0, 0,
                vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, static_cast<uint32_t>(copies.size()), 0, 1),
                vk::Offset3D{}, vk::Extent3D{static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1});
        };
        if(std::holds_alternative<std::filesystem::path>(task.src) ||
            (std::holds_alternative<LoadDataView>(task.src) && std::get<LoadDataView>(task.src).type != "RAW"))
        {
            sdl::unique_surface surface;
            auto upload_transparent_fallback = [&]() {
                if(!check_state(index, task)) {
                    return false;
                } else {
                    std::scoped_lock<std::mutex> l(lock);
                    tex->create_image(1, 1);
                }

                const size_t uploadSize = static_cast<size_t>(tex->width) * static_cast<size_t>(tex->height) * 4;
                if(uploadSize == 0 || uploadSize > stagingSize) {
                    spdlog::error("[Resource Loader {}] Cannot create fallback for {}x{} texture {}", index,
                        tex->width, tex->height, name);
                    return false;
                }

                std::fill(decodeBuffer, decodeBuffer + uploadSize, 0x00);
                for(size_t i = 0; i + 3 < uploadSize; i += 4) {
                    decodeBuffer[i + 0] = 0xFF;
                    decodeBuffer[i + 1] = 0xFF;
                    decodeBuffer[i + 2] = 0xFF;
                    decodeBuffer[i + 3] = 0x00;
                }
                upload_to_allocation(allocator, allocation, decodeBuffer, uploadSize);
                return true;
            };

            if(std::holds_alternative<std::filesystem::path>(task.src))
            {
                const auto& path = std::get<std::filesystem::path>(task.src);
                surface = sdl::unique_surface{sdl::image::Load(path.string().c_str())};
            }
            else
            {
                const auto& data = std::get<LoadDataView>(task.src);
                sdl::unique_rwops rwops = sdl::unique_rwops{sdl::RWFromConstMem(data.data.data(), data.data.size())};
                surface = sdl::unique_surface{sdl::image::LoadTyped_RW(rwops.get(), 0, data.type.empty() ? nullptr : data.type.c_str())};
            }
            if(!surface)
            {
                spdlog::error("[Resource Loader {}] Failed to load image {}; using transparent fallback", index, name);
                if(!upload_transparent_fallback())
                    return false;
            }
            else
            {
                bool fallbackUploaded = false;
                if(surface->format->format != sdl::PixelFormatEnumVales::RGBA32)
                {
                    sdl::unique_surface newSurface = sdl::unique_surface{sdl::ConvertSurfaceFormat(surface.get(), sdl::PixelFormatEnumVales::RGBA32, 0)};
                    if(!newSurface) {
                        spdlog::error("[Resource Loader {}] Failed to convert image {}; using transparent fallback", index, name);
                        if(!upload_transparent_fallback())
                            return false;
                        fallbackUploaded = true;
                    } else {
                        surface = std::move(newSurface);
                    }
                }

                if(!fallbackUploaded)
                {
                    const double pixels = static_cast<double>(surface->w) * surface->h;
                    double scale = std::min(1.0, std::sqrt(static_cast<double>(stagingSize) / 4.0 / pixels));
                    if(task.max_extent > 0) {
                        scale = std::min(scale, static_cast<double>(task.max_extent) / std::max(surface->w, surface->h));
                    }
                    if(scale < 1.0)
                    {
                        const int w = std::max(1, static_cast<int>(surface->w * scale));
                        const int h = std::max(1, static_cast<int>(surface->h * scale));
                        spdlog::debug("[Resource Loader {}] Shrinking {} from {}x{} to {}x{}", index, name,
                            surface->w, surface->h, w, h);
                        sdl::unique_surface newSurface = shrink(surface.get(), w, h);
                        if(!newSurface) {
                            spdlog::error("[Resource Loader {}] Failed to scale image {}; using transparent fallback", index, name);
                            if(!upload_transparent_fallback())
                                return false;
                            fallbackUploaded = true;
                        } else {
                            surface = std::move(newSurface);
                        }
                    }

                    if(!fallbackUploaded && std::holds_alternative<std::filesystem::path>(task.src))
                    {
                        const int orientation = read_photo_facts(std::get<std::filesystem::path>(task.src)).orientation;
                        if(orientation != 1) {
                            if(auto upright = turn_upright(surface.get(), orientation)) {
                                surface = std::move(upright);
                            }
                        }
                    }
                    if(!fallbackUploaded)
                    {
                        /* Each level is averaged from the one above it, on this thread:
                         * the upload queue may not be able to scale images. */
                        std::vector<sdl::unique_surface> smaller;
                        size_t used = static_cast<size_t>(surface->w) * surface->h * 4;
                        add_copy(0, surface->w, surface->h);
                        while(task.mipmaps) {
                            sdl::Surface* above = smaller.empty() ? surface.get() : smaller.back().get();
                            const int w = std::max(1, above->w / 2);
                            const int h = std::max(1, above->h / 2);
                            const size_t size = static_cast<size_t>(w) * h * 4;
                            if((above->w == 1 && above->h == 1) || used + size > stagingSize) {
                                break;
                            }
                            sdl::unique_surface level = shrink(above, w, h);
                            if(!level) {
                                break;
                            }
                            add_copy(used, w, h);
                            used += size;
                            smaller.push_back(std::move(level));
                        }

                        if(!check_state(index, task)) {
                            return false;
                        } else {
                            std::scoped_lock<std::mutex> l(lock);
                            tex->create_image(surface->w, surface->h, static_cast<unsigned int>(copies.size()));
                        }

                        auto* dst = static_cast<uint8_t*>(allocator.mapMemory(allocation));
                        const auto put = [dst](sdl::Surface* s, vk::DeviceSize offset) {
                            sdl::surface_lock pixels{s};
                            for(int y = 0; y < s->h; y++) {
                                std::memcpy(dst + offset + static_cast<size_t>(y) * s->w * 4,
                                    static_cast<const uint8_t*>(pixels.pixels()) + static_cast<size_t>(y) * s->pitch,
                                    static_cast<size_t>(s->w) * 4);
                            }
                        };
                        put(surface.get(), 0);
                        for(size_t i = 0; i < smaller.size(); i++) {
                            put(smaller[i].get(), copies[i + 1].bufferOffset);
                        }
                        allocator.flushAllocation(allocation, 0, used);
                        allocator.unmapMemory(allocation);
                    }
                }
            }
        }
        else
        {
            name = "dynamic data";
            size_t uploadSize = stagingSize;
            if(tex->width > 0 && tex->height > 0) {
                uploadSize = std::min(uploadSize, static_cast<size_t>(tex->width) * static_cast<size_t>(tex->height) * 4);
            }

            std::fill(decodeBuffer, decodeBuffer + uploadSize, 0x00);
            std::get<LoaderFunction>(task.src)(decodeBuffer, stagingSize);
            upload_to_allocation(allocator, allocation, decodeBuffer, uploadSize);

            if(!check_state(index, task)) {
                return false;
            } // no need to create the image, because it already needs to be created
        }

        if(copies.empty()) {
            add_copy(0, tex->width, tex->height);
        }
        const vk::ImageSubresourceRange levels(vk::ImageAspectFlagBits::eColor, 0, static_cast<uint32_t>(copies.size()), 0, 1);
        commandBuffer.begin(vk::CommandBufferBeginInfo());

        commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eTransfer, {}, {}, {},
            vk::ImageMemoryBarrier(
                {}, vk::AccessFlagBits::eTransferWrite,
                vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                tex->image, levels));
        commandBuffer.copyBufferToImage(stagingBuffer, tex->image, vk::ImageLayout::eTransferDstOptimal, copies);
        commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {},
            vk::ImageMemoryBarrier(
                vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                tex->image, levels));
        commandBuffer.end();

        debugName(device, tex->image, "Texture \""+name+"\"");
        debugName(device, tex->imageView.get(), "Texture \""+name+"\" View");
        return true;
    }

    void load_obj(std::istream &in, std::vector<vertex_data> &vertices, std::vector<uint32_t> &indices)
    {
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<glm::vec2> texCoords;
        std::vector<std::tuple<int, int, int>> cindices;

        auto read_line = [](std::istream& stream, std::string& line) {
            line.clear();

            char c{};
            while(stream.get(c)) {
                if(c == '\n') {
                    return true;
                }
                if(c != '\r') {
                    line.push_back(c);
                }
            }

            return !line.empty();
        };

        std::string line;
        while(read_line(in, line))
        {
            std::istringstream is(line);
            std::string type;
            is >> type;
            if(type=="v") {
                float x{}, y{}, z{};
                is >> x >> y >> z;
                positions.emplace_back(x, y, z);
            } else if(type=="vt") {
                float u{}, v{};
                is >> u >> v;
                texCoords.emplace_back(u, -v);
            } else if(type=="vn") {
                float x{}, y{}, z{};
                is >> x >> y >> z;
                normals.emplace_back(x, y, z);
            } else if(type=="f") {
                std::array<std::string, 3> args;
                is >> args[0] >> args[1] >> args[2];
                for(const auto& a : args) {
                    std::stringstream s(a);
                    int vertex{}, uv{}, normal{};

                    s >> vertex;
                    s.ignore(1);
                    s >> uv;
                    s.ignore(1);
                    s >> normal;

                    cindices.emplace_back(vertex-1, uv-1, normal-1);
                }
            }
        }

        std::vector<std::tuple<int, int, int>> indexCombos;
        for(auto index : cindices) {
            auto p = std::ranges::find(indexCombos, index);
            if(p == indexCombos.end()) {
                indices.push_back(vertices.size());
                auto [pos, tex, nor] = index;
                vertices.push_back({positions[pos], normals[nor], texCoords[tex]});
                indexCombos.push_back(index);
            } else {
                indices.push_back(std::distance(indexCombos.begin(), p));
            }
        }
    }

    bool load_model(
        int index, LoadTask& task,
        vk::Device device, vma::Allocator allocator, vma::Allocation allocation,
        vk::CommandBuffer commandBuffer,
        size_t stagingSize, vk::Buffer stagingBuffer)
    {
        std::ifstream obj(std::get<std::filesystem::path>(task.src));
        std::vector<vertex_data> vertices;
        std::vector<uint32_t> indices;
        load_obj(obj, vertices, indices);

        if(!check_state(index, task)) {
            return false;
        }

        abstract_model* mesh = std::get<abstract_model*>(task.dst);
        mesh->create_buffers(vertices, indices);

        vk::DeviceSize vertexOffset = 0;
        vk::DeviceSize vertexSize = vertices.size() * sizeof(vertex_data);
        vk::DeviceSize indexOffset = vertexSize;
        vk::DeviceSize indexSize = indices.size() * sizeof(uint32_t);
        vk::DeviceSize uploadSize = vertexSize + indexSize;
        if(uploadSize > stagingSize) {
            spdlog::error("[Resource Loader {}] Model {} is too large for staging buffer ({} > {} bytes)",
                index, task.source_name(), uploadSize, stagingSize);
            return false;
        }

        void* buf = allocator.mapMemory(allocation);
        if(vertexSize > 0) {
            std::memcpy(static_cast<uint8_t*>(buf) + vertexOffset, vertices.data(), static_cast<std::size_t>(vertexSize));
        }
        if(indexSize > 0) {
            std::memcpy(static_cast<uint8_t*>(buf) + indexOffset, indices.data(), static_cast<std::size_t>(indexSize));
        }
        allocator.flushAllocation(allocation, 0, uploadSize);
        allocator.unmapMemory(allocation);

        commandBuffer.begin(vk::CommandBufferBeginInfo());
        auto [dst_vertex_buffer, dst_vertex_offset] = mesh->get_vertex_buffer();
        auto [dst_index_buffer, dst_index_offset] = mesh->get_index_buffer();

        std::vector<vk::BufferMemoryBarrier> uploadBarriers;
        uploadBarriers.reserve(2);
        if(vertexSize > 0) {
            commandBuffer.copyBuffer(stagingBuffer, dst_vertex_buffer, vk::BufferCopy{vertexOffset, dst_vertex_offset, vertexSize});
            uploadBarriers.emplace_back(
                vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eVertexAttributeRead,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                dst_vertex_buffer, dst_vertex_offset, vertexSize);
        }
        if(indexSize > 0) {
            commandBuffer.copyBuffer(stagingBuffer, dst_index_buffer, vk::BufferCopy{indexOffset, dst_index_offset, indexSize});
            uploadBarriers.emplace_back(
                vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eIndexRead,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                dst_index_buffer, dst_index_offset, indexSize);
        }
        if(!uploadBarriers.empty()) {
            commandBuffer.pipelineBarrier(
                vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eVertexInput,
                {}, {}, uploadBarriers, {});
        }
        commandBuffer.end();

        // std::string name = task.source_name();
        // debugName(device, dst_vertex_buffer, "Model \""+name+"\" Vertex Buffer"); // TODO: only do this for exclusive buffers
        // debugName(device, dst_index_buffer, "Model \""+name+"\" Index Buffer");
        return true;
    }
}
