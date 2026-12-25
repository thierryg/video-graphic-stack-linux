// drm-outputs.cpp - outputs, modes and aspect ratios through libdrm with
// unique_ptr ownership.
//   g++ -std=c++23 -O2 -o drm-outputs drm-outputs.cpp $(pkg-config --cflags --libs libdrm)
#include <fcntl.h>
#include <memory>
#include <numeric>
#include <print>
#include <set>
#include <string>
#include <tuple>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

template <auto Fn> struct Deleter {
    template <typename T> void operator()(T *p) const { Fn(p); }
};
using Resources = std::unique_ptr<drmModeRes, Deleter<drmModeFreeResources>>;
using Connector = std::unique_ptr<drmModeConnector, Deleter<drmModeFreeConnector>>;

int main()
{
    for (int i = 0; i < 16; ++i) {
        const std::string node = "/dev/dri/card" + std::to_string(i);
        const int fd = ::open(node.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (Resources res{drmModeGetResources(fd)}) {
            for (int c = 0; c < res->count_connectors; ++c) {
                Connector con{drmModeGetConnectorCurrent(fd, res->connectors[c])};
                if (!con)
                    continue;
                const char *type = drmModeGetConnectorTypeName(con->connector_type);
                std::println("{} {}-{}: {}", node, type ? type : "Unknown", con->connector_type_id,
                             con->connection == DRM_MODE_CONNECTED ? "connected" : "not connected");
                std::set<std::tuple<int, int>, std::greater<>> sizes;
                for (int m = 0; m < con->count_modes; ++m)
                    sizes.emplace(con->modes[m].hdisplay, con->modes[m].vdisplay);
                for (auto [w, h] : sizes) {
                    const int g = std::gcd(w, h);
                    std::println("    {:>4}x{:<4} {:>3}:{:<3} ({:.3f})", w, h, w / g, h / g, double(w) / h);
                }
            }
        }
        ::close(fd);
    }
}
