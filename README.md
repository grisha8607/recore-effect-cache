# RECORE 1.0 — Exact GPU Effect Cache

**Experimental graphics research by Grigor Apinyan.** This project explores reducing GPU work without lowering render resolution or changing the final image. It is not a finished game optimizer.

## Technique

The Direct3D 11 compute-shader demo renders a deterministic world-space shadow field at 1024 × 1024 and composes a 1920 × 1080 frame. Instead of recalculating the entire shadow field for each frame, the prototype tracks affected tiles, invalidates the previous and current conservative footprints when an occluder moves, and recomputes the whole field if the global light changes. The output is compared pixel-for-pixel against the full-reference calculation.

The reusable `dirty_tiles.h` module calculates disjoint dirty regions. The effect code is in `effect_cache.cpp`. Shadow caching is an established rendering technique; this is an independent experimental implementation of conservative tile invalidation.

## Measured result on Intel Iris Xe

| Test | Reference GPU time | Cached GPU time | Reduction | Differences |
|---|---:|---:|---:|---:|
| 16 frames | 0.885 ms | 0.282 ms | 68.1% | 0 |
| 96 frames, stress sequence | 0.922 ms | 0.363 ms | 60.6% | 0 |

The stress sequence includes camera motion, occluder movement and global light changes; 299,728,896 integer map/frame pixel values were compared, including 95 valid steady-state timestamp pairs. These are measurements of **this test workload**, not game FPS or memory-use improvements. First-frame initialization is excluded from the steady-state means.

Raw timestamp results: [16-frame test](benchmarks/benchmark-tiled.txt), [96-frame stress test](benchmarks/benchmark-stress.txt).

## Build and run

Requirements: Windows x64, Visual Studio 2022 Build Tools (Desktop development with C++), Windows SDK, a Direct3D 11-capable GPU. No third-party runtime libraries or game files are required.

Open an x64 Native Tools Command Prompt, then run:

```bat
Build.cmd
RECORE-EffectCache.exe --stress
```

The program exits nonzero if any reference and cached output differs or no valid timing samples are obtained. Timings vary with hardware, drivers and workload.

## Limits

- The shadow field and scene are a deliberately bounded, deterministic benchmark, not an actual game's renderer.
- Cache correctness depends on complete dependency information and conservative invalidation; unknown inputs must be recomputed.
- Invalidation can eliminate the benefit when the scene or lighting changes broadly.
- This repository does not claim integration into commercial games, reduced game hardware requirements, or universal acceleration.

Technical references: [Microsoft D3D11 timestamp queries](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ne-d3d11-d3d11_query), [Unreal Engine shadow caching](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine).

