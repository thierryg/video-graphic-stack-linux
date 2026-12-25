// v4l2-list.cpp - cameras, formats and sizes with C++23 (std::expected, std::print).
//   g++ -std=c++23 -O2 -Wall -Wextra -o v4l2-list v4l2-list.cpp
#include "v4l2.hpp"
#include <algorithm>
#include <filesystem>
#include <print>

int main()
{
    namespace fs = std::filesystem;
    std::vector<std::string> nodes;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator("/sys/class/video4linux", ec))
        if (auto n = e.path().filename().string(); n.starts_with("video"))
            nodes.push_back("/dev/" + n);
    std::ranges::sort(nodes);

    for (const auto &path : nodes) {
        auto dev = v4l2::Device::open(path);
        if (!dev) {
            std::println(stderr, "{}: {}", path, dev.error().message());
            continue;
        }
        auto cap = dev->call(VIDIOC_QUERYCAP, v4l2_capability{});
        if (!cap || !(cap->device_caps & V4L2_CAP_VIDEO_CAPTURE))
            continue; // metadata, output or mem2mem node
        std::println("{}  {}  [{}]", path, reinterpret_cast<const char *>(cap->card),
                     reinterpret_cast<const char *>(cap->bus_info));
        v4l2_fmtdesc fd{};
        fd.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        for (const auto &f : dev->enumerate(VIDIOC_ENUM_FMT, fd)) {
            v4l2_frmsizeenum sz{};
            sz.pixel_format = f.pixelformat;
            std::print("  {}:", v4l2::fourcc(f.pixelformat));
            for (const auto &s : dev->enumerate(VIDIOC_ENUM_FRAMESIZES, sz)) {
                if (s.type == V4L2_FRMSIZE_TYPE_DISCRETE)
                    std::print(" {}x{}", s.discrete.width, s.discrete.height);
                else
                    std::print(" {}x{}..{}x{}", s.stepwise.min_width, s.stepwise.min_height,
                               s.stepwise.max_width, s.stepwise.max_height);
            }
            std::println("");
        }
    }
}
