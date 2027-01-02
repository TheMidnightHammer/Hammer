# Hammer Engine — Comprehensive Code Review (included if anyone wants to fix some of these)

**Date:** December 19, 2026
**Scope:** Engine source files, public headers, demo source files, and GLSL shaders. Lib files (stb, tiny_obj_loader, imgui) are excluded.

---

## 1. 3d_lighting Demo (`demo/3d_lighting/test.cpp`)

### Summary
A well-structured demo that exercises the engine's lighting and shadow system. It sets up two lights (white + blue), a shadow-casting teapot model, a ground plane, and SSBOs for both light data and user-defined data.

### Strengths
- **Correct resource ordering**: Shadow pipeline is created before the main pipeline (which samples shadow maps).
- **SSBO usage is correct**: Light data is mirrored from the engine's `lights` vector into a user SSBO each frame — `lightSSBO->updateData()` is called in the loop.
- **Mesh flags are properly set**: `castShadow`/`receiveShadow` control per-mesh behavior.
- **Proper cleanup order**: `mainPipeline` is deleted before `shadowPipeline`, respecting the dependency.
- **Good demo architecture**: Teapot model, dirt texture, white texture, two lights with per-light projection tuning via `setLightTarget`/`setLightProjection`.

### Issues
- **Memory leak — mesh not in `Engine->meshes` via `addMeshRenderer`**: Meshes are pushed to `Engine->meshes` directly (`Engine->meshes.push_back(myMesh1)`), but this means they'll be double-deleted: the engine's cleanup loop deletes them, AND the test's manual cleanup block has no comment about it (the comment says "meshes are cleaned up inside Engine::cleanup()" but the code doesn't `delete myMesh1` manually, which is correct — however it relies on this undocumented behavior).
- **`userSSBO` is never updated or used**: It's created and never modified. The shader has a commented-out block for set 4, so it's dead code.
- **`sceneLights` struct uses fixed array of size 2**: The C++ struct `SceneLights { HammerLight lights[2]; }` hard-codes 2 lights. If the user adds a third light to the engine, it won't be sent to the GPU. The fragment shader also hard-codes `for (int i = 0; i < 2; ++i)`. This makes the "no fixed maximum light count" claim misleading — the demo does have a fixed count.
- **Camera front direction inconsistency**: `cameraFront = glm::normalize(glm::vec3(-0.3f, -0.4f, -1.0f))` — the camera is looking toward -Z while the Y component is negative (looking down). This works but is unusual.
- **No error handling for model/texture loads**: If `teapotFixed.obj` or textures fail to load, there's no check.

---

## 2. Engine API / Public Header (`include/Hammer/Hammer.h`)

### Strengths
- **Clean, documented public interface**: The `HammerInfo` struct has sensible defaults.
- **Good abstractions**: `HammerMesh`, `HammerTexture`, `HammerPipeline`, `HammerSSBO` are reasonable abstractions.
- **PrePass architecture**: The `HammerPrePass` abstract base class is a solid pattern for rendering before the main pass (used by shadow pipeline).
- **Descriptor set layout is well-documented** (lines 437-444 in the header) — clear about which set maps to what.
- **`Vertex` struct has proper `operator==` for the hash**.
- **`HammerLight` has correct 16-byte alignment** with padding.

### Issues
- **`Hammer` constructor is inline in the header**: The constructor body runs before `initVulkan()`/`initWindow()`, so most members are uninitialized. This means `stagingBuffer`, `device`, etc. are default-initialized to `VK_NULL_HANDLE` which relies on the struct being zero-initialized. Not great — a separate init pattern would be cleaner.
- **`class HammerAsyncLogger` is public**: It's marked `// do not use` but lives in the public header. This leaks an internal class into the public API.
- **`inline` free variables in `EngineCommon.h`**: `windowWidth` and `windowHeight` are `inline` global variables. This will cause ODR violations if multiple translation units include this header, even with `inline` in C++17+.
- **`UniformBufferObject` has redundant `model` matrix**: The UBO stores `model`, `view`, and `proj`, but the actual `updateUniformBuffer()` never sets `ubo.model` — it's always identity. Dead code in the UBO.
- **`maxTextures` is documented as "good for simple games" at 2048**: This feels arbitrary and undocumented. What does it control exactly?
- **`class HammerFont` has 95 hardcoded `Char` members**: Lines 214-319 in the header spell out every ASCII character as a member variable. This is 100+ lines of repetitive boilerplate. Better as a static `init()` or computed on construction.
- **`std::hash<Vertex>` specialization in `namespace std`**: While technically valid for user-defined types, specializing `std::hash` in `std::namespace` is fragile. It could also cause collisions with other headers.
- **No move constructors / copy elision**: `HammerPipeline`, `HammerMesh`, `HammerTexture` are all copy-disabled but no move constructors. All resources are passed via raw pointers.
- **`HammerInfo` defaults are magic numbers**: `windowWidth = 400`, `windowHeight = 340`, `maxTextures = 2048`, `renderDistance = 512.0f` — none are explained.
- **`stagingBufferSize = 1024*1024*16` (16 MB)** as default in `HammerInfo`: This is a lot for low-end, but reasonable. However, the staging buffer is shared across all mesh operations which could become a bottleneck.

---

## 3. Engine Source Files Review

### 3.1 `Engine.cpp`
- **Issues**: `meshes` vector is public (`std::vector<HammerMesh*> meshes`) — users can push directly, bypassing `addMeshRenderer()`. No const-correctness on many members.

### 3.2 `EngineInstance.cpp`
- **`appInfo.pApplicationName = "idk"`**: Unprofessional in public code.
- **API version `VK_API_VERSION_1_4`**: Requires Vulkan SDK 1.4+. This may not be available on all systems (Ubuntu 22.04 ships with 1.3). The build script checks for Vulkan dev packages but doesn't verify the version.
- **`isDeviceSuitable` returns true if ANY device is suitable**: It picks the first one without considering capabilities, just whether extensions are present. On a system with integrated + discrete GPU, this could pick the wrong one.

### 3.3 `EngineCommands.cpp`
- **Pipeline state tracking**: `currentlyBoundPipeline` tracking in `recordCommandBuffer` is a good optimization — avoids redundant `vkCmdBindPipeline`.
- **ImGui rendering is gated behind `useImGui` flag** — good.
- **`drawFrame()` uses `currentFrame` which is `uint32_t`**: No bounds check before incrementing past `MAX_FRAMES_IN_FLIGHT`. The modulo at the end handles it, but a race condition exists if `drawFrame()` is called from multiple threads.

### 3.4 `EngineSwapchain.cpp`
- **Recreate swap chain calls `vkDeviceWaitIdle` then rebuilds depth resources**: This is correct but heavy. For a resize event, you might not need to recreate the depth image.
- **`chooseSwapPresentMode` prefers `VK_PRESENT_MODE_MAILBOX_KHR`**: Good for tear-free + low latency.

### 3.5 `EngineDescriptors.cpp`
- **Descriptor pool budget is reasonable**: 100 max SSBOs + texture count + headroom.
- **`poolSizes[0]` UBO count = `MAX_FRAMES_IN_FLIGHT * 10`**: Over-allocating slightly, but the UBO is set-0 (global), so only `MAX_FRAMES_IN_FLIGHT` descriptor sets are actually allocated. The pool size comment says "10" but the `maxSets` accounts correctly.

### 3.6 `Pipeline.cpp`
- **`vkCreateGraphicsPipeline` with `VK_NULL_HANDLE` cache**: This is fine but means no pipeline caching across frames, which is a performance regression.
- **Push constant size = `sizeof(MeshPushConstants)`**: This is correct and matches the shader declaration.
- **The `bind()` method only binds pipeline, nothing else**: This is intentional — `bindAndDraw()` in Mesh handles all descriptor binding. Good separation.
- **TODO comment about wireframe** (line 94): Dead code left in.

### 3.7 `Mesh.cpp`
- **`syncVertexIndexBuffers()` has a significant issue** (lines 166-167): It contains a commented-out `vkDeviceWaitIdle` with the comment "but we need speed, a lot of speed". This means buffer recreation during frame rendering has undefined behavior — the GPU may still be reading the old buffer when it's destroyed.
- **Staging buffers created per-mesh in constructor** (lines 286-315): Each `HammerMesh` creates its own staging buffer, copies data, then destroys it. This is wasteful — the engine already has `stagingBuffer` and `stagingBuffer2` for this purpose.
- **Duplicate code between `createVertexBuffer` and `createIndexBuffer`**: ~40 lines each with almost identical logic. Should be factored into a helper.
- **`vkQueueWaitIdle` in `createVertexBuffer`**: Unnecessary synchronization. This stalls the GPU pipeline.

### 3.8 `Model.cpp`
- **Good OBJ loading with vertex deduplication**: Uses `std::unordered_map` to deduplicate vertices by position, color, texCoord, normal.
- **UV flip on Y**: `vertex.texCoord = { ..., 1.0f - ... }` — correct for OpenGL/Vulkan Y-flip.
- **Fallback normal**: `{0.0f, 1.0f, 0.0f}` when OBJ lacks normals — reasonable.

### 3.9 `Texture.cpp`
- **`HammerCustomTexture` vs `HammerTexture`**: Both exist but share ~90% duplicated code (sampler creation, descriptor allocation). The logic for `createTextureImage` is nearly identical except for the data source.
- **Comment "i think" / "i fucking hope"** (lines 159, 297): Unprofessional in public/engine code. Comments should be precise and professional.
- **`stbi_load` with `STBI_rgb_alpha`**: Good choice, handles RGB/RGBA automatically.

### 3.10 `SSBO.cpp`
- **`createStorageBuffer` throws if `data == nullptr`**: Correct behavior.
- **`updateData` resizes buffer if needed**: Good design.
- **Descriptor update is in-place when shrinking**: Only does a simple `vkMapMemory`/`memcpy` — correct.

### 3.11 `Camera.cpp`
- **`updateCameraDefault3D` vs `updateCameraDefaultGravety3D`**: Typo in method name (`Gravety` instead of `Gravity`).
- **Hard-coded float `3.14159265f`**: Should be `M_PI` or `glm::pi<float>()`.
- **`updateCameraDefaultGravety3D` only moves X/Z**: The Y gravity is handled by `cameraFallSpeed`. But `updateCameraDefault3D` moves freely in all 3 dimensions — inconsistent.
- **No arrow keys or jump support**: Basic but functional WASD + mouse look.

### 3.12 `ShadowPipeline.cpp`
- **Best-engineered file in the codebase**. Well-structured, proper error handling, RAII-style cleanup in destructor.
- **Per-frame shadow maps**: Creates `MAX_FRAMES_IN_FLIGHT` images per shadow map — correct for double-buffering.
- **Fallback shadow map**: 1x1 depth image at 1.0 so unused slots don't darken anything — clever.
- **Depth bias is configurable**: `shadowDepthBiasConstant` and `shadowDepthBiasSlope` are member variables.
- **`syncShadowMaps` calls `vkDeviceWaitIdle`**: This is a performance concern but necessary for safe dynamic resizing.
- **Vulkan depth range fix matrix**: `vulkanDepthFix` correctly converts from GLM's `[-1, 1]` to Vulkan's `[0, 1]` — this is a common pitfall that's handled correctly.

### 3.13 `FontHelper.cpp` / `FontTexture.cpp`
- **`stb_fontinfo* oldInfo = (stbtt_fontinfo*)malloc(fontSize * sizeof(...))`**: When `fontSize = 0`, this calls `malloc(0)` which is implementation-defined (returns NULL or a valid ptr to free). This is technically UB on some platforms.
- **Font atlas texture creation is clean**: Uses `stb_truetype` for rasterizing, then `HammerCustomTexture` for GPU upload.

### 3.14 `Utility.cpp`
- **`drawPassEnd()` calls `vkDeviceWaitIdle(device)`**: This is a **major performance issue**. Every frame's "end" wait-idles the GPU. Combined with the `sleepForTargetFrameRate()`, this likely limits FPS to 60 or lower. This function seems designed for a single-batch renderer but is used in a continuous render loop.
- **`updateFrameTimeStart()` calls `glfwPollEvents()`**: This is correct for the input loop position.

### 3.15 `Buffers.cpp`
- **`findMemoryType` is correct**: Iterates through memory types and finds one matching both the type filter and property flags.
- **`readFile` uses `std::ios::ate`**: Correct for getting file size before reading.
- **`createBuffer` / `copyBuffer` / `copyBufferToImage`**: Standard patterns, no issues.

### 3.16 `FrameRate.cpp`
- **Comment `// note this will fuck everything up when/if i add any multithreading`**: Unprofessional. More importantly, `std::this_thread::sleep_for` with `std::chrono::high_resolution_clock` (which is often CPU-monotonic on Linux) will produce inaccurate frame timing on systems with dynamic frequency scaling.

### 3.17 `Rect.cpp`
- **SAT collision detection is correct**: Properly tests all axes including cross products for 3D.
- **Degenerate axis check**: `if (lenSq < 1e-8f) continue;` — correct for floating-point safety.
- **Int and Float versions for everything**: Redundant but not wrong. `HammerRectCube` delegates to `HammerRectCubeF` for rotated cases.
- **`HammerRectSphereF::HammerRectCollideRotatedCubeF`**: Uses inverse rotation to transform sphere center into cube's local space — correct and efficient.

### 3.18 `Images.cpp`
- **`generateMipmaps`**: Properly handles the mipmap chain with transitions and blit commands. The loop from `i = 1` to `mipLevels` is correct.
- **`transitionImageLayout`**: Only supports two transitions (UNDEFINED→TRANSFER_DST and TRANSFER_DST→SHADER_READ_ONLY). This is sufficient for current usage.

### 3.19 `EngineImgui.cpp`
- **ImGui descriptor pool has large allocations**: 1000 per descriptor type — reasonable for a small game.
- **`init_info.Allocator = nullptr`**: Using default Vulkan allocator. Fine.

### 3.20 `AsyncLogger.cpp`
- **Thread-safe log queue**: Uses mutex + condition variable. Correct design.
- **`ProcessLogs` swaps queue and processes locally**: Good pattern to minimize lock hold time.

---

## 4. Shader Review

### 4.1 Lighting Demo Shaders (`3d_lighting/`)

#### `vert.vert`
- Good **Clean GLSL 450**: Proper layout locations, push constants match C++ struct.
- Good **World-space normal computation**: `mat3(push.modelMatrix) * inNormal` — correct for uniform scale (comment notes non-uniform scaling caveat).
- Good **`fragReceiveShadow` as `flat out int`**: Correct usage, no interpolation across primitives.
- Problematic **`fragWorldPos` is not computed in the standard pipeline** — only in the lighting demo. The base shader would need this added.

#### `frag.frag`
- Good **`MAX_SHADOW_MAPS = 8`** matches C++ `HAMMER_MAX_SHADOW_MAPS`.
- Good **`sampleShadowMap` if-ladder**: Correct workaround for non-constant-array indexing of samplers.
- Good **3x3 PCF**: Good for soft shadows without heavy cost.
- Good **Slope-scaled bias**: `max(0.004 * (1.0 - ndotl), 0.0015)` — adaptive bias based on surface angle.
- Good **Proper shadow integration**: Shadows only affect diffuse, ambient is always full intensity.
- Problematic **Hard-coded light count in `for (int i = 0; i < 2; ++i)`**: Should be a `#define` or uniform to match C++.
- Problematic **No specular or PBR**: Simple diffuse + ambient only. The `lightColor` has an `alpha` that acts as intensity (unusual — normally light color is RGB with separate intensity).

#### `shadow.vert`
- Good **Depth-only vertex shader**: Simple, correct. `lightSpaceModel * vec4(inPosition, 1.0)`.

#### `shadow.frag`
- Good **Empty main body**: Depth-only pass, no color output needed.

### 4.2 Non-lighting Shaders (`3d_world/vert.vert`, `frag.frag`)
- Good **Basic but correct**: Passes position, color, texCoord through to fragment shader.
- Problematic **No normal or world-space position output**: Can't do lighting with these shaders without modification. The `3d_colliders` and `2d3dtext` demos use these same files, which limits what they can demonstrate.
- Problematic **`set = 0` vs `binding = 0`**: The `3d_world/frag.frag` uses `layout(set = 0, binding = 0)` but `3d_world/vert.vert` uses `layout(binding = 0)` without a set. This is because the non-lighting demos use a different pipeline layout. This inconsistency could confuse users.

---

## 5. CMakeLists.txt Review

### `demo/3d_lighting/CMakeLists.txt`
- Good **`add_executable` with all source files listed**: Each demo compiles the full engine inline, so each binary is self-contained.
- Good **`target_compile_definitions` with `GLM_ENABLE_EXPERIMENTAL`**: Required for some GLM features.
- Good **Platform-specific linking**: Windows static libs for MinGW, Linux pthread+dl.
- Problematic **`project(voxel_Engine VERSION 2.0)`**: The name `voxel_Engine` is misleading — this is not a voxel engine. It's a general-purpose Vulkan engine. This naming inconsistency appears across all demos.
- Problematic **No shader compilation step**: The `.spv` files are pre-compiled. There's no `compile_Shaders` integration in the CMakeLists. Users must pre-compile shaders manually.

---

## 6. Demo Code Quality Assessment

| Demo | Quality | Notes |
|---|---|---|
| `3d_lighting` | **7/10** | Most complete demo, exercises shadows + SSBO, but has dead code and hard-coded light count |
| `3d_world` | **6/10** | Generates 1000 cubes, basic rendering, correct structure |
| `3d_model_obj` | **6/10** | Simple OBJ loading demo, clean but minimal |
| `3d_model_gltf` | **6/10** | Same demo loading a .glb/.gltf model (`HammerModelFormat::GLTF`), clean but minimal |
| `3d_colliders` | **6/10** | Demonstrates gravity + collision, correct usage of `HammerRectCubeF` |
| `3d_world_moveMesh` | **6/10** | Shows animated mesh transforms, correct usage |
| `2d_world` | **5/10** | Shows ImGui integration, correct |
| `2d_colliders` | **7/10** | Demonstrates 2D collision with controls + ImGui output |
| `2d_world_draw` | **5/10** | Shows `draw` toggle, minimal |
| `2d3dtext` | **6/10** | Demonstrates font system, correct usage |

---

## 7. Overall Ratings

### Engine Structure: 6/10

**Strengths:**
- Clean Vulkan abstraction with reasonable naming conventions.
- Good pre-pass architecture for shadow rendering.
- Proper staging buffer pipeline (host-visible → device-local).
- Mipmap generation works correctly.
- SSBO system is flexible and well-integrated.

**Weaknesses:**
- No memory management abstractions (raw `new`/`delete` everywhere).
- No pipeline or descriptor caching.
- `vkDeviceWaitIdle` in `drawPassEnd()` kills performance.
- Per-mesh staging buffer allocation is wasteful.
- `vkQueueWaitIdle` in buffer creation stalls the GPU.
- Large codebase in a single header file (`Hammer.h` — 974 lines).

### Engine Usage/API: 6/10

**Strengths:**
- Simple, straightforward API.
- Good documentation in `Hammer.h` comments.
- Consistent naming across all engine classes.
- PrePass architecture allows extension.

**Weaknesses:**
- Public `std::vector<HammerMesh*> meshes` allows bypassing API methods.
- No factory methods for mesh creation (user must construct `Vertex` structs manually).
- `drawPassEnd()` calling `vkDeviceWaitIdle` makes the API misleading — users won't expect it to block.
- `HammerFont` doesn't have a proper constructor; font loading is manual.
- `createBuffer`, `copyBuffer`, etc. are exposed as public methods — they're implementation details.

### Engine Shaders: 7/10

**Strengths:**
- Correct Vulkan coordinate system handling (Y-flip, depth range).
- Proper shadow sampling with PCF.
- Good layout bindings matching the C++ descriptor sets.
- Shadow depth fix matrix is correct.

**Weaknesses:**
- Hard-coded light counts in shaders (both C++ and GLSL).
- No specular/PBR — only basic Phong-like lighting.
- Non-lighting shaders don't output normals or world-space position.
- The `3d_world` and `3d_lighting` shaders have different vertex output layouts, meaning they're not interchangeable.
- No `#version` consistency check tooling — different demos use `.frag`/`.vert` extensions inconsistently.

### 3d_lighting Demo: 7/10

**Strengths:**
- Comprehensive: exercises lights, shadows, model loading, textures.
- Proper resource management and cleanup order.
- Correct SSBO usage pattern.
- Per-light shadow configuration via `setLightTarget`/`setLightProjection`.

**Weaknesses:**
- Dead code: `userSSBO` is created but never used.
- Hard-coded light count of 2 in both C++ struct and GLSL.
- Camera initialization is non-standard.
- Model loading has no error handling.

---

## 8. Critical Issues Found

| Severity | Issue | Files |
|---|---|---|
| **HIGH** | `drawPassEnd()` calls `vkDeviceWaitIdle(device)` — blocks GPU every frame | `Utility.cpp:45` |
| **HIGH** | `syncVertexIndexBuffers()` recreates buffers during frame rendering without synchronization | `Mesh.cpp:162-176` |
| **HIGH** | `vkQueueWaitIdle` in mesh buffer creation stalls GPU pipeline | `Mesh.cpp:312` |
| **MEDIUM** | `appInfo.pApplicationName = "idk"` — unprofessional | `EngineInstance.cpp:42` |
| **MEDIUM** | Unprofessional comments (`fucking hope`, `yikks`, `fuck everything`) | `Texture.cpp:297`, `Utility.cpp:34`, `FrameRate.cpp:29` |
| **MEDIUM** | Vulkan 1.4 API requires SDK 1.4+ — may not be available | `EngineInstance.cpp:43` |
| **MEDIUM** | `HammerCustomTexture` and `HammerTexture` share ~90% duplicated code | `Texture.cpp` |
| **LOW** | `voxel_Engine` project name is misleading | `CMakeLists.txt:7` |
| **LOW** | `fontBuffer` memory management in `FontTexture.cpp` | `FontTexture.cpp:30-36` |
| **LOW** | `#define MAX_SHADOW_MAPS 8` in shader should come from C++ via include or compile definition | `frag.frag:10` |

---

## 9. Recommendations

1. **Remove `vkDeviceWaitIdle` from `drawPassEnd()`** — this is the single biggest performance issue. The engine's `drawFrame()` already synchronates via fences.
2. **Remove `vkQueueWaitIdle` from `createVertexBuffer`** — the staging→device copy is synchronous; this is redundant and stalls the GPU pipeline.
3. **Share staging buffers** — all mesh buffer uploads should use the engine's `stagingBuffer`/`stagingBuffer2`, not per-mesh staging buffers.
4. **Add pipeline caching** — `vkCreatePipeline` with a `VkPipelineCache` avoids recompiling pipelines on restart.
5. **Fix unprofessional comments** — clean up informal language in engine code.
6. **Make the shader's light count configurable** — use a `#define` or compile-time definition matching the C++ `SceneLights` array size.
7. **Consider splitting `Hammer.h`** — 974 lines is unwieldy; split into `HammerEngine.h`, `HammerTypes.h`, `HammerMesh.h`, etc.
8. **Use `std::unique_ptr` instead of raw `new`/`delete`** — all demos use raw pointers with manual deletion, which is error-prone.

---

**Overall: 6/10** — This is a functional Vulkan-based game engine with a reasonable architecture. The shadow system is the highlight and is well-implemented. The main areas for improvement are performance (removing unnecessary GPU synchronizations), code organization (reducing duplication), and polish (removing informal comments, adding pipeline caching).
