# Platforms: what is configured, what is untested, how to build

The game targets Mac, Windows, Linux, iOS and Android. **Only the Mac has ever run it, and only as the editor's
`-game`.** No platform has had a cooked build. See [packaging.md](packaging.md) for the cook, the stage list and the
source blockers B1-B5, W1-W2, L1-L2, M1-M5. See [graphics.md](graphics.md) for the levels, Auto and safe mode, and
[startup.md](startup.md) for start time and PSO caches.

## What the config says

| | Mac | Windows | Linux | iOS | Android |
|---|---|---|---|---|---|
| RHI and shaders | Metal SM6 | DX12 (default RHI) SM6 and SM5, D3D11 SM5 | Vulkan SM6, Vulkan SM5 | Metal, mobile renderer | Vulkan only, mobile renderer |
| Renderer features | Lumen (software), VSM, Nanite | same; at SM5 (DX12 or D3D11) on a driver without 64-bit atomics the engine falls back to ordinary shadow maps and Nanite's fallback meshes | same as Windows on SM5 | none of Lumen, VSM or DFAO (mobile renderer) | same as iOS |
| Fallback for an older GPU | none (Apple silicon only) | DX12 at SM5 (cooked since 2026-12-05, not verified); `-dx11` always works | Vulkan SM5 (`-sm5`) | n/a | n/a |
| Textures | engine default | engine default (DXT/BC) | engine default (DXT/BC) | ASTC | ASTC only (ETC2 and DXT off) |
| Graphics levels | `DefaultScalability.ini` | same | same | + `Config/IOS/IOSScalability.ini` (engine's phone values, the game's knobs a notch lower) | + `Config/Android/AndroidScalability.ini` (same) |
| Window (graphics page) | Fullscreen (borderless) or 3/4 window | Borderless, exclusive Fullscreen or Windowed, each with a screen resolution | Borderless or Windowed, each with a screen resolution | n/a | n/a |
| Memory | Auto caps by RAM | Auto caps by RAM, video memory, integrated GPU | same as Windows | device profile; streaming pool 800 MB | device profile; pool 250-700 MB |
| Id | | | | `com.takimunk.lyudmilovsk` (placeholder) | `com.takimunk.lyudmilovsk` (placeholder) |
| Orientation | | | | landscape left/right | sensor landscape, fullscreen |
| Min OS | engine default | engine default | engine default | engine default (not set) | engine default SDK (not set) |

Where: `Config/DefaultEngine.ini` (`WindowsTargetSettings`, `LinuxTargetSettings`, `MacTargetSettings`,
`IOSRuntimeSettings`, `AndroidRuntimeSettings`), `Config/DefaultDeviceProfiles.ini` (phone texture pools),
`Config/IOS`, `Config/Android`.

The code has no Apple-only assumption in the graphics paths. Auto's Apple tiers apply only when the GPU's name
starts with "Apple". Elsewhere Auto uses the engine's benchmark, video memory and the integrated GPU flag
(`UI/LyudGraphics.cpp`, `DetectLevel`). `-LyudSafe` works the same on every platform. No game code reads or forces
Lumen, VSM or Nanite variables, so on SM5 the engine's own fallbacks decide.

## Untested, in order of risk

- **Every platform**: the game target has never been compiled or cooked (packaging.md B1-B4).
- **Windows**: a DX12 GPU without SM6 (an Intel UHD 6xx/7xx laptop) should start DX12 at SM5, which is cooked for
  D3D12 too since 2026-12-05 (before, such GPUs stopped with "SM6 not supported"); try one before release; `-dx11`
  always works. Non-ASCII install paths no longer break the simulations' file reads (W1, fixed 2026-12-05: they read through `FFileHelper`).
- **Windows and Linux windows** (graphics.md, Window and screen resolution): never run. To check on a PC: the start
  log line `Graphics: <mode> window WxH on a WxH screen, DPI scale ..` on a 4K laptop at 150% (expected 3840x2160,
  1.50); Borderless at 1920x1080 shows "upscaled to 1920×1080" on the page and the GPU time drops (the game sets
  `r.SecondaryScreenPercentage.GameViewport`; if the engine's game viewport ignored it the line would still say so
  but nothing would get cheaper); exclusive Fullscreen at a lower mode and back, alt-tab out of it; a second
  monitor; the list a Linux Vulkan driver gives (`lyud.Gfx.Window` prints it; the common sizes fill in when it
  gives none).
- **Linux**: Vulkan SM5 on an old Mesa; CEF for the hero's computer (L2).
- **iOS, Android**: everything. The world holds ~17 GB of footprint on a Mac at Low (2026-12-04; 11.6 GB of process
  physical memory offscreen at 720p in `bench_mem` on 2026-12-05), and a phone has 4-12 GB, so it would be
  killed for memory long before anything else is visible. There are no touch controls (M3). The simulations now
  read their data through the engine's file layer (M1 fixed), so an APK or the iOS bundle is no longer a blocker for them. The game's own `lyud.*` knobs have phone values a notch below the desktop's
  (a phone's Epic is the desktop's Medium; graphics.md, Phones), unmeasured. Treat the phone config as the minimum needed for a cook to get through, not as a port.

## What a person must do to build each

All platforms: the packaging checklist in packaging.md (LFS, `build_scene01.sh`, the import scripts,
`tools/check_package_paths.py --strict`).

- **Mac**: Xcode with the Metal toolchain. `RunUAT BuildCookRun -platform=Mac ...` (packaging.md has the full command).
- **Windows**: a Windows machine with Visual Studio 2022 and the Windows SDK the engine's 5.8 notes name, the engine
  with Windows support. `-platform=Win64`.
- **Linux**: cross-compile from Windows with Epic's clang toolchain for 5.8 (`LINUX_MULTIARCH_ROOT`), or build on
  Linux. `-platform=Linux`. Test on a Vulkan driver at SM6 and one at SM5 (`-sm5`).
- **iOS**: a Mac with Xcode, an Apple developer account, a team id and a provisioning profile for the bundle id. Set
  these in the editor under Project Settings > iOS > Build. They are personal, so keep them out of `DefaultEngine.ini`.
  Decide the minimum iOS version there too.
  `-platform=IOS`. Cook flavour: ASTC.
- **Android**: Android Studio, the SDK, NDK and JDK versions the engine's 5.8 `SetupAndroid` script installs, and a
  keystore for signing (Project Settings > Android > Distribution Signing, kept out of git). `-platform=Android
  -cookflavor=ASTC`. Data goes in an OBB next to the APK (`bPackageDataInsideApk=False`). A store release would
  need an App Bundle with Play Asset Delivery instead.

## For Dima to decide

- The bundle and package id (`com.takimunk.lyudmilovsk` is a placeholder).
- The minimum iOS version and the Android min/target SDK (the engine defaults now).
- Whether phones are a real target. If they are, the work is memory (a phone level of the world) and touch controls,
  long before the graphics settings.

Decided and done: Windows cooks SM5 for D3D12 next to SM6 (796aca29), so a DX12 GPU without SM6 starts DX12 at SM5
instead of stopping; the SM5 shaders are the set D3D11 cooks anyway.

## Measurements owed

Nothing above is measured but the Mac's `-game`. Owed: per-level screenshots and `stat gpu` at Low and Medium on
the Mac, a start's time ([startup.md](startup.md)), a PC with a GPU without SM6, and a phone. The full list is in
[graphics.md](graphics.md), "Open".
