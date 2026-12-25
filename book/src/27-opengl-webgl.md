# OpenGL and WebGL {#opengl}

[Chapter 7](#rendering) described the drivers. This chapter is about programming: how to put a picture on the GPU, transform it, and get it back.

## The model

![Pipeline of OpenGL; the yellow stages are your programs](img/gl-pipeline.svg)

| Object | Content | Created with |
|---|---|---|
| Buffer (VBO, UBO, SSBO, PBO) | Raw memory: vertices, constants, pixels in transfer | `glBufferData()` |
| Vertex array (VAO) | How to read the vertices | `glVertexAttribPointer()` |
| Texture | Image with filter and wrap modes | `glTexStorage2D()`, `glTexSubImage2D()` |
| Framebuffer (FBO) | Destination of the drawing: textures or renderbuffers | `glFramebufferTexture2D()` |
| Program | Linked shaders | `glCreateProgram()` |
| Sync | Fence in the command stream | `glFenceSync()` |

| Qualifier in GLSL | Meaning |
|---|---|
| `in`, `out` | From the previous stage, to the next one. Interpolated between vertex and fragment |
| `uniform` | The same for all the invocations of a draw |
| `layout(location = 0)` | Fixed slot, without a query by name |
| `precision highp float` | Required in the fragment shaders of OpenGL ES |

| Version | Year | Important for video |
|---|---|---|
| OpenGL 2.0, ES 2.0 | 2004, 2007 | Shaders |
| OpenGL 3.0, ES 3.0 | 2008, 2012 | Integer textures, PBO, several targets, sync objects |
| OpenGL 4.3, ES 3.1 | 2012, 2014 | Compute shaders, image load and store |
| OpenGL 4.6 | 2017 | SPIR-V. The last version |

OpenGL is stable, not dead: Mesa maintains it, more and more through zink on Vulkan. For a new engine, take Vulkan. For a video effect or an interface, OpenGL ES is much shorter.

## Coordinates and the full-screen triangle

Positions leave the vertex shader in *clip space*. After division by `w`, the visible cube is −1 to +1. Texture coordinates go from 0 to 1. **The origin is at the bottom left** in OpenGL, but the first line of a video frame is
the top one: one of the two must be flipped, exactly once.

For image processing, draw one triangle larger than the screen. It needs no vertex buffer:

```glsl
#version 310 es
void main() {
    vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0;
    gl_Position = vec4(p, 0.0, 1.0);
}
```

Two triangles would compute the pixels of their common edge twice.

## Video in a shader

| Format | Textures |
|---|---|
| I420 | Three `GL_R8`: Y, U, V |
| NV12 | `GL_R8` for Y, `GL_RG8` for UV at half size |
| P010 | `GL_R16`, `GL_RG16` (extension in ES) |
| YUYV | One `GL_RGBA8` of half width: a texel is Y0 U Y1 V |
| Any, with a dma-buf | `samplerExternalOES`: the driver converts |

```glsl
// NV12, BT.709, limited range
float y = 1.1644 * (texture(luma, uv).r - 0.0627);
vec2  c = texture(chroma, uv).rg - 0.502;
vec3  rgb = vec3(y + 1.7927 * c.y, y - 0.2132 * c.x - 0.5329 * c.y, y + 2.1124 * c.x);
```

Filtering is a trap for YUYV: a linear filter would mix Y0 and Y1 of different positions. Use `texelFetch()`.

### Example: camera to OpenGL

The program has three paths: upload of each frame, import of the V4L2 buffers without a copy, and a Wayland window. It always takes the **newest** frame and gives the others back.

<!-- include-code: c examples/c/gl-camera.c -->
<!-- include-code: text results/gl-camera.txt -->

This is the output in the virtual machine, with `vivid` as the camera and the CPU as the GPU. The dma-buf import works, but it saves nothing here, because `llvmpipe` reads the same memory. On real hardware, it removes one copy per
frame. `vivid` gives timestamps that can be in the future, so its frame age is not a measure of latency. The last lines belong to the ISP of [Chapter 29](#capture-rendering).

## Move pixels efficiently

| Direction | Slow | Better |
|---|---|---|
| CPU to GPU | `glTexImage2D()` for each frame: new allocation | `glTexStorage2D()` once, then `glTexSubImage2D()` |
| | | Two or three *pixel buffer objects* in rotation: the upload is asynchronous |
| | | dma-buf import: no copy |
| GPU to CPU | `glReadPixels()` to memory: waits for the GPU | `glReadPixels()` into a PBO, `glFenceSync()`, map it one or two frames later |
| GPU to encoder or display | Read back, upload | Export a dma-buf: `eglExportDMABUFImageMESA()` or GBM |

`glFinish()` waits for everything. Use it in measurements only. To measure the GPU alone, use timer queries (`GL_EXT_disjoint_timer_query`).

## Errors and tools

1. A black picture: check the shader log, the link status and `glCheckFramebufferStatus()`. An incomplete texture (missing mipmaps) reads as black.
2. `glGetError()` has low precision. Create a debug context and use `glDebugMessageCallback()` (`KHR_debug`).
3. **RenderDoc** records a frame and shows each draw, texture and shader. **apitrace** records and replays the calls.
4. `MESA_DEBUG=1`, `LIBGL_ALWAYS_SOFTWARE=1`, `MESA_LOADER_DRIVER_OVERRIDE=zink` help to find out if the driver is the cause.
5. The context belongs to one thread at a time.

## WebGL {#webgl}

WebGL 2 is OpenGL ES 3.0 in JavaScript, with stricter checks. There are no compute shaders. The browser does not call the driver directly:

| Browser | Path on Linux |
|---|---|
| Chrome | WebGL, command buffer to the GPU process, ANGLE, then OpenGL or Vulkan |
| Firefox | WebGL, its own process, then OpenGL ES through EGL |
| Without a usable GPU | Software: SwiftShader in Chrome, llvmpipe in Mesa |

`texImage2D()` accepts a `<video>` element, an `ImageBitmap` or a WebCodecs `VideoFrame`. The browser converts YUV to RGB, and can stay on the GPU.

### Example: effects on a camera

The page has five effects: mirror, gray, blur, edges and green screen. `requestVideoFrameCallback()` draws once for each new camera frame, not for each refresh of the screen.

<!-- include-code: html examples/web/webgl.html -->

The canvas can become a camera again: `canvas.captureStream(30)` gives a track for `RTCPeerConnection`. This is a virtual camera **inside** one page. For all the applications, use v4l2loopback ([Chapter 18](#v4l2loopback)).

The test starts Chrome without a window, with the fake camera of the browser, and checks each effect. This is the result on the host with Vulkan enabled:

<!-- include-code: json results/webgl.json -->
<!-- include-code: javascript examples/nodejs/webgl-test.mjs -->

Two facts from the test. In headless mode, our Chrome 159 did not give WebGL without a flag; `--enable-unsafe-swiftshader` permits the software renderer. The fake camera makes 20 frames per second, so this rate is
not a limit of WebGL.

| Problem | Test |
|---|---|
| "WebGL not supported" | `chrome://gpu`, `about:support`: blocked driver? |
| Slow | Is the renderer "SwiftShader" or "llvmpipe"? Extension `WEBGL_debug_renderer_info` |
| Context lost | Listen to `webglcontextlost`; create the resources again |
| Black texture from another site | CORS: `crossorigin="anonymous"` |

## WebGPU {#webgpu}

WebGPU is not a new WebGL: it has the model of Vulkan (pipelines, bind groups, command buffers) and **compute shaders**, in the language WGSL.

On Linux, support is recent. In January 2026, the Chrome team described a gradual activation that started with Intel Gen12 and later GPUs. In May 2026, Firefox still had it behind a flag in the stable version on Linux. Test `navigator.gpu`,
then `requestAdapter()`, and keep a WebGL version. On our host, Chrome 159 found no adapter in headless mode by default. With `--enable-unsafe-webgpu`, it used the software adapter, and the result was identical to the CPU.

<!-- include-code: html examples/web/webgpu.html -->

| Library | Use |
|---|---|
| three.js, Babylon.js | 3D scenes, on WebGL and WebGPU |
| PixiJS | 2D |
| regl, TWGL | Thin wrapper of WebGL |
| Dawn, wgpu | WebGPU outside the browser, in C++ and Rust |
| Emscripten | C and C++ with OpenGL ES to WebAssembly and WebGL |
