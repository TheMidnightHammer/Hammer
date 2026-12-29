# API notes for developers

This file collects practical limitations, ownership rules, and integration notes for the Hammer engine. It is intentionally focused on behavior that is easy to miss from the header alone. Before developing anything with Hammer reading this documentation is recommended.

## Lifecycle / ownership

- `Hammer` owns meshes that are registered through `addMeshRenderer(...)`. `removeMeshRenderer(index)` deletes the removed mesh, and `Hammer::cleanup()` deletes every mesh still in `Hammer::meshes`.
  - Because of this, do not manually `delete` a mesh that has been added to the renderer, and do not keep using a mesh pointer after removal/cleanup unless you have removed it from renderer ownership yourself.
- Pipelines, textures, custom textures, fonts, SSBOs, and shadow pipelines are owned by the caller. Destroy them before `Hammer::cleanup()` tears down Vulkan resources they depend on.
- `HammerRasterShadowPipeline` registers itself as a pre-pass on the `Hammer` instance and unregisters in its destructor. Destroy shadow pipelines before `Hammer::cleanup()`.

## Rendering model

- The engine uses a single main render pass with one color attachment and one depth attachment.
- Frame rendering is `drawFrame()`:
  1. wait/acquire swapchain image,
  2. update the global UBO (camera/projection),
  3. record pre-pass hooks,
  4. record the main render pass drawing all meshes in `meshes`,
  5. submit/present.
- `HammerPrePass` is the generic hook point for work that must run before the main pass (shadow maps are the current built-in use).
- `Hammer::meshes` is public and is also the draw list. The renderer iterates it in order every frame.

## Descriptor / pipeline layout

### Descriptor set table

| Set | Binding | Type | C++ side | Shader side | Status |
|-----|---------|------|----------|-------------|--------|
| 0 | 0 | UBO | `getGlobalSetLayout()` | `layout(set=0, binding=0) uniform UniformBufferObject` | Used |
| 1 | 0 | `sampler2D` | `getTextureSetLayout()` | `layout(set=1, binding=0) uniform sampler2D texSampler` | Used |
| 2 | 0 | SSBO | `ssboLayout` | `layout(set=2, binding=0) readonly buffer LightBuffer` | Used |
| 3 | 0 | SSBO | `ssboLayout` | `layout(set=3, binding=0) readonly buffer UserBuffer` | Optional (commented out in `frag.frag`) |
| 4 | 0..N-1 | `sampler2D` | `pShadowPipeline->getSetLayout()` | `layout(set=4, binding=0..63) uniform sampler2D shadowMap*` | Used (when shadow pipeline attached) |
| 4 | N | SSBO | — | `layout(set=4, binding=N) readonly buffer ShadowLightSpaceBuffer` | Used (when shadow pipeline attached) |

- N = `HAMMER_MAX_SHADOW_MAPS` = **64** (defined in `Hammer.h`).
- The same SSBO descriptor-set layout (`getSSBOSetLayout()`) is reused for sets 2 and 3.
- Descriptor pool sizes are fixed at creation time (`createDescriptorPool()`), based partly on `maxTextures` and partly on internal constants. Creating many textures/SSBOs beyond those budgets can fail descriptor allocation.

### HammerPipeline constructor parameters

Both of the following must be passed explicitly — **no default `nullptr`**:

| Parameter | Description | Required if shader uses |
|-----------|-------------|------------------------|
| `targetSSBO` | Set 3: generic user SSBO | Set 3 bindings (`UserBuffer`) |
| `targetShadowPipeline` | Set 4: shadow maps + light-space matrices; also provides the set 2 light-data SSBO | Set 4 bindings (`shadowMap*`, `shadowLights`) or set 2 light data (`LightBuffer`) |

If your fragment shader declares `set = 4` bindings, you **must** pass a non-null `targetShadowPipeline`. Omitting it produces a pipeline layout that lacks set 4, which violates [VUID-VkGraphicsPipelineCreateInfo-layout-07988](https://docs.vulkan.org/spec/latest/chapters/pipelines.html#VUID-VkGraphicsPipelineCreateInfo-layout-07988) and triggers a validation-layer error followed by a segfault at draw time. Likewise, set 2 light data comes from `targetShadowPipeline`, so shaders reading `LightBuffer` at set 2 also require a non-null `targetShadowPipeline`.

## Shadows / lighting

- Each `HammerRasterShadowPipeline` owns its own `lights` list and supports up to `HAMMER_MAX_SHADOW_MAPS` shadowed lights (**64** by default) **per pipeline instance**, not per `Hammer` engine. `HAMMER_MAX_SHADOW_MAPS` is defined in `Hammer.h` and **must** match shader-side `MAX_SHADOW_MAPS` (in `frag.frag`).
- Add lights with `shadowPipeline->addLight(...)` (not on `Hammer`, which no longer stores lights). `removeLight`, `getLight`, and `lights` are also members of `HammerRasterShadowPipeline`.
- A `HammerRasterShadowPipeline` instance owns one shadow map per light in its own `lights` vector, plus a light SSBO that mirrors `lights`. Creating multiple `HammerRasterShadowPipeline` instances gives each its own `HAMMER_MAX_SHADOW_MAPS` budget.
- A `HammerPipeline` samples one shadow pipeline (passed as `targetShadowPipeline`) for both its shadow maps (set 4) and its light SSBO (set 2), so `lightBuffer.lights[i]` corresponds to shadow map `i` and `shadowLights.lightSpace[i]`. Pass the same `HammerRasterShadowPipeline*` to every `HammerPipeline` that should use that group of lights and shadows.
- Shadow maps are rendered as a depth-only pre-pass. When shadows are disabled (`setEnabled(false)`), the pass still clears shadow maps to depth 1.0 so stale shadows are not sampled.
- Unused shadow-map slots are bound to a 1x1 fallback depth texture cleared to 1.0 ("lit"/no shadow).

## Buffers / mesh updates

- `HammerMesh` stores CPU-side `vertexData` and `indexData` and uploads them to Vulkan buffers.
- `syncVertexIndexBuffers()` recreates GPU buffers when the new vertex/index element count is greater than or equal to the previous count (the code treats the stored counts as capacity). This means equal-size updates currently take the recreate path and can cause performance spikes.
- `syncVertexIndexBuffers()` uses `Hammer`'s shared staging buffers (`stagingBuffer` / `stagingBuffer2`). The mesh update path assumes the update fits within the configured staging buffer size; oversized dynamic updates can fail or overflow the staging path. Configure staging size with `HammerInfo::stagingBufferSize` / `setMaxBufferSize(...)` as needed.
- `setMaxBufferSize(...)` recreates staging buffers and then resyncs existing meshes.

## Textures / fonts

- `HammerTexture` loads an image from disk via `stb_image`, generates mipmaps, and creates a descriptor set for shader sampling.
- `HammerCustomTexture` creates a texture from an in-memory 8-bit bitmap (expanded to RGBA) and is used by the font atlas/text helpers.
- `HammerFont` loads a TTF file with `stb_truetype` and builds bitmap atlases/textures. Font rendering is bitmap/atlas based (not a full text layout/shaping system).
- `Hammer::CreateTextQuad(..., HammerCustomTexture*, ...)` currently bridges the custom-texture type to the mesh texture pointer via a cast; this is a fragile implementation detail and should be treated carefully when refactoring texture types.

## Swapchain / window / camera

- The engine recreates the swapchain on `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` (and framebuffer resize). During recreation it waits for device idle and rebuilds swapchain-dependent resources.
- `Hammer` exposes simple built-in camera helpers (`updateCameraDefault3D`, `updateCameraDefault2D`, gravity variant). They are convenience utilities, not a full camera/controller system.
- Mouse capture is toggled by `P` (capture) and `ESC` (release) in the default 3D camera helpers.

## Known limitations / rough edges

- Validation layers are compile-time only (`ENABLE_VULKAN_VALIDATION_LAYERS`).
- The engine currently uses a single graphics queue and waits idle in several upload/utility paths (`vkQueueWaitIdle` / `vkDeviceWaitIdle`), which simplifies synchronization but can stall.
- `Hammer::InitImgui()` hardcodes ImGui Vulkan init image counts to 2; this assumes swapchain image counts compatible with that setup.
- `HammerSSBO`/texture classes allocate descriptor sets but do not explicitly free them; the descriptor pool is created with `FREE_DESCRIPTOR_SET_BIT`, but explicit freeing is not currently implemented.
- `HammerInfo::isFullscreen` is present in the config struct, but the current constructor/window-init path does not wire it into `Hammer::isFullscreen` (window mode behavior should be verified when using fullscreen).
- Error handling is mostly exception-based (`std::runtime_error`) and some paths log warnings to `std::cerr`.
- The API is Vulkan-specific and exposes several Vulkan handles/types directly; it is not an abstraction layer intended to hide Vulkan.
