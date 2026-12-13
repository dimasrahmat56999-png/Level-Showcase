# Level Showcase

Record a clean showcase of any Geometry Dash level and export it to a video, straight from the pause menu.

## How to use

1. Open any level and press **pause**.
2. Tap the green **camera button** in the pause menu to open the Showcase window.
3. Pick a resolution and frame rate, choose whether to hide the HUD and show a level info card, then tap **Start Showcase**.
4. The level restarts and recording begins. Play the level normally.
5. The video is saved when you **finish the level**, or when you pause and press **Stop & Export** in the Showcase window.

Tap **Videos** in the window to open the output folder.

## Features

- Showcase window inside the level pause menu
- Export to **MP4 (H.264)** at 720p / 1080p / 1440p / 2160p, 30 or 60 FPS
- Fixed-timestep capture: smooth video even when your device can't render in real time
- Optional **level info card** (name, creator, ID, stars) and a "Thanks for watching" end card
- Optional **HUD hiding** in the exported video only (percentage, progress bar, pause button)
- Pausing while recording simply cuts the paused part out of the video

## Platform notes

- **Windows:** needs [FFmpeg](https://ffmpeg.org/download.html). Put it on your PATH or set its path in the mod settings. The level song is added automatically (best effort).
- **Android:** uses the phone's hardware H.264 encoder, no extra install. Video has no audio on Android.
