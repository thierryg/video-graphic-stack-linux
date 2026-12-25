# Needs GCC 14+ (or Clang 18+ with libstdc++ 14) for <print> and <expected>.
CXX      ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra
OUT      := bin

all: $(OUT)/loopctl $(OUT)/v4l2-list $(OUT)/v4l2-luma $(OUT)/drm-outputs
	@if pkg-config --exists Qt6Widgets; then $(MAKE) $(OUT)/qt-screens; else echo "skip qt-screens: no Qt 6"; fi

$(OUT)/%: %.cpp v4l2.hpp | $(OUT)
	$(CXX) $(CXXFLAGS) -o $@ $< $(LIBS)
$(OUT)/drm-outputs: LIBS = $(shell pkg-config --cflags --libs libdrm)
$(OUT)/qt-screens: LIBS = -fPIC $(shell pkg-config --cflags --libs Qt6Widgets)
$(OUT):
	mkdir -p $@
clean:
	rm -rf $(OUT)
.PHONY: all clean
