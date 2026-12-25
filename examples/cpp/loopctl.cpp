// loopctl.cpp - v4l2loopback-ctl in C++23. Same commands as examples/c/loopctl.c.
//   g++ -std=c++23 -O2 -o loopctl loopctl.cpp
#include <algorithm>
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <format>
#include <fstream>
#include <linux/videodev2.h>
#include <print>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <system_error>
#include <unistd.h>
#include <vector>

struct LoopConfig {
    std::int32_t output_nr = -1, unused = -1;
    char card_label[32]{};
    std::uint32_t min_width = 0, max_width = 0, min_height = 0, max_height = 0;
    std::int32_t max_buffers = 0, max_openers = 0, debug = 0, announce_all_caps = -1;
};
static_assert(sizeof(LoopConfig) == 72);

constexpr unsigned long kVersion = _IOR('~', 0, __u32), kAdd = _IOW('~', 1, LoopConfig),
                        kRemove = _IOW('~', 2, __u32), kQuery = _IOWR('~', 3, LoopConfig);
constexpr __u32 kKeepFormat = V4L2_CID_USER_BASE | 0xf000, kTimeout = kKeepFormat + 2,
                kTimeoutImageIo = kKeepFormat + 3;
constexpr auto kOut = V4L2_BUF_TYPE_VIDEO_OUTPUT;

struct Usage : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class File {
public:
    explicit File(const std::string &path) : fd_(::open(path.c_str(), O_RDWR | O_CLOEXEC))
    {
        if (fd_ < 0)
            throw std::system_error(errno, std::system_category(), path);
    }
    ~File() { ::close(fd_); }
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    template <typename T> int call(const char *what, unsigned long request, T arg) const
    {
        int r = ::ioctl(fd_, request, arg);
        if (r < 0)
            throw std::system_error(errno, std::system_category(), what);
        return r;
    }
    template <typename T> bool try_call(unsigned long request, T *arg) const { return ::ioctl(fd_, request, arg) >= 0; }
    void control(__u32 id, __s32 value) const
    {
        v4l2_control c{id, value};
        call("VIDIOC_S_CTRL", VIDIOC_S_CTRL, &c);
    }
    int fd() const { return fd_; }

private:
    int fd_;
};

const std::string kControl = "/dev/v4l2loopback";
const std::filesystem::path kSysfs = "/sys/devices/virtual/video4linux";

int to_int(std::string_view s)
{
    int v{};
    auto [p, e] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (e != std::errc{} || p != s.data() + s.size())
        throw Usage(std::format("{} is not a number", s));
    return v;
}

int number(std::string_view dev)
{
    constexpr std::string_view prefix = "/dev/video";
    if (!dev.starts_with(prefix))
        throw Usage(std::format("{} is not /dev/videoN", dev));
    return to_int(dev.substr(prefix.size()));
}

std::string attribute(int nr, const char *name)
{
    std::ifstream f(kSysfs / std::format("video{}", nr) / name);
    std::string line;
    std::getline(f, line);
    return line;
}

std::string caps_of(int nr)
{
    auto c = attribute(nr, "format");
    return c.empty() ? "any" : c;
}

void set_fps(int nr, std::string_view fps)
{
    auto slash = fps.find('/');
    int num = to_int(fps.substr(0, slash)), den = slash == fps.npos ? 1 : to_int(fps.substr(slash + 1));
    if (num <= 0 || den <= 0)
        throw Usage("bad rate");
    std::ofstream f(kSysfs / std::format("video{}", nr) / "format");
    if (!(f << std::format("@{}/{}", num, den) << std::flush))
        throw std::system_error(errno, std::system_category(), "format");
}

void list()
{
    File ctl(kControl);
    std::vector<int> devices;
    if (std::filesystem::exists(kSysfs))
        for (auto &e : std::filesystem::directory_iterator(kSysfs))
            if (auto n = e.path().filename().string(); n.starts_with("video"))
                devices.push_back(to_int(std::string_view(n).substr(5)));
    std::ranges::sort(devices);
    for (int nr : devices) {
        LoopConfig c{.output_nr = nr};
        if (ctl.try_call(kQuery, &c))
            std::println("/dev/video{}\t{}\t{}\t{}", nr, c.card_label, attribute(nr, "state"), caps_of(nr));
    }
}

void add(std::span<const std::string_view> args)
{
    LoopConfig c;
    for (auto a : args) {
        if (a.starts_with('/')) {
            c.output_nr = c.unused = number(a);
            continue;
        }
        auto eq = a.find('=');
        if (eq == a.npos)
            throw Usage(std::format("unknown argument {}", a));
        auto key = a.substr(0, eq), value = a.substr(eq + 1);
        if (key == "name")
            value.copy(c.card_label, sizeof(c.card_label) - 1);
        else if (key == "exclusive_caps")
            c.announce_all_caps = !to_int(value);
        else if (key == "max_buffers")
            c.max_buffers = to_int(value);
        else if (key == "max_openers")
            c.max_openers = to_int(value);
        else if (key == "max_width")
            c.max_width = to_int(value);
        else if (key == "max_height")
            c.max_height = to_int(value);
        else
            throw Usage(std::format("unknown option {}", key));
    }
    if (c.max_buffers > 32)
        throw Usage("max_buffers must be at most 32");
    std::println("/dev/video{}", File(kControl).call("add", kAdd, &c));
}

void query(int nr)
{
    LoopConfig c{.output_nr = nr};
    File(kControl).call("query", kQuery, &c);
    std::println("device: /dev/video{}\nname: {}\nwidth: {}-{}\nheight: {}-{}\nmax_buffers: {}\nmax_openers: {}\nexclusive_caps: {:d}",
                 c.output_nr, c.card_label, c.min_width, c.max_width, c.min_height, c.max_height, c.max_buffers,
                 c.max_openers, !c.announce_all_caps);
}

void set_caps(std::string_view dev, std::string_view caps)
{
    {
        File v{std::string(dev)};
        if (caps == "any")
            return v.control(kKeepFormat, 0);
        auto size = caps.substr(0, caps.find('@'));
        auto x = size.find('x');
        if (size.size() < 8 || size[4] != ':' || x == size.npos)
            throw Usage("expected FOURCC:WIDTHxHEIGHT[@FPS]");
        v4l2_format f{};
        f.type = kOut;
        f.fmt.pix.pixelformat = v4l2_fourcc(size[0], size[1], size[2], size[3]);
        f.fmt.pix.width = to_int(size.substr(5, x - 5));
        f.fmt.pix.height = to_int(size.substr(x + 1));
        v.call("VIDIOC_S_FMT", VIDIOC_S_FMT, &f);
        v.control(kKeepFormat, 1);
    }
    if (auto at = caps.find('@'); at != caps.npos)
        set_fps(number(dev), caps.substr(at + 1));
}

void get_fps(const std::string &dev)
{
    File v(dev);
    v4l2_streamparm p{};
    p.type = kOut;
    if (!v.try_call(VIDIOC_G_PARM, &p)) {
        p.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        v.call("VIDIOC_G_PARM", VIDIOC_G_PARM, &p);
    }
    auto t = p.parm.capture.timeperframe;
    std::println("{}/{}", t.denominator, t.numerator);
}

void timeout_image(const std::string &dev, int ms, const std::string &file)
{
    File(dev).control(kTimeoutImageIo, 1); // acts on the next open
    {
        File v(dev);
        v4l2_format f{};
        f.type = kOut;
        v.call("VIDIOC_G_FMT", VIDIOC_G_FMT, &f);
        v.call("VIDIOC_S_FMT", VIDIOC_S_FMT, &f);
        v4l2_requestbuffers r{};
        r.count = 1, r.type = kOut, r.memory = V4L2_MEMORY_MMAP;
        v.call("VIDIOC_REQBUFS", VIDIOC_REQBUFS, &r);
        v4l2_buffer b{};
        b.type = kOut, b.memory = V4L2_MEMORY_MMAP;
        v.call("VIDIOC_QUERYBUF", VIDIOC_QUERYBUF, &b);
        if (std::filesystem::file_size(file) != f.fmt.pix.sizeimage)
            throw std::runtime_error(std::format("{}: expected {} bytes", file, f.fmt.pix.sizeimage));
        void *p = ::mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, v.fd(), b.m.offset);
        if (p == MAP_FAILED)
            throw std::system_error(errno, std::system_category(), "mmap");
        std::ifstream(file, std::ios::binary).read(static_cast<char *>(p), f.fmt.pix.sizeimage);
        ::munmap(p, b.length);
    }
    File(dev).control(kTimeout, ms);
}

int main(int argc, char **argv)
try {
    std::vector<std::string_view> a(argv + 1, argv + argc);
    auto is = [&](std::string_view name, std::size_t n) { return !a.empty() && a[0] == name && a.size() == n; };
    if (is("version", 1)) {
        __u32 v{};
        File(kControl).call("version", kVersion, &v);
        std::println("{}.{}.{}", v >> 16, v >> 8 & 0xff, v & 0xff);
    } else if (is("list", 1))
        list();
    else if (!a.empty() && a[0] == "add")
        add(std::span(a).subspan(1));
    else if (is("delete", 2))
        File(kControl).call("delete", kRemove, static_cast<unsigned long>(number(a[1])));
    else if (is("query", 2))
        query(number(a[1]));
    else if (is("get-caps", 2))
        std::println("{}", caps_of(number(a[1])));
    else if (is("set-caps", 3))
        set_caps(a[1], a[2]);
    else if (is("get-fps", 2))
        get_fps(std::string(a[1]));
    else if (is("set-fps", 3))
        set_fps(number(a[1]), a[2]);
    else if (is("timeout-image", 4))
        timeout_image(std::string(a[1]), to_int(a[2]), std::string(a[3]));
    else
        throw Usage("usage: loopctl version|list|add|delete|query|get-caps|set-caps|get-fps|set-fps|timeout-image ...");
} catch (const Usage &e) {
    std::println(stderr, "loopctl: {}", e.what());
    return 2;
} catch (const std::exception &e) {
    std::println(stderr, "loopctl: {}", e.what());
    return 1;
}
