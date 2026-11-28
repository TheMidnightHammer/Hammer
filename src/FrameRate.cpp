/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#include "../include/Hammer/Hammer.h"
#include <chrono>
#include <thread>

void Hammer::setFPSTarget(float nextFPSTarget) {
    FPSTarget = nextFPSTarget;
    if (nextFPSTarget > 0.0f) {
        frameTargetMS = 1000.0f / nextFPSTarget;
    } else {
        frameTargetMS = 0.0f;
    }
}

void Hammer::setFrameMSTarget(float nextFrameMSTarget) {
    frameTargetMS = nextFrameMSTarget;
    if (nextFrameMSTarget > 0.0f) {
        FPSTarget = 1000.0f / nextFrameMSTarget;
    } else {
        FPSTarget = 0.0f;
    }
}

void Hammer::sleepForTargetFrameRate() { // note this will fuck everything up when/if i add any multithreading
    if (frameTargetMS <= 0.0f) {
        if (FPSTarget > 0.0f) {
            frameTargetMS = 1000.0f / FPSTarget;
        } else {
            return;
        }
    }

    auto end = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    double remainingMs = static_cast<double>(frameTargetMS) - elapsedMs;

    if (remainingMs > 0.0) {
        std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(remainingMs));
    }
}

float Hammer::getFPSTarget() {
    return FPSTarget;
}

float Hammer::getFrameMSTarget() {
    return frameTargetMS;
}
