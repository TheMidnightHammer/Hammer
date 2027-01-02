# Hammer
Hammer is an open source engine using Vulkan as back-end.
It supports simple collision detection, model loading, there is an example of all features in the demo folder.

Want to chat with us?
https://discord.gg/TRSJ8WD7Xr

[Showoff.webm](https://github.com/user-attachments/assets/57e33734-ad55-43b6-a846-1eebc92e25d8)

# The goal of Hammer
The goal of Hammer is combining ease of use and the speed of Vulkan to make 2d/3d games as fast and fun as possible. With single-board computers like the Raspberry Pi 5, even old games like Doom 3 (dhewm3) will struggle, this is why I made a Vulkan engine with a very optimized rendering pipeline.

# The performance of Hammer

The #1 goal of Hammer is performance on low-end machines. It outperforms many other engines while remaining compatible with many machines.

# Cross-platform

Hammer supports all major Linux distros, windows (In testing) and Chromebook via an emulation layer.

# Upcoming features
1. Directional lights
2. More physics
3. Compute shaders
4. Multi-threading support (recording command buffers on different cores, Help needed)
5. Instancing
6. GFX via Compute Shaders

# What does Hammer support?

Native Vulkan support: with a very optimized rendering pipeline

SSBO (shader storage buffer object): enables you to send custom data to the GPU

Simple collision detection: simple but useful

Unlimited textures: many old engines had a hard limit of how many textures you could use, Hammer does not have any

Model loading (.obj and .gltf): makes it easier to load complex models

Blazing fast text rendering: using stb_truetype.h and creating a texture of the text

Shadow mapping: Rendering the scene (only depth buffer) by the lights perspective to create shadows

<img width="994" height="995" alt="image" src="https://github.com/user-attachments/assets/30da7427-947c-4b01-8d5d-66f5567c69d5" />
<img width="1228" height="966" alt="image" src="https://github.com/user-attachments/assets/7d6a529a-c3ba-4a30-881c-aeba3b27118b" />


# Docs

The official tutorial is at docs/

# Run demos

## Linux

1. Run the build.sh
`./build.sh`

2. The build will ask which demo you want to run, you can put the path to any demo in the demo folder.

3. Run the demo and give me a star.

For deeper explanations please see `docs/CompilingDemosLinux.md`

## Windows & macOS

We are currently looking for contributors to help establish build instructions for macOS. If you have successfully compiled Hammer on this platform, please consider submitting a Pull Request or opening an issue with your steps!

For windows, please check if the current build instructions work.

# Want to contribute?
We are looking for contributors! If you want to contribute to Hammer, go to the issues tab, pick an issue and create a fix for it. Or if you find a bug, please report it in the issue tab. If you have an idea for a new feature, you can create an issue with the label New feature or implement it and create a pull request. We are especially looking for help with:

1. Optimizing the Engine even more for low-end machines.
2. Extended physics/collision features.
3. Add documentation, to help people learn Hammer.
4. Add more demos to the demo/ folder.
5. Implement multi-command buffer recording on different cores
6. Sorting all meshes by: pipeline and texture, so the CPU does not waste cycles binding different resources.

# How to use?

The tutorial is being made right now and should be finished very soon. You can find it at https://github.com/MidnightHammer-code/Hammer/tree/main/docs.
