// v4l2-luma.cpp - capture YUYV frames and print the mean luminance: a covered
// lens, a frozen picture and a wrong stride are all visible in the numbers.
//   ./v4l2-luma /dev/video0 30
#include "v4l2.hpp"
#include <cstdlib>
#include <print>

int main(int argc, char **argv)
{
    const std::string path = argc > 1 ? argv[1] : "/dev/video0";
    const int count = argc > 2 ? std::atoi(argv[2]) : 30;

    auto dev = v4l2::Device::open(path);
    if (!dev) {
        std::println(stderr, "{}: {}", path, dev.error().message());
        return 1;
    }
    auto fmt = dev->set_format(640, 480, V4L2_PIX_FMT_YUYV);
    if (!fmt || fmt->pixelformat != V4L2_PIX_FMT_YUYV) {
        std::println(stderr, "{}: YUYV is not available", path);
        return 1;
    }
    std::println("{}x{} stride {}", fmt->width, fmt->height, fmt->bytesperline);
    if (auto r = dev->start(); !r) {
        std::println(stderr, "start: {}", r.error().message());
        return 1;
    }
    for (int i = 0; i < count; ++i) {
        auto r = dev->next([&](std::span<const std::byte> data, const v4l2_buffer &b) {
            std::uint64_t sum = 0, n = 0;
            for (std::uint32_t y = 0; y < fmt->height; ++y) {
                const std::size_t off = std::size_t{y} * fmt->bytesperline; // stride, not width * 2
                if (off + fmt->width * 2 > data.size())
                    break;
                for (std::uint32_t x = 0; x < fmt->width; ++x, ++n)
                    sum += std::to_integer<unsigned>(data[off + x * 2]);
            }
            std::println("frame {:4} t={}.{:06} mean luma {:.1f}", b.sequence, b.timestamp.tv_sec,
                         b.timestamp.tv_usec, n ? double(sum) / n : 0.0);
        });
        if (!r) {
            std::println(stderr, "frame: {}", r.error().message());
            return 1;
        }
    }
}
