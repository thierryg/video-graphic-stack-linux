// v4l2.hpp - small RAII layer over the V4L2 UAPI (C++23, header only).
#pragma once
#include <cerrno>
#include <cstdint>
#include <expected>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <span>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

namespace v4l2 {

template <typename T> using Result = std::expected<T, std::error_code>;

inline std::unexpected<std::error_code> last_error()
{
    return std::unexpected(std::error_code(errno, std::system_category()));
}

inline std::string fourcc(std::uint32_t v)
{
    return {char(v), char(v >> 8), char(v >> 16), char(v >> 24)};
}

class Device {
public:
    static Result<Device> open(const std::string &path)
    {
        int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            return last_error();
        return Device(fd);
    }
    Device(Device &&o) noexcept : fd_(std::exchange(o.fd_, -1)), maps_(std::move(o.maps_)) {}
    Device &operator=(Device &&) = delete;
    ~Device()
    {
        for (auto m : maps_)
            ::munmap(m.data(), m.size());
        if (fd_ >= 0)
            ::close(fd_);
    }

    // The ioctl argument type is checked against the size encoded in the request.
    template <typename T> Result<T> call(unsigned long req, T arg = {}) const
    {
        int r;
        do
            r = ::ioctl(fd_, req, &arg);
        while (r < 0 && errno == EINTR);
        if (r < 0)
            return last_error();
        return arg;
    }

    // Run an enumeration ioctl until the driver returns EINVAL.
    template <typename T> std::vector<T> enumerate(unsigned long req, T proto) const
    {
        std::vector<T> out;
        for (proto.index = 0;; ++proto.index) {
            auto r = call(req, proto);
            if (!r)
                return out;
            out.push_back(*r);
        }
    }

    Result<v4l2_pix_format> set_format(std::uint32_t w, std::uint32_t h, std::uint32_t cc) const
    {
        v4l2_format f{};
        f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        f.fmt.pix.width = w;
        f.fmt.pix.height = h;
        f.fmt.pix.pixelformat = cc;
        f.fmt.pix.field = V4L2_FIELD_NONE;
        return call(VIDIOC_S_FMT, f).transform([](auto r) { return r.fmt.pix; });
    }

    Result<void> start(unsigned count = 4)
    {
        v4l2_requestbuffers rb{};
        rb.count = count;
        rb.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        rb.memory = V4L2_MEMORY_MMAP;
        auto got = call(VIDIOC_REQBUFS, rb);
        if (!got)
            return std::unexpected(got.error());
        for (std::uint32_t i = 0; i < got->count; ++i) {
            auto b = call(VIDIOC_QUERYBUF, buffer(i));
            if (!b)
                return std::unexpected(b.error());
            void *p = ::mmap(nullptr, b->length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, b->m.offset);
            if (p == MAP_FAILED)
                return last_error();
            maps_.emplace_back(static_cast<std::byte *>(p), b->length);
            if (auto q = call(VIDIOC_QBUF, buffer(i)); !q)
                return std::unexpected(q.error());
        }
        auto on = call(VIDIOC_STREAMON, int{V4L2_BUF_TYPE_VIDEO_CAPTURE});
        return on ? Result<void>{} : std::unexpected(on.error());
    }

    // Give one frame to f(span, v4l2_buffer), then return the buffer to the driver.
    template <typename F> Result<void> next(F &&f, int timeout_ms = 2000)
    {
        pollfd p{.fd = fd_, .events = POLLIN, .revents = 0};
        if (::poll(&p, 1, timeout_ms) <= 0)
            return std::unexpected(std::make_error_code(std::errc::timed_out));
        auto b = call(VIDIOC_DQBUF, buffer(0));
        if (!b)
            return std::unexpected(b.error());
        f(std::span<const std::byte>(maps_[b->index]).first(b->bytesused), *b);
        auto q = call(VIDIOC_QBUF, buffer(b->index));
        return q ? Result<void>{} : std::unexpected(q.error());
    }

private:
    explicit Device(int fd) : fd_(fd) {}
    static v4l2_buffer buffer(std::uint32_t i)
    {
        v4l2_buffer b{};
        b.index = i;
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        return b;
    }
    int fd_;
    std::vector<std::span<std::byte>> maps_;
};

} // namespace v4l2
