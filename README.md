<div align="center">

# GTAViOS

**Grand Theft Auto V for Xbox 360, recompiled to native ARM64 and rendered with Metal on an iPhone.**

![Platform](https://img.shields.io/badge/platform-iOS%2026-black)
![CPU](https://img.shields.io/badge/CPU-native%20ARM64-blue)
![Graphics](https://img.shields.io/badge/graphics-direct%20Metal-orange)
![Frame rate](https://img.shields.io/badge/iPhone%20Duo-30%20FPS-green)
![Status](https://img.shields.io/badge/status-experimental-yellow)

</div>

This is an experimental static recompilation of the Xbox 360 release of Grand Theft Auto V, built with [ReXGlue](https://github.com/rexglue/rexglue-sdk). The game's PowerPC code is translated to C++ ahead of time and compiled for the phone, so no CPU is emulated at run time. Graphics go straight to Metal through the [XeniOS](https://github.com/xenios-jp/XeniOS) renderer. On an iPhone Duo the game plays at its 30 FPS cap, and since the changes of 2026-12-18 it stays there when the phone is hot (mean 29.9 FPS at thermal state 2, see [Performance](#performance)).

This repository holds only the build recipe, the iOS app shell, the Metal driver glue and the runtime patches. It contains no game code or assets. You need your own disc images and your own iOS signing.

## Contents

- [Status](#status)
- [How it works](#how-it-works)
- [What you need](#what-you-need)
- [Build](#build)
- [Install and run](#install-and-run)
- [Controls, HUD and settings](#controls-hud-and-settings)
- [Performance](#performance)
- [Technical notes](#technical-notes)
- [Repository layout](#repository-layout)
- [License](#license)

## Status

| Area | State |
| --- | --- |
| Boot, films, menus | Working on macOS and on an iPhone Duo |
| Story | Played on the iPhone Duo for 24 minutes from a new game, with no crash. A crash after about 8 minutes of play in a later session was fixed, see [Job queues on ARM](#job-queues-on-arm). On macOS the prologue and Franklin's first mission were completed, with a scripted gamepad and test commands and one use of the game's own **Skip Mission** |
| Open world | On macOS, 30 places around the map at different hours and in different weather, with driving, aircraft, boats, weapons and character switching |
| Saves | The autosave after the first mission loads after a relaunch, on macOS and on the iPhone Duo |
| Install disc | Its four packages are used from the app's folder without unpacking, see [Two discs](#two-discs) |
| Leaving the app | The game pauses when the app leaves the foreground and goes on when it returns, see [Leaving and returning to the app](#leaving-and-returning-to-the-app) |
| Grand Theft Auto Online | Not available |
| Frame rate | 30 FPS cap; mean 29.9 FPS in play on the iPhone Duo, warm or hot, with the sound decoder speed-up, see [Performance](#performance) |
| Shaders | Compiled before first use, or in the background if the player chooses, and every stored pipeline built behind a progress screen at launch, see [Shader compilation](#shader-compilation) |

### Known issues

- Light glows, such as street lamps at night, can go dark for a single frame now and then. The **Accurate light glows** setting removes this at the cost of uneven frame pacing, see [Light glows](#light-glows).
- The sound decoder speed-up needs runtime patch 0018. The phone figures with it were measured in [Xenith](https://github.com/ibuhs/Xenith), which runs this port's code; this app gets it once its runtime is built with all the patches in this repository.
- A shader the bundled store does not hold is compiled the first time it is drawn, which pauses that frame. Each one pauses only once on a device.
- The touch layout is the generic one shared by these ports and has not been tuned for this game.

## How it works

```mermaid
flowchart LR
    A[default.xex<br/>PowerPC] -->|ReXGlue codegen| B[383 C++ files]
    B -->|clang, ARM64| C[Native game code]
    C --> D[ReXGlue runtime<br/>kernel, XAM, files, audio, input]
    C --> E[Xenos GPU emulation]
    E -->|direct Metal driver| F[iPhone GPU]
```

| Layer | Approach |
| --- | --- |
| CPU | Recompiled ahead of time to native ARM64. Nothing is interpreted or JIT-compiled. |
| GPU | Emulated. Xbox 360 graphics commands and shaders are translated straight to Metal by the bundled driver. |
| System | Reimplemented. ReXGlue provides the Xbox kernel, XAM, file system, audio and input. |

### Direct Metal driver

The app renders straight to Metal, without Vulkan or MoltenVK, using the XeniOS renderer packaged as a ReXGlue graphics driver in [metal-driver](metal-driver). It is the driver from [RivalsiOS](https://github.com/ibuhs/RivalsiOS) and [CODMW3iOS](https://github.com/ibuhs/CODMW3iOS), with two additions: it can build every stored pipeline before the game starts, and it can stop all GPU work while the app is away. The driver needs iOS 26.

When the driver is bundled the app uses it. Without it, or with `GTAV_GPU=vulkan` in the environment, the app falls back to ReXGlue's Vulkan driver on MoltenVK. That path has not been tested with this game.

## What you need

- An Apple Silicon Mac with Xcode, CMake, Ninja and Python 3.9 or later
- The [ReXGlue 0.13.1](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.13.1) macOS ARM64 SDK
- The [MoltenVK 1.4.2](https://github.com/KhronosGroup/MoltenVK/releases/expanded_assets/v1.4.2) iOS release, which the runtime links
- A [XeniOS](https://github.com/xenios-jp/XeniOS) checkout built for iOS, for the Metal driver
- Your own Grand Theft Auto V disc images, both discs, in the revision below
- About 17 GB of free space on the phone
- An iOS development signing identity, or another way to sideload

### Verified disc revision

The release has two discs. Both use title ID `545408A7` and executable version `0.0.0.9`.

| Disc | Media ID | Used for |
| --- | --- | --- |
| 1, the Install disc | `0C48794E` | Four content packages, 8.3 GB together, in `content/0000000000000000/545408a7/00000002` |
| 2, the Play disc | `79E465C5` | The game: `default.xex` and the sound |

[disc-manifest.json](disc-manifest.json) pins the hash of each `default.xex` and the size of each package. `stage.py` refuses any other revision.

## Build

All commands run from the repository root. Everything generated lands in `local/`, which git ignores. Keep it private: it holds the original executable, the generated C++, the compiled game code and any recorded shaders.

### 1. Translate the game code

```sh
rexglue_sdk='/path/to/extracted/rexglue-sdk'
python3 stage.py '/path/to/GTA V Play disc.iso'
cd local && "$rexglue_sdk/bin/rexglue" codegen gtav_manifest.toml && cd ..
python3 fix_generated.py
```

`stage.py` verifies the disc revision and the executable's hash, then stages it. Code generation writes 383 C++ files. `fix_generated.py` corrects one instruction in them and has to run after every code generation, see [Sounds at full volume through walls](#sounds-at-full-volume-through-walls).

### 2. Build the iOS runtime

The released ReXGlue 0.13.1 libraries target macOS, so the runtime is built from source with the [runtime patches](runtime-patches) applied. Set `moltenvk_ios` to the full path of `static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a` in the MoltenVK package.

```sh
git clone --branch v0.13.1 --recurse-submodules \
  https://github.com/rexglue/rexglue-sdk.git local/rexglue-source
for patch in runtime-patches/*.patch; do
  git -C local/rexglue-source apply "$PWD/$patch" || break
done
moltenvk_ios='/path/to/ios-arm64/libMoltenVK.a'
ios_sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S local/rexglue-source -B local/rexglue-source/out/build/ios-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_MACOSX_BUNDLE=OFF \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
  -DIconv_IS_BUILT_IN=OFF -DIconv_LIBRARY="$ios_sdk/usr/lib/libiconv.tbd" \
  -DREXGLUE_IOS_MOLTENVK_LIBRARY="$moltenvk_ios"
cmake --build local/rexglue-source/out/build/ios-arm64 --parallel 8 --target \
  rexapp rexxam rexxbdm rexfilesystem rexapu rexhid rexui rexgpu-xenos-vulkan \
  rexapu-sdl3 rexhid-sdl3 rexui-sdl3
```

The app expects the finished `.dylib` files in `local/rexglue-source/out/ios-arm64`.

### 3. Build the Metal driver

The driver compiles the XeniOS graphics sources unmodified against the stand-in headers in [metal-driver/shim](metal-driver/shim) and links XeniOS's own static libraries. Build XeniOS for iOS first, following its instructions, with Ninja in Release mode. This project was built against XeniOS commit `0761cac`.

```sh
XENIOS_SOURCE='/path/to/XeniOS' \
XENIOS_BUILD='/path/to/XeniOS/ios-release-build' \
REXGLUE_SDK="$rexglue_sdk" \
  metal-driver/build-ios.sh
```

The result is `local/xenios-gpu/ios/librexgpu-xenos-metal.dylib`.

### 4. Build the app

```sh
cmake -S ios-app -B local/build-ios -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_RECOMP_OPTIMIZATION=O2 \
  -DREXGLUE_SDK="$rexglue_sdk" -DREXGLUE_IOS_SOURCE="$PWD/local/rexglue-source" \
  -DGTAV_METAL_DRIVER="$PWD/local/xenios-gpu/ios/librexgpu-xenos-metal.dylib"
cmake --build local/build-ios --parallel 8
```

**Shader store.** Any `*.xsh` and `*.xpso` files in `local/shader-store` are copied into the app, and the app adds them to its shader cache at launch, see [Shader compilation](#shader-compilation). The folder is optional. Its files hold the game's own shader code, so they stay private like the rest of `local/`.

### Windowed macOS build for testing

`stage.py` also copies [mac-app](mac-app) and the shared sources into `local/`, which makes `local/` a buildable source tree for the same translated code. It is the quickest way to check a change before touching a phone. For Metal on the Mac, build XeniOS for macOS, run `metal-driver/build-mac.sh` with the same variables as above, and copy `local/xenios-gpu/librexgpu-xenos-metal.dylib` next to the executable. The SDK's build step does not copy it.

```sh
cmake -S local -B local/build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -Drexglue_DIR="$rexglue_sdk/lib/cmake/rexglue"
cmake --build local/build-mac --parallel 10
python3 tools/extract_install_content.py '/path/to/GTA V Install disc.iso' local/mac-run
local/build-mac/gtav --app.root="$PWD/local/mac-run" \
  --title.game_root='/path/to/GTA V Play disc.iso' \
  --gpu.driver=metal --apu.mute=true --apu.max_queued_frames=16 --ui.fullscreen=false \
  --hid.shared_pads=true --kernel.headless=true
```

**Scripted gamepad.** With `GTAV_INPUT=/path/to/input.txt` in the environment, the macOS build attaches a virtual gamepad and plays that file whenever it appears, then deletes it: one command per line, such as `a 0.1`, `stick-up+rt 2` or `wait 2` ([mac-app/input_script.cpp](mac-app/input_script.cpp)). It drives the game without keyboard focus. `background 5` holds the renderer for five seconds, as the iOS app does when it leaves the foreground. Lines that start with `cmd` run the game's own script functions, for example `cmd n SET_CLOCK_TIME 21 0 0` ([mac-app/test_commands.cpp](mac-app/test_commands.cpp)). The gamepad and these commands exist in the macOS build only.

## Install and run

1. Sign `local/build-ios/gtav.app` with your development identity, or sideload it. The bundle ID is `org.gtavrecomp.ios`. The bundle contains compiled game code, so keep it with your private build outputs.
2. Copy the verified Play disc image to `Documents/GTA V.iso` inside the app's container.
3. Extract the packages from the Install disc with `python3 tools/extract_install_content.py '/path/to/GTA V Install disc.iso' <folder>` and copy the four files, `545408A700000000` to `545408A700000003`, to `Documents/` as well. They stay there.
4. Launch **GTA V** from the home screen. The first launch builds the stored shaders behind a **Preparing shaders** screen.

**Icon.** To use your own icon, place an asset catalog with an `AppIcon.appiconset` at `local/AppIcon.xcassets` before configuring, or pass `-DGTAV_APP_ICON_ASSETS=/path/to/AppIcon.xcassets`.

**Memory.** The [entitlements file](ios-app/App.entitlements) requests the [Increased Memory Limit](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.kernel.increased-memory-limit) entitlement. The test builds were signed with a wildcard development profile that does not grant it, and the game ran without it.

**System dialogs.** The app runs the runtime with `--kernel.headless=true`, so Xbox system dialogs (keyboard, message boxes) return their default answer instead of waiting on a window that touch and gamepad input cannot reach.

## Controls, HUD and settings

**Touch controls.** The landscape overlay provides two analog sticks, a D-pad, ABXY, both bumpers and triggers, stick clicks, View and Menu. Tap **Layout** to drag individual controls, then **Done** to play. Positions are saved, and **Reset** restores the default layout. A connected controller hides the touch controls.

**Cheats.** The **Cheats** button opens a list of the game's 31 cheats, grouped as player, powers, world and vehicles. A tap runs one, with touch or with a controller connected, and the game goes on behind the list. The game's own rules apply: it answers above the radar, refuses cheats while the character's phone is out, and switches achievements off for the session. See [Cheats](#cheats).

**Fit and Fill.** The switch keeps the original aspect ratio (**Fit**) or stretches the image to the full display (**Fill**).

**Performance HUD.** The panel shows FPS, the app's CPU share, GPU use, memory footprint and the iOS [thermal state](https://developer.apple.com/documentation/foundation/processinfo/thermalstate-swift.enum). The gear button opens the settings panel, where the HUD can be turned off. The FPS figure covers half a second, so a single long frame shows as a brief drop to a few FPS.

**Frame Rate.** 30 FPS by default, which the game was made for, or 40 or 60; it applies at once. 40 needs a 120 Hz screen and a renderer that can run the display clock at 40 a second; the Metal driver in this repository cannot, so with it 40 stays at 30. See [Above 30 FPS](#above-30-fps).

**Background shader compilation.** A switch in the settings panel, off by default. It decides what happens when the game draws something whose shader is not recorded yet: off pauses that frame, on compiles in the background, which can make an effect appear late or look wrong for a moment. A change applies after the game is fully closed and opened again. See [Shader compilation](#shader-compilation).

**Accurate light glows.** A switch, off by default. On, the renderer waits for the GPU's answer about which lights are visible in the current frame before drawing their glows, so a glow never blinks off. On the iPhone Duo that wait cost even pacing, see [Light glows](#light-glows). It applies after the game is fully closed and opened again. The macOS build takes it from `GTAV_ACCURATE_LIGHTS=1`.

**Sound decoder speed-up.** A switch, on by default. Every new sound used to rebuild the sound decoder's tables from scratch; with it on they are built once and reused, and the sound is the same. It applies after the game is fully closed and opened again. See [Sound decoder start-up](#sound-decoder-start-up).

Closing the settings panel after changing a setting that needs a restart says which one changed and how to apply it ([restart_notice.h](ios-app/restart_notice.h)).

**Recorded Shaders.** The settings panel shows how many shaders and pipelines the phone has recorded. **Share** sends a copy through the iOS share sheet (AirDrop, Messages, Mail, Files). **Import** takes store files someone else shared and adds what is new the next time the game starts, behind the **Preparing shaders** screen. Files recorded for another game or by another version of the app are refused.

## Performance

Measured on an iPhone Duo with the direct Metal driver. The driver writes one line to `Documents/logs` for every 300 frames the game presents, a 10-second window at 30 FPS, with the frame rate, the longest frame, the share of time the GPU was busy, the busiest threads and the phone's thermal state. The figures below come from those lines.

**First session, 24 minutes on 2026-12-12**, the first launch after installing, from a new game. The table leaves out the start-up and menus.

| | Thermal state 1 (fair) | Thermal state 2 (serious) |
| --- | --- | --- |
| Windows | 57 (9.5 minutes) | 74 (12.5 minutes) |
| Mean frame rate | 29.9 FPS | 28.7 FPS |
| Windows at 29.9 FPS or above | 50 | 16 |
| Slowest window | 28.2 FPS | 25.8 FPS |
| Longest frame | 737 ms | 1,265 ms |
| Frames over 50 ms | 63 | 324 |
| GPU busy | 27–84% | 25–88% |

The session added 25 shaders and 91 pipelines that the store did not hold. They have since been added to it.

**A later session, 3.7 minutes in play**, in Franklin's house and after the changes under [Threads and heat](#threads-and-heat): all 22 windows at 30.0 FPS or above, longest frame 102 ms, GPU 17–71% busy, thermal state 1 and then 2, with 1.7–2.3 processor cores busy.

**A hot session, 8 minutes in play**, on version 6 at thermal state 2 throughout: 50 windows, mean 28.8 FPS, 18 at 29.9 FPS or above, longest frame 159 ms, GPU 68–83% busy. The first four minutes averaged 29.8 FPS and the last minute 25.0, with the slowest window at 23.6. The processor's fast cores had gone from 3.13 to 1.44 GHz by then, and the share of the work they did from 53% to 32%. The sound did not run dry in play.

**A hot session with the sound decoder speed-up, 6.5 minutes on 2026-12-18**, in [Xenith](https://github.com/ibuhs/Xenith) with runtime patch 0018, compared with the hot part of a 21-minute session on the same phone that day without it. Both are play in the open world.

| Thermal state 2 (serious) | Without the speed-up | With the speed-up |
| --- | --- | --- |
| Windows | 53 | 18 |
| Mean frame rate | 28.6 FPS | 29.9 FPS |
| Windows at 29.9 FPS or above | 23 | 14 |
| Slowest window | 23.3 FPS | 29.3 FPS |
| Frames over 50 ms | 567 | 10 |
| Processor cores busy (mean of the `CPU:` lines) | 3.2 | 2.9 |
| Fast core clock (mean) | 2.19 GHz | 2.60 GHz |
| Time threads waited for a core | 3.7 s per second | 1.5 s per second |

The whole session with the speed-up had 40 windows with a mean of 29.95 FPS; the slowest was 29.3. With less work to do, the phone no longer slowed its fast cores as far. The sound thread had spent 15.6% of its time opening decoders, and spends 1.2% with the speed-up (macOS sample, the same street).

**Launch.** The first launch built 896 shaders and 1,577 pipelines in 13.6 s. Four later launches took 384–432 ms. The store now holds 922 shaders and 1,674 pipelines.

## Technical notes

### Above 30 FPS

The game holds itself to 30 FPS in two places: it asks Direct3D to keep every picture up for two refreshes, and it sleeps before each swap until two sixtieths of a second have passed. [game_fixes.cpp](game_fixes.cpp) lifts both at the higher settings. Two faults that 30 FPS hides then had to be fixed:

- **Physics.** The game moves the world in two steps per picture, or in one when a picture took less than a sixtieth of a second, but divides the time by the number of steps of the picture before. Near 60 FPS that number changes all the time, and people and cars fell at 18 to 19.5 m/s² in place of about 10. With the fix it is 9.6 to 10.0 at 40 and 60, measured on a Mac by the game's own clock.
- **A wait without a pause.** Before each picture the game waits until fewer than three are queued, checking in a loop. Without its sleep that loop took up to 90% of a core while loading on a Mac; with a pause of 0.2 ms the thread takes 19%.

One session on an iPhone Duo inside [Xenith](https://github.com/ibuhs/Xenith), with its second renderer, four minutes with loading, thermal state 0 then 1, before the second of these fixes: at the 40 setting the demanding scenes (GPU at least 75% busy) averaged 34.6 FPS and the lighter ones 38.0; at 60 it began at 57.3 FPS and was at 32.6 after 25 seconds. The phone cannot hold 60 in this game.

### Recompilation

ReXGlue 0.13.1 generated 383 C++ files holding about 94,400 functions from the verified `default.xex`. The [manifest](gtav_manifest.toml) names the C runtime's `setjmp` and `longjmp`, found by the registers they save and restore. No function had to be added by hand.

The local [registration template](templates/codegen/register_cpp.inja) walks the existing function mapping table instead of emitting one call per function, which keeps that unit quick to compile.

### Two discs

A console copies the Install disc's four packages to its hard disk and then reads from them and from the Play disc while the game runs. The app registers the packages at each start and uses them where they are ([install_content.h](install_content.h)), so there is no second 8.3 GB copy and no install to wait for.

Once the game has found its packages it asks for disc 2 on every start, even though it already runs from it. A hook in [game_fixes.cpp](game_fixes.cpp) answers that the disc is in the drive.

### Sounds at full volume through walls

In a house, music or a voice from another room would suddenly play at full volume from every speaker for a moment, as if it were next to the player.

GTA V turns decibels into volumes with the processor's `vexptefp` instruction, 2 to the power x. On the console a result too small for a number becomes 0. ReXGlue 0.13.1's version puts the exponent together without a limit, so it wraps around: 2<sup>-140</sup> came out as an enormous number instead of 0. A sound that walls had muffled down to nothing got that as its volume, and the game cut it to its loudest. [fix_generated.py](fix_generated.py) limits x in all 54 places the generated code uses the instruction.

On macOS a fixed walk through Franklin's aunt's house gave several such bursts per run, 20 dB or more above the room. After the fix, three runs of the same walk had none.

### Job queues on ARM

After about 8 minutes of play, one session on the iPhone Duo ended with a job worker calling a job's function at address `0xFFFFFFFF`. The engine hands jobs to its workers through four queues of 1,024 slots. A worker reads a slot's sequence number to see whether the job in it is ready, and then reads the job. On the console's processor those two reads stay in order. An iPhone's cores may perform them the other way round, so a worker could take the slot's previous, already finished job. [game_fixes.cpp](game_fixes.cpp) replaces the two functions that take jobs (`sub_83194F60` and `sub_83196290`) with versions that read the sequence number as an acquire load. This cause is inferred from the crash; the crash was seen once. On macOS all 30 places of the map tour then ran without a crash at a mean of 29.8 FPS, and the next sessions on the phone had none.

### Sound decoder start-up

ReXGlue opens FFmpeg's XMA decoder again for every new sound, and each opening rebuilt the decoder's MDCT, FFT and Huffman tables, about a sixth of the sound thread's time in the city. [Runtime patch 0018](runtime-patches/0018-xma-decoder-reuse-tables.patch) builds them once and copies them into each new decoder. A test of all 56 table sizes found the copies byte for byte the same as tables built from scratch. The patch reads `REX_XMA_REUSE_TABLES`, which the **Sound decoder speed-up** switch sets to `1` or `0`.

### Light glows

The game asks the GPU how many pixels of each light are visible and draws the glow to match. XeniOS on iOS answers from an earlier frame's results (`--occlusion_query=fast`), so a glow can be dark for one frame when the answer is late, seen on macOS on the Vinewood hills at night. `--occlusion_query=strict` waits for the current frame's answer instead. In a session with it on the iPhone Duo, the renderer's command thread waited on the GPU 21–26% of the time instead of 0%, and only 251–288 of every 300 pictures arrived on time instead of 298–300. So it stays off by default, behind the **Accurate light glows** switch.

### Streamed sound

The console's XMA decoder writes 512 samples for every frame of compressed sound. ReXGlue's writes nothing for a stream's first frame. The game counts samples and frees a packet only when all of them have come out, so streams that played to their end stayed one frame short for good. The story stopped at its second cutscene, about four minutes in, waiting for the first one's sound to end. A hook puts the missing frame in as silence at the start of each packet, and a second one bridges the gap where two packets join ([game_fixes.cpp](game_fixes.cpp)).

### Cheats

The game keeps the last 20 controller buttons as letters and a hash of the last 6 to 19 of them, and its cheat script asks in every pass whether the hash of each cheat was just entered. [cheats.cpp](cheats.cpp) answers that question once with yes for the cheat that was tapped, so the rest, including the checks and the messages, is the game's own code. A request the script does not ask about within 3 seconds, as in the pause menu, is dropped and does not take effect later. The script asks for 31 sequences, and the list holds all of them. Each one was run on macOS.

### Threads and heat

The main thread hands a frame to the worker threads, the render thread and the renderer's command thread, and the sound to three threads of its own. The runtime starts them without a scheduling class, so on a hot phone iOS ran more than half of the app's work on its slow cores: frames came late, and in the last 12 minutes of the first session the sound ran dry 6,875 times for one 5.33 ms period each, which is heard as crackling. [frame_threads.h](frame_threads.h) marks those threads as work the user is waiting on, and the app keeps 85 ms of finished sound in hand instead of 43. In the later, shorter session under [Performance](#performance) the sound never ran dry in play. The game's wait for the GPU also sleeps where it used to spin.

### Leaving and returning to the app

iOS refuses GPU work from an app that is not in the foreground. The renderer used to go on submitting, the refused work was lost, and the game waited for it without end: after returning, the picture stood still until the app was restarted.

The [driver](metal-driver/metal_driver.mm) now stops presenting and holds the thread that executes the game's graphics commands when the app stops being active, waits for the submitted work to finish before iOS takes the GPU away, and lets the renderer go on when the app is active again. On the iPhone Duo the game resumed after both trips away in the session that tested it. The log has a `Metal:` line for each change.

### Processor use in the log

[cpu_report.h](ios-app/cpu_report.h) adds a `CPU:` line to the log every 10 seconds: how many cores were busy, the share of that time on fast cores, the clocks, and how long threads that were ready to run waited for a core.

### Shader compilation

XeniOS compiles new shaders on background threads by default and meanwhile skips the draw or draws without the pixel shader, which shows as black flashes or wrong colours the first time something appears. The app sets `--async_shader_compilation=false` ([renderer_options.h](renderer_options.h)), so each new shader is compiled before its first draw instead. The **Background shader compilation** switch ([background_shaders.h](ios-app/background_shaders.h)) sets it to `true`. Some draws still wait with it on. The macOS build takes the same choice from `GTAV_BACKGROUND_SHADERS=1` or `0`.

The app also sets `--metal_prebuild_stored_pipelines=true`, an option of this project's [driver](metal-driver/metal_driver.mm). At launch the driver builds every pipeline in the stored cache on its compile threads before the game starts, and the app shows a **Preparing shaders** screen with a progress bar. This happens with the switch on or off; the switch applies to anything new after that.

The stored cache grows as the game is played. [shader_store_seed.h](ios-app/shader_store_seed.h) adds the shaders and pipelines bundled in the app to the cache on each launch, keeping what the device recorded itself, and [tools/merge_shader_store.py](tools/merge_shader_store.py) merges recordings from several devices into one store. It takes folders or the files players send from **Recorded Shaders**, recognising each file by its header and the title ID its name starts with. Imports in the app are staged and added at the next launch, because the driver appends to the store files while the game runs. The driver records pipelines per graphics API, so recordings from Vulkan or Direct3D emulators cannot be used.

### Audio

The [iOS audio driver](ios-app/remoteio.mm) feeds a stereo RemoteIO device from a ring buffer kept about 32 ms full. A mixer thread at the user-interactive scheduling class asks ReXGlue for one 256-sample period every 5.33 ms, matching the Xbox audio frame interval, and makes up periods it missed after a late wake-up. The device callback only copies what is there.

### Runtime patches

| Patch | Purpose |
| --- | --- |
| [0001](runtime-patches/0001-darwin-vm-region.patch) | Memory region queries on Darwin |
| [0002](runtime-patches/0002-ios-runtime-build.patch) | Build the runtime libraries for iPhoneOS |
| [0003](runtime-patches/0003-ios-metal-presentation.patch) | Present through the UIKit window's Metal layer |
| [0004](runtime-patches/0004-ios-guest-memory.patch) | Guest memory backing on iOS |
| [0005](runtime-patches/0005-stream-large-disc-images.patch) | Read large disc images in chunks when a whole-file mapping fails |
| [0006](runtime-patches/0006-ios-gpu-timing.patch) | GPU timing for the HUD |
| [0007](runtime-patches/0007-sdl-display-pixel-density.patch) | Selectable output pixel density |
| [0008](runtime-patches/0008-integer-resolve-destinations.patch) | Correct integer-format render-target copies |
| [0009](runtime-patches/0009-readback-size-limit.patch) | `gpu.xenos.readback_resolve_max_kb` |
| [0010](runtime-patches/0010-idle-yield-sleep.patch) | Idle workers sleep instead of spinning |
| [0011](runtime-patches/0011-guest-memory-uploads-at-submission-start.patch) | `gpu.vulkan.upload_guest_memory_at_submission_start` |
| [0012](runtime-patches/0012-pause-gpu-while-inactive.patch) | Stop the Vulkan driver's GPU work while the app is not active |
| [0013](runtime-patches/0013-resolve-to-texture.patch) | `gpu.xenos.resolve_to_texture` |
| [0014](runtime-patches/0014-no-placeholder-pipelines.patch) | No render-thread stalls for shader compilation |
| [0015](runtime-patches/0015-reset-gpu-ring-on-initialization.patch) | Reset both GPU ring positions when a ring is initialized again |
| [0016](runtime-patches/0016-memexport-readback-changed-words.patch) | Copy back only the words a shader export changed |
| [0017](runtime-patches/0017-stream-large-packages.patch) | Read large STFS packages in chunks when a whole-file mapping fails |
| [0018](runtime-patches/0018-xma-decoder-reuse-tables.patch) | Build the XMA decoder's tables once, see [Sound decoder start-up](#sound-decoder-start-up) |

The patches are shared with the other ports they were written for. 0008, 0009 and 0011 to 0016 affect the Vulkan fallback driver only. 0017 lets the app read the Install disc's 2 GB packages. 0018 changes the copy of FFmpeg inside the runtime.

## Repository layout

| Path | Contents |
| --- | --- |
| [stage.py](stage.py), [tools/](tools) | Disc verification and staging, extraction of the Install disc's packages, shader store merging |
| [gtav_manifest.toml](gtav_manifest.toml), [disc-manifest.json](disc-manifest.json) | Recompilation manifest and pinned disc hashes |
| [fix_generated.py](fix_generated.py) | Correction of one instruction in the generated C++ |
| [game_fixes.cpp](game_fixes.cpp), [frame_threads.h](frame_threads.h), [install_content.h](install_content.h) | Sound, disc, wait and thread fixes and the Install disc's packages, shared by both hosts |
| [cheats.cpp](cheats.cpp), [cheats.h](cheats.h) | The list of cheats and the request to run one, shared by both hosts |
| [renderer_options.h](renderer_options.h) | Renderer options, shared by both hosts |
| [templates/](templates) | Code generation template |
| [ios-cpu/](ios-cpu) | Build of the recompiled executable |
| [ios-app/](ios-app) | App shell: entry point, touch overlay, settings, list of cheats, audio driver, pause while the app is away, processor use report, shader store seeding and sharing |
| [mac-app/](mac-app) | Windowed macOS host for testing, with the scripted gamepad and test commands |
| [metal-driver/](metal-driver) | Direct Metal graphics driver built on the XeniOS renderer |
| [runtime-patches/](runtime-patches) | Patches for the ReXGlue 0.13.1 runtime |
| [third-party/](third-party) | Upstream license notices |
| `local/` | Your private build outputs, ignored by git |

## License

The ReXGlue-derived patches and code generation template retain the [upstream license notice](third-party/ReXGlue-LICENSE). The Metal driver's stand-in headers mirror interfaces from XeniOS and Xenia, whose [license notice](third-party/XeniOS-LICENSE) is included.

Grand Theft Auto V and all related names and characters are the property of their respective owners. This project is not affiliated with or endorsed by them, ships none of their code or assets, and requires discs you own.
