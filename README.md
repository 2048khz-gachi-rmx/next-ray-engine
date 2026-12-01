# neXt-Ray: the load time work in this fork

This fork is [neXt-Ray](https://github.com/Ozicom23/next-ray-engine) with one focus: how long a level load takes.
Same game, same mod list, same saves, no visual change. Everything below is measured on one GAMMA 0.9.5 install
(Mod Organizer, ~800 mods), release build, shader cache warm, same save, same two actions:

| | before | after |
| --- | --- | --- |
| Start the game, load the save (Red Forest) | 7.11 s | **4.89 s** |
| Fast travel, Red Forest → Army Warehouses | 7.13 s | **4.76 s** |

"Before" is upstream neXt-Ray with only the tracing commits on top, built and run the same way. Run-to-run spread on
this machine is 5-10 %, so treat the totals as ±0.3 s and the per-item numbers below as the real evidence.

## Functional changes

| Change | What it does | Effect |
| --- | --- | --- |
| [ca520e97](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/ca520e973e7f2c2a0095b883943622b47f2d819b) | A load's models are decoded on worker threads; the main thread takes a still-queued model over instead of waiting for it | Travel: spawn frames 591 → 283 ms, main-thread decodes 499 → 138 |
| [7fd516bf](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/7fd516bf81d941f6987f1569f9df53789420b6db) | Shared memory blocks (animation keys, skeleton vertex streams) are found in a hash instead of a binary search over a sorted vector, and a new block is copied outside the lock | Initial load: motion parsing 810 → 117 ms. |
| [b190e386](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/b190e3861c32f6c6f656d3c649c6d658b9a21042) | An ini section indexes its own lines instead of binary searching them on every read | A save load's ~1.35 M ini reads: from a binary search plus string compares to one hash probe. I lost the measurement 💀 |
| [c869c7e9](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/c869c7e99cba10cba0f2b87d38f3ed37c327be13) | The prefetch stops walking the process heap twice just to log its memory use | Game start: −229 ms |
| [c7458635](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/c74586354fd88cab93b34e62b9fe380e5c4258e6) | A line's file name is built once per file instead of per line, and the parser reuses one section buffer | Initial: −117 ms. Travel: −26 ms |
| [85bfbc29](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/85bfbc2967d62e381f8076cbf35b31fe4a342125) | `ini_sys:sections_into` and `lines_into`: scripts read sections and lines straight into a buffer they own | New API. A 22,142-section scan costs ~30 ms instead of ~220 ms of per-section calls |
| [352a7c3a](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/352a7c3a282768fd9b25aa445121dfa0bcf5a73d), [58e88763](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/58e88763da475125752b2e3f5cc36a0c4c404201), [3ca7ce87](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/3ca7ce878d02fa06e5a5cdb84c3d10478f2ef68a), [0468f432](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/0468f43277134e63901aa6d93738e2516f4cf287) | `nextray_ini`: the ini as memory for Lua - records of pointers and lengths, no luabind call or intern per value | New API. `aol_anim_transitions`' walk of 457,276 lines: 151 → 30 ms |
| [7b7fdc51](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/7b7fdc51f2fb92e5a147a0268cc75affc034285d) and its follow-ups [fd02379a](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/fd02379a7a749b90f5ca45f420c96e4f15d02b75), [de5e03d5](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/de5e03d5b00c9094b6c12e34924aec6112654c38), [463b8a1c](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/463b8a1c6b8118581054955208f660de520d752f), [75abd3b5](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/75abd3b563d4b577471a1ddf211bb9ac11792055) | `alife_object` answers from the server object registry that GAMMA's callbacks already keep | A 65,534-id scan: 13.1 → 1.0-1.5 ms, per call |
| [4cf4564e](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/4cf4564e72de4ff89b1428c6b7b8cf8566c3dc10) | The wrapped ini readers go straight to the engine's call - the cache they check cannot hold anything | Per read: three `type()` checks and a cache lookup removed. Didn't measure |
| [e5e48f4a](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/e5e48f4a307af78330e169f1cc2cf5d5ca6133f5) | A folder listed less than ten seconds ago is reused instead of walked again through the VFS | Rescans: 141 → 64-96 ms per load |
| [61e59175](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/61e59175dc8d5ba2650eb0b27a019fc96774227a) | Patrol paths are inserted into their sorted registry in one call instead of 16,026 single inserts | Every load: 117.9 → 20-26 ms |
| [602a93dd](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/602a93dddb253f0f158f7c6ee151080cd7793312) | The teardown no longer collects all Lua garbage when a level change is already queued | Teardown: −80 ms |
| [e7c85846](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/e7c858468017533551b03803fd180931b5dba6da) | A load's known heavy models start at `LoadBegin`, and the spawn batch queues ahead of the level's prefetch list | First load: 994 → 183 ms of waits. Later loads start with them ready |
| [f340f76c](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/f340f76c75a18f5920e7c66d4531ea837625d53a) | The duplicate-object-id check only runs in debug builds | Two registry finds per object skipped (41k per save load) |
| [709b6d7b](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/709b6d7b94b0ac38cb02af5052b5d50d1e454f29) | Decoded motion sets survive a device reset instead of being re-parsed | Only after a device reset: one OMF parse (~0.7 s) saved |
| [748d4737](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/748d4737f4df7100573d3cdf4a8caf7229c301b4) | The level's prefetch list is decoded by the workers instead of one model at a time at game start | Game start: 127 ms overlapped |
| [9da703ee](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/9da703eee41f3e93ae6ff6c552140db745f4e43c) | `_g` points at the global table, so `_g.script` is not loaded a second time on every level load | Every load: −125 ms of scripts |
| [ff8e2314](https://github.com/2048khz-gachi-rmx/next-ray-engine/commit/ff8e2314e5a004a11c1d7f14fc2f50ea42c67bed) | `reserve(size - 1)` on an empty file listing no longer wraps to `SIZE_MAX` | drive-by fix, really... |

Two of the items are on the mod side: the ini readers and the detours that use `nextray_ini` live in
[gamma-patches](https://github.com/2048khz-gachi-rmx/gamma-patches), a Mod Organizer mod that has to sit at the bottom
of the left pane.

## Settings and files

- `models_decode_threads <1..8>`: decode workers, default 4.
- `spawn_prefetch_on_load 0|1`: turn the load's model pre-pass off, to compare.
- `appdata\nextray_heavy_models.txt`: the models the load starts early, learned from earlier loads (name and the
  microseconds it took). Delete it to start learning again; the first load after that pays ~1 s for one stalker model.
- `appdata\nextray_trace_load`: create this file to get `logs\load_trace_<n>.json` per load, a Chrome trace of the
  whole load including the worker threads.
- `[CPU passes]` in the log prints the aggregated per-scope totals for the load, with call counts.

---

<p align="center"><img src="docs/splash.png" width="500" alt="neXt-Ray x64 / DX12"></p>

<p align="center"><a href="https://ko-fi.com/ozicom23"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a></p>

# neXt-Ray Engine

neXt-Ray is a new engine for S.T.A.L.K.E.R. Anomaly and [G.A.M.M.A.](https://github.com/Grokitach/Stalker_GAMMA)
It replaces the game's exes and leaves your modlist as it is. You get more fps, fewer stutters, faster loading and
lower memory use.

It is built on [Modded Exes](https://github.com/themrdemonized/xray-monolith) by themrdemonized, the engine GAMMA
ships with, so everything Modded Exes has is still here. The fork point is Modded Exes MT-TEST 2026.5.15, the engine
of GAMMA 0.9.5 (branch `all-in-one-vs2022-wpo-mt`, commit
[`3d4dcca5`](https://github.com/themrdemonized/xray-monolith/commit/3d4dcca52f842c797099da3e6206e53dab7e7d79)).

## Compatibility

- **Mods** (scripts, configs, textures, shaders): anything that works with GAMMA should work with neXt-Ray, since it
  is the same game with a different engine.
- **Mods that ship their own exes** (for example xrRazom co-op): these won't work. They need their own engine, and
  installing them would replace neXt-Ray.

## Install

neXt-Ray needs GAMMA 0.9.5 as the GAMMA launcher installs it. On the Steam Deck, follow the
[Steam Deck guide](docs/steam-deck/README.md) instead (GAMMA and neXt-Ray from scratch).

1. Download the latest zip from [Releases](../../releases).
2. Move two things out of your `Anomaly` folder into a backup folder outside it: `bin\AnomalyDX11AVX.exe` and the
   `gamedata` folder. GAMMA keeps its engine's scripts and shaders loose in `gamedata`, and loose files override
   neXt-Ray's.
3. Extract the zip into your `Anomaly` folder. It adds `bin\AnomalyDX11AVX.exe`, `bin\AnomalyDX12AVX.exe`, the DLSS
   and XeSS DLLs and the engine's gamedata (`db\mods\00_modded_exes_gamedata.db0`).
4. Add the DX12 exe to Mod Organizer: the executables list (the gears icon) > Add > Title `Anomaly (DX12-AVX)`,
   Binary `Anomaly\bin\AnomalyDX12AVX.exe`.
5. Start `Anomaly (DX12-AVX)` from Mod Organizer. DX11 is `Anomaly (DX11-AVX)`, as before.

Your saves, settings and modlist stay as they are. Only AVX exes are included.

**After a GAMMA update:** it can put GAMMA's own engine and its `gamedata` folder back and remove the DX12 entry from
Mod Organizer. Delete the new `gamedata` folder and do steps 3 and 4 again.

**Uninstall:** delete `bin\AnomalyDX12AVX.exe` and `db\mods\00_modded_exes_gamedata.db0`, then put the backed-up
exe and `gamedata` folder back.

neXt-Ray is not part of GAMMA: please don't report its problems to GAMMA's support, open an issue here instead.

## Features

### DirectX 12
<!-- screenshot -->
A new DX12 renderer with HDR. It is the main renderer: new features are made for it first. DX11 is still included
for older PCs and gets some of the updates, but not all of them (no frame generation or XeSS, for example).

### Upscaling
<!-- screenshot -->
NVIDIA DLSS 4, AMD FSR 3.1 and Intel XeSS.

**DLSS on Linux (Proton):** add `PROTON_ENABLE_NVAPI=1` to the game's Steam launch options
(`PROTON_ENABLE_NVAPI=1 %command%`). Without it DLSS option isn't offered in game.

### Frame generation
<!-- screenshot -->
FSR and XeSS frame generation.

### Texture streaming
<!-- screenshot -->
Textures load when they are needed instead of all at once. At full texture quality the game uses about 2.5x less
video memory; how much depends on the location (9.89 GB against 3.63 GB in the comparison below).

### General optimization
<p align="center"><img src="docs/img/engine_comparison.png" width="900" alt="The same place on GAMMA's engine and on neXt-Ray, with the performance overlay of each"></p>

The same place with the same settings (1728x1080, no upscaler, no frame generation) on GAMMA's engine and on
neXt-Ray's DX12 renderer:

| | GAMMA engine | neXt-Ray | |
|---|---|---|---|
| FPS | 93 | 114 | +23% |
| 1% low FPS | 50 | 63 | +26% |
| CPU time per frame | 9.74 ms | 6.74 ms | -31% |
| Draw calls | 4904 | 2431 | -50% |
| Triangles | 3.51 M | 2.31 M | -34% |
| VRAM | 9.89 GB | 3.63 GB | -63% |

For the same picture neXt-Ray needs half the draw calls (hidden objects are skipped), a third less CPU time per
frame and about a third of the video memory.

GPU occlusion culling, tree batching, cached shadows, multithreaded culling, background Lua garbage collection, a
faster LuaJIT and A-Life work spread over several frames. The heaviest scripts and shaders of GAMMA's mods run
cheaper versions, without touching the mods' files. The image stays the same.

### Faster game startup, level transitions (fade to black) and loading
<p align="center"><a href="docs/img/transition_comparison.mp4"><img src="docs/img/transition_comparison.gif" width="720" alt="The same level transition on GAMMA's engine (28.7 s) and on neXt-Ray (12.8 s)"></a></p>

Up to ~2.5x faster loading on level transitions, with no loading screen. Above: the same transition on GAMMA's
engine (28.7 s) and on neXt-Ray (12.8 s), from the fade to black to the new level on screen.

Starting the game is about 2x faster too: from launch to a loaded save takes ~150 s on GAMMA's engine and ~76 s on
neXt-Ray on the same machine (launch to the main menu 107 s against 56 s, loading the save 42 s against 20 s).

### Performance overlay
<p align="center"><img src="docs/img/performance_overlay.png" width="720" alt="The detailed performance overlay on a Steam Deck: FPS, frame times, CPU, GPU and memory on the left with the GPU passes below, the Lua time of each mod and script loading times on the right"></p>

A built-in overlay with FPS, frame times, CPU and GPU time and video memory (`perf_overlay compact`, `graph` or
`detailed` in the console). `perf_overlay_mods` adds the Lua time of each mod per frame and how long each took to load.

### Steam Deck preset
<p align="center"><a href="https://www.youtube.com/watch?v=iWOeuRe3ifY"><img src="docs/img/steam_deck_video.jpg" width="720" alt="Video: STALKER GAMMA with neXt-Ray on a Steam Deck (opens on YouTube)"></a></p>

<p align="center"><sub>Actual performance and quality are higher: Steam's recording takes a hit on both.</sub></p>

One switch for the Steam Deck (Options > Video > Advanced) that lowers the settings whose loss is hard to see on its
800p screen: smaller shadow maps, ambient occlusion and reflections at half resolution, fewer shadow and indirect
light samples, 8x anisotropic filtering. Turning it off puts your previous values back.

### Gamepad (in progress)
Every button can be rebound in Options > Modded Exes > Controls > Gamepad.

<p align="center"><img src="docs/img/gamepad_wheel.png" width="720" alt="The radial wheel in game: weapon and device slots around the ring, mod actions on the buttons listed beside it"></p>

<p align="center"><img src="docs/img/gamepad_controls.png" width="900" alt="The default gamepad layout: what each button does pressed, held, tapped twice and with LT held, and the controls in menus"></p>

## More
- [Features](docs/FEATURES.md): the full list, with console commands and defaults

## Remote console

For scripted tests: start the game with `-dbg -remote_console`. It runs the commands written to
`appdata/remote_cmd.txt` (one per line) and writes its state to `appdata/remote_status.txt`. Extra commands:
`rc_wait <s>`, `rc_wait_level <s>`, `rc_clear`, `rc_silent_level_changers 1`. `tools/remote_console.sh` wraps it
(launch, load a save, send commands, time a level transition).

## License

The X-Ray engine source is GSC Game World's, under its [license](License.txt): non-commercial use only. Third-party
code keeps its own license (`src/3rd party`).
