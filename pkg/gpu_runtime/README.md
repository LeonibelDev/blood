# gpu_runtime

Pure-Blood hardware provider for the `gpu` package's `gpu.Gpu`, `gpu.Swapchain`, `gpu.Interop`, and `gpu.RayTracing` services — zero C, Objective-C, or C++ source files.

## Backends

- **Metal (macOS/Darwin):** implemented with `@objc` and `pkg/objc` — autorelease pools, ARC, and `@objc_block` completion handlers — with zero `std.Unsafe`. Provides a `CAMetalLayer` swapchain, `IOSurface` import/export, and a ray-tracing capability query.
- **Vulkan 1.3 (Linux and Windows):** runtime-loads `libvulkan.so.1` (Linux) or `vulkan-1.dll` (Windows) through `@indirect`, with no link-time Vulkan dependency. Uses dynamic rendering and synchronization2, infers descriptor layouts from SPIR-V via `shader_reflect`, persists `VkPipelineCache` blobs wrapped in `gpu.CacheHeader`, supplies timestamp query pools, a `VkSurfaceKHR` swapchain, external-memory FD hooks, and a ray-tracing capability query. Caller roots that wire raw Vulkan handles wrap the provider:
  ```blood
  provide { std.Unsafe } {
      provide { gpu_runtime.Vulkan } { ... }
  }
  ```
- **Windows / D3D12:** `gpu_runtime.Native` selects Vulkan 1.3 through `vulkan-1.dll` on Windows today. `d3d12.blood` supplies DXGI format mapping and a safe `LoadLibraryExA` probe plus COM-vtable index skeleton; Windows runtime execution is currently unverified on live Windows hardware (type-checked only).

Both native providers support subresource `TextureView` creation and sampled/attachment views of mip levels and array layers, buffer/texture region copies across mips, layers, and 3D slices, depth-only pipelines with depth bias and comparison samplers, `BindingSlotMode.FlatByKind`, and `TEX_TRANSIENT` attachments with MSAA resolve. Metal additionally loads precompiled `.metallib` shader binaries through `compile_shader(.Metallib, ...)`.

`gpu_runtime.Native` selects Metal on Darwin and Vulkan 1.3 on Linux and Windows (wrap in an outer `provide { std.Unsafe }` because the shared bundle includes `VkSys`; use `provide { gpu_runtime.Metal }` directly on Darwin to avoid `std.Unsafe`).

## Native handles

- Metal accepts a `CAMetalLayer` with `Bgra8Unorm`, `Bgra8UnormSrgb`, `Rgba16Float` or `Rgb10A2Unorm`. Unsupported formats fail before the layer is changed.
- Vulkan accepts `.VulkanSurface` plus platform WSI handles: `.Wayland` and `.Xcb` create surfaces on Linux, and `.Win32` targets Windows. A `VkSurfaceKHR` must belong to the provider's `VkInstance`; successful creation transfers ownership of the surface to the provider. Null handles fail `.InvalidHandle` and platform-mismatched handles fail `.Unsupported`. The Linux swapchain test also creates a surface on that instance when `VK_EXT_headless_surface` is available.
- Linux Vulkan `OpaqueFd` imports use dedicated image allocations. Pass the original allocation size, memory type index and matching texture descriptor. A successful Vulkan memory import takes ownership of the FD. `DmaBuf` is unsupported.

## Reused `gpu` primitives

The provider builds on `gpu.Issuer`, `gpu.LeaseTracker`, `gpu.FrameRing`, `gpu.RowLayout`, `gpu.CacheKey`, and `gpu.CacheHeader` instead of duplicating handle issuance, deferred release, frame allocation, row pitch math, or cache framing.

## Dependency status

`gpu_runtime` is workspace-only, like `pkg/objc` and `pkg/jni`: it is not published or consumed as a standalone package, and packages inside this workspace depend on it by name (omit `source: .Blood`). Packages that pass raw handles through `std.Unsafe` or declare FFI symbols enable `allow_ffi: true`.

## Tests

- CPU tests (no GPU required): `blood test pkg/gpu_runtime/ --skip-tag gpu` covers cache framing, shader reflection, conformance fixtures, and capability mapping.
- Hardware tests: tagged `@tag("gpu")` and selected with `blood test --tag gpu pkg/gpu_runtime`. They skip when no usable GPU is present; set `BLOOD_REQUIRE_GPU=1` to make a missing GPU fail the run instead of skipping.
