# Annex A. Glossary {#glossary .unnumbered}

3A
: Automatic exposure, white balance and focus.

AFBC, DCC, CCS
: Lossless framebuffer compression of Arm, AMD and Intel. It saves bandwidth, not memory.

Atomic commit
: Set of KMS property changes that the kernel applies completely or not at all.

Bayer pattern
: Mosaic of color filters on a sensor. One color for each photosite.

Blanking
: Part of a video signal without pixels.

Bridge
: Chip that converts one display link to another.

Bulk, isochronous
: USB transfer types. Bulk is reliable, without guaranteed bandwidth; isochronous has reserved bandwidth, without retry.

CABAC
: Context-adaptive binary arithmetic coding, the entropy coder of H.264 and its successors.

CEC
: Consumer Electronics Control, the remote control bus of HDMI.

Codec
: Coder and decoder. By extension, a compression format.

Compositor
: Program that assembles windows into the final image. On Wayland, it is also the display server.

Connector
: KMS object for a physical output.

CRTC
: KMS object that generates the timings and blends the planes. The name comes from "CRT controller".

CSI-2, DSI
: Serial links of the MIPI Alliance for cameras and for displays.

CTA-861
: Standard for timings and EDID extension of consumer equipment.

CUDA
: Computing platform of NVIDIA.

Damage
: Part of a surface that changed since the last frame.

DCS, DBI, DPI
: MIPI display command set; command interface with panel memory; parallel pixel interface.

DDC
: Display Data Channel, the I²C bus of a monitor cable.

dma-buf
: Memory buffer that drivers share through a file descriptor.

DPI, LVDS
: Parallel RGB interface; low-voltage differential signaling, a serial version for panels.

DRM
: Direct Rendering Manager, the graphics subsystem of the kernel.

DRM master
: The only client that can change the display configuration.

Dumb buffer
: Simple buffer for CPU drawing, the same on all KMS drivers.

EDID
: Data block in a monitor that describes its identity and capabilities.

EGL
: Interface between OpenGL and window systems.

Fence
: Object that is signaled when a job is finished.

FID
: Bit of a UVC header that toggles at each frame.

FourCC
: Code of four characters for a pixel format or a codec.

FunctionFS
: File system to write a USB device function in user space.

Gallium
: Framework for OpenGL drivers in Mesa.

GBM
: Generic Buffer Management, allocator of buffers for rendering and scanout.

GEM
: Graphics Execution Manager, buffer objects of DRM.

GOP
: Group of pictures, from one entry point to the next.

HPD
: Hot Plug Detect.

ICD
: Installable client driver: an OpenCL or Vulkan implementation that a loader finds at run time.

IDR
: Picture without reference to the past; a decoder can start there. In the kernel, also an integer to pointer table.

ISP
: Image signal processor. It converts raw sensor data to a picture.

KMS
: Kernel mode setting.

Level, profile
: Limits of size and rate; set of tools of a codec.

libdrm
: User-space library for the DRM ioctls.

Luma, chroma
: Brightness and color difference components.

Media controller
: Kernel API that describes the blocks of a camera as a graph.

Mesa
: Collection of OpenGL and Vulkan drivers.

Modifier
: 64-bit code for the arrangement of pixels in memory.

NAL unit
: Packet of an H.264, HEVC or VVC stream.

Page flip
: Change of the scanned-out buffer, normally at vblank.

Pipeline handler
: Platform code in libcamera.

Pitch, stride
: Distance in bytes between two lines.

Plane
: In KMS, a source of pixels. In a format, a separate array of components.

Portal
: D-Bus service that gives a sandboxed application a controlled access.

PRIME
: Sharing of GEM buffers through dma-buf; by extension, use of several GPUs.

PTX
: Virtual assembly language of CUDA.

PSNR, SSIM, VMAF
: Measures of the similarity between two pictures.

PTS
: Presentation timestamp.

Quantization
: Division and rounding of coefficients; the lossy step of a codec.

Render node
: `/dev/dri/renderDN`, GPU access without display control.

Rolling shutter
: Exposure of the lines one after the other.

Scanout
: Continuous reading of a framebuffer by the display controller.

Shader
: Program that runs on the GPU.

SPIR-V
: Binary format of shaders for Vulkan.

Subgroup, warp, wavefront
: Lanes of a GPU that execute one instruction together.

Subdevice
: V4L2 object for a block such as a sensor.

Tearing
: Two frames visible at the same time on the screen.

TMDS, FRL
: Signaling methods of DVI and HDMI; HDMI 2.1 added fixed rate link.

Token (v4l2loopback)
: Right to set the format or to stream in one direction.

Underrun
: The display controller does not receive pixels in time.

URB
: USB request block, a transfer in the Linux USB stack.

UVC
: USB Video Class.

VA-API
: Video Acceleration API.

Vblank
: Vertical blanking interval.

videobuf2, vb2
: Kernel framework for the buffers of V4L2 drivers.

VRR
: Variable refresh rate.

VT
: Virtual terminal.

WebGL, WebGPU
: Graphics APIs in browsers.

Xwayland
: X server that shows its windows on a Wayland compositor.

YUYV
: Packed 4:2:2 format with 8-bit samples; YUY2 is the same.
