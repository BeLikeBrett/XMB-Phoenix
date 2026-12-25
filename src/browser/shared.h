/* XMB Phoenix — what the shell and its browser process share. See helper.cpp. */
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace browser_ipc {

/*
 * One block of memory, made by the shell and handed over as a file descriptor.
 *
 * The page's picture is triple buffered: the browser always has one to draw in,
 * the shell always has one to read, and the third is the newest finished one.
 * `middle` says which that is, with `fresh` set when the shell has not had it.
 * Neither side ever waits for the other.
 */
constexpr std::uint32_t magic = 0x424D5832;
constexpr int max_tabs = 8;
constexpr int thumb_width = 640;
constexpr int thumb_height = 360;
constexpr std::uint32_t fresh = 4;

struct header {
    std::uint32_t magic;
    std::uint32_t width;
    std::uint32_t height;
    std::atomic<std::uint32_t> middle;
    /* Goes up each time a tab's small picture is redrawn. */
    std::atomic<std::uint32_t> thumb_serial[max_tabs];
};

constexpr std::size_t header_bytes = 4096;
static_assert(sizeof(header) <= header_bytes);

constexpr std::size_t frame_bytes(std::size_t w, std::size_t h) { return w*h*4; }
constexpr std::size_t thumb_bytes = std::size_t{thumb_width}*thumb_height*4;
constexpr std::size_t total_bytes(std::size_t w, std::size_t h) {
    return header_bytes + 3*frame_bytes(w, h) + max_tabs*thumb_bytes;
}

inline std::uint8_t* frame(void* base, std::size_t w, std::size_t h, unsigned i) {
    return static_cast<std::uint8_t*>(base) + header_bytes + i*frame_bytes(w, h);
}
inline std::uint8_t* thumb(void* base, std::size_t w, std::size_t h, unsigned i) {
    return static_cast<std::uint8_t*>(base) + header_bytes + 3*frame_bytes(w, h) + i*thumb_bytes;
}

}
