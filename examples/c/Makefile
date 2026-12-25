CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra
PKG     := pkg-config
OUT     := bin
PLAIN   := v4l2-enum v4l2-capture vcam-feed edid-dump vcam-ondemand loopctl
XDG_XML := $(shell $(PKG) --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml

all: $(addprefix $(OUT)/,$(PLAIN) raster drm-enum kms-legacy kms-atomic isp xcb-outputs wl-shm-window gbm-egl gl-camera)
	@if $(PKG) --exists gtk4; then $(MAKE) $(OUT)/gtk4-monitors; else echo "skip gtk4-monitors: no gtk4"; fi
	@if $(PKG) --exists libvlc; then $(MAKE) $(OUT)/vlc-play $(OUT)/vlc-to-vcam; else echo "skip vlc-*: no libvlc"; fi

$(OUT)/%: %.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

$(OUT)/raster $(OUT)/isp: LIBS = -lm
$(OUT)/drm-enum $(OUT)/kms-atomic $(OUT)/kms-legacy: LIBS = $(shell $(PKG) --cflags --libs libdrm)
$(OUT)/xcb-outputs: LIBS = $(shell $(PKG) --cflags --libs xcb xcb-randr)
$(OUT)/gbm-egl: LIBS = $(shell $(PKG) --cflags --libs gbm egl glesv2)
$(OUT)/vlc-play $(OUT)/vlc-to-vcam: LIBS = $(shell $(PKG) --cflags --libs libvlc)
$(OUT)/gtk4-monitors: LIBS = $(shell $(PKG) --cflags --libs gtk4)

$(OUT)/wl-shm-window: wl-shm-window.c | $(OUT)
	wayland-scanner client-header $(XDG_XML) $(OUT)/xdg-shell-client-protocol.h
	wayland-scanner private-code $(XDG_XML) $(OUT)/xdg-shell-protocol.c
	$(CC) $(CFLAGS) -I$(OUT) -o $@ $< $(OUT)/xdg-shell-protocol.c $(shell $(PKG) --cflags --libs wayland-client)

$(OUT)/gl-camera: gl-camera.c $(OUT)/wl-shm-window
	$(CC) $(CFLAGS) -I$(OUT) -o $@ $< $(OUT)/xdg-shell-protocol.c $(shell $(PKG) --cflags --libs egl glesv2 wayland-client wayland-egl libdrm)

$(OUT):
	mkdir -p $@

clean:
	rm -rf $(OUT)

.PHONY: all clean
