# Build what this machine can build; run with "make bench".
CC     ?= cc
CFLAGS ?= -O3 -Wall -Wextra
CLANG  ?= clang
O      := bin
have    = $(shell echo '$(1)' | $(CC) $(CPPFLAGS) -E -x c - >/dev/null 2>&1 && echo yes)
ALL    := $(O)/yuv-cpu
ifeq ($(call have,\#include <GLES3/gl31.h>),yes)
ALL    += $(O)/yuv-gl
endif
ifeq ($(call have,\#include <CL/cl.h>),yes)
ALL    += $(O)/yuv-cl
endif
ifeq ($(call have,\#include <vulkan/vulkan.h>),yes)
ALL    += $(O)/yuv-vk
endif
ifneq ($(shell ldconfig -p 2>/dev/null | grep libcuda.so.1),)
ALL    += $(O)/yuv-cuda
endif

all: $(ALL)
$(O)/yuv-cpu: LIBS = -pthread
$(O)/yuv-gl:  LIBS = -lEGL -lGLESv2
$(O)/yuv-cl:  LIBS = -l:libOpenCL.so.1
$(O)/yuv-vk:  LIBS = -lvulkan
$(O)/yuv-cuda: LIBS = -l:libcuda.so.1
$(O)/yuv-vk:  $(O)/yuyv.spv
$(O)/yuv-cuda: $(O)/yuyv.ptx

$(O)/%: %.c bench.h | $(O)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LIBS)
$(O)/yuyv.spv: yuyv.comp | $(O)
	glslangValidator -V -o $@ $<
$(O)/yuyv.ptx: yuyv.cu | $(O)
	$(CLANG) -x cuda --cuda-device-only --cuda-gpu-arch=sm_75 -nocudainc -nocudalib -O3 -S -o $@ $<
$(O):
	mkdir -p $@

bench: all
	@echo '| Method | Complete, ms | Conversion only, ms | Identical |'; echo '|---|--:|--:|---|'
	@$(O)/yuv-cpu
	@! test -x $(O)/yuv-gl   || $(O)/yuv-gl
	@! test -x $(O)/yuv-cl   || $(O)/yuv-cl yuyv.cl
	@! test -x $(O)/yuv-vk   || $(O)/yuv-vk $(O)/yuyv.spv
	@! test -x $(O)/yuv-cuda || $(O)/yuv-cuda $(O)/yuyv.ptx
clean:
	rm -rf $(O)
.PHONY: all bench clean
