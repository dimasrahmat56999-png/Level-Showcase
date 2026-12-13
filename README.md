# Level Showcase (Geode mod for Geometry Dash 2.2081)

Adds a **Showcase window to the level pause menu** that records your run and **exports it to an MP4 video**.

```
level-showcase/
├── CMakeLists.txt            build config (links Android's mediandk)
├── mod.json                  mod manifest + settings
├── about.md / changelog.md   shown in the in-game mod list
├── logo.png                  mod logo
├── resources/
│   └── showcase-icon.png     icon on the pause-menu button
├── src/
│   ├── main.cpp              hooks: pause button, frame capture, fixed timestep, level events
│   ├── Recorder.hpp/.cpp     offscreen capture, overlays (info card, end card, REC), export flow
│   ├── ShowcaseWindow.hpp/.cpp   the window opened from the pause menu
│   └── VideoSink.hpp/.cpp    encoders: Windows (FFmpeg pipe), Android (MediaCodec + MediaMuxer)
└── .github/workflows/build.yml   builds Windows + Android in the cloud
```

## Before you build

1. In `mod.json`, change `"id"` (`yourname.level-showcase`) and `"developer"` to your own.
2. In `LICENSE`, put your name.

## Build option A: GitHub Actions (easiest, and the only easy way to get Android builds)

1. Create a new GitHub repo and push this folder to it.
2. Open the **Actions** tab, run **Build Mod** (it also runs on every push).
3. Download the **Build Output** artifact. It contains the `.geode` file for Windows and Android.

## Build option B: locally

1. Install the [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli) and run `geode sdk install` (follow the docs for your OS).
2. Make sure the `GEODE_SDK` environment variable is set.
3. In this folder: `geode build` (Windows needs the Geode build toolchain from the docs).
4. The `.geode` file is created in the `build` folder.

## Install

- **Windows:** copy the `.geode` file to `%LOCALAPPDATA%\GeometryDash\geode\mods\` (or use the mod list's "install from file"), then start the game.
- **Android:** open Geode Launcher, put the `.geode` file in its mods folder (Launcher > mods > "Install from file"), then start the game.

## Using it

1. Pause inside a level, tap the green camera button (right side of the pause menu).
2. Choose resolution (720p - 2160p), frame rate (30 / 60), HUD hiding, info card.
3. **Start Showcase**: the level restarts and recording begins. Finish the level, or pause again and press **Stop & Export**.
4. Videos go to the mod's save folder under `videos/` (the **Videos** button opens it on desktop).
   On Android that is `Android/media/com.geode.launcher/save/<mod id>/videos/`.

### Windows only: FFmpeg
Install FFmpeg and either add it to PATH or set **FFmpeg Path** in the mod's settings. If export fails, read `ffmpeg.log` in the mod's save folder.

## How it works (short version)

- **Capture:** after every frame the game draws, the mod renders the running scene into an offscreen `CCRenderTexture` at your chosen resolution and reads the pixels back.
- **Fixed timestep:** `CCScheduler::update` is hooked so each rendered frame advances the game by exactly `1/fps`. The video is smooth even if your device can't hit the target FPS; it just runs slower while recording.
- **Encoding:** Windows pipes raw frames to `ffmpeg` (x264, then muxes the level song). Android feeds an H.264 hardware encoder through `AMediaCodec` and writes MP4 with `AMediaMuxer`.

## Known limitations (read this)

- **This code has not been compiled or tested.** It was written against the Geode v5 / GD 2.2081 APIs from memory. Expect to fix a few small compile errors or API-name differences on the first build. Paste the compiler output wherever you're getting help and they're usually one-line fixes.
- It is **not a replay bot**: you play the level yourself while it records. Deaths and retries stay in the video unless you stop first.
- Windows audio sync is best effort: assumes the song starts with the level and ignores song offset and mid-run restarts. Android videos have no audio.
- Android output sizes are rounded up to multiples of 32 (for hardware encoder alignment), so 1080p becomes 1088 tall. Some phones' encoders may still reject a resolution: try a lower one.
- Hiding the HUD relies on node IDs (`percentage-label`, `progress-bar`) and `UILayer`; if a future update renames them, the HUD simply stays visible.
- Windows and Android only. macOS and iOS are not supported.
