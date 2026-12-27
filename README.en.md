# FrameORec

[Русский](README.md) · **English** · [Release guide](docs/RELEASES.md)

Record SteamVR video on Steam Frame. Start recording from your wrist, toggle your microphone in a game and check free space at a glance. Use the Steam dashboard to change recording quality, output location and wrist fit. The interface supports English, Russian and German.

<p align="center">
  <img src="docs/wrist-active-en.png" width="460" alt="Wrist panel during capture showing time, CPU load, temperature, free space, Stop and microphone controls">
</p>

## Install on Steam Frame

### From a Windows PC

1. Wake the headset, start SteamVR and finish any current recording. The PC needs the Windows OpenSSH client and SSH access to the headset.
2. Run **`releases\Install.cmd`**. If you have `FrameORec-Install-from-Windows.zip`, extract the entire ZIP and run **`Install.cmd`** in the extracted folder.
3. Press Enter for `steamos@frame` or enter an address such as `steamos@192.0.2.10` with your headset's IP. A saved SSH alias works too.
4. Restart SteamVR and open **Steam → FrameORec**. Look for the white F with a red dot.

The installer verifies the checksum, transfers the package over SSH and enables SteamVR autostart. No compiler or Python installation is needed on the PC. The headset installation runs as your normal user.

### Directly on the headset

Copy `FrameORec-SteamFrame-arm64.pyz` to the headset, start SteamVR and run this command from the folder containing the package.

```sh
python3 FrameORec-SteamFrame-arm64.pyz
```

Restart SteamVR. Add `--no-register` to install without registering the overlay. If SteamVR was unavailable, start it and retry registration with `~/.local/share/FrameORec/frameorec --autostart on`.

> Version **0.3.2** is in `releases/v0.3.2/` on a separate branch of this repository. If you only have `main`, [check out the release branch](docs/RELEASES.md) or build from source below.

## First recording

![SteamVR dashboard showing the General tab](docs/general-en.png)

1. Select **EN** in the top bar and open **General**. System audio is enabled and the microphone is off by default. Keep the **Auto** encoder for your first recording.
2. Select **Start recording** and wait for **REC**. For wrist controls, turn the panel towards you, aim your other controller at a button and press the trigger.
3. Select **Stop** and wait for **Video saved**. Files go to `~/Videos/FrameORec` by default. Use **Folder** to pick another drive.
4. Open **Wrist fit** to change size, offsets and rotation. For bend compensation, open **Forearm**, align your hand with your forearm and set the neutral pose. Adjust compensation and save.

Recording always starts manually. Hiding the wrist panel keeps recording active. Use the Steam dashboard if a game intercepts trigger input.

| Setting | Options |
| --- | --- |
| Video | 1920 × 1080 or 1280 × 720 at 60, 30, 24 or 20 fps |
| Encoder | Auto, Iris H.264, Iris HEVC or CPU x264. Auto falls back to x264 when Iris H.264 is unavailable |
| Quality | Four presets and a keyframe interval of 1, 2 or 4 seconds |
| Audio | System output and optional microphone, AAC at 48 kHz |
| Files | MKV and an additional MP4 by default. Optional local Discord copy targeting 20, 50, 100 or 200 MB |

**Capture area.** FrameORec records the full SteamVR mirror. On the tested Steam Frame it is a 16∶9 image. The larger REC indicator appears in both eyes 31° above center, above the tested mirror boundary. Changes in field of view can move the boundary. Menus and the wrist panel can appear inside the recorded area. FrameORec does not open headset cameras.

**Storage.** The MP4 needs roughly as much additional space as the MKV. Choose **MKV only** to save space. Recording stops with a 256 MiB reserve. Check for a recoverable MKV after interruption. Cancelling before REC removes the aborted output.

## Update and uninstall

- **From Windows**, run `Install.cmd` from a newer release. Language and wrist calibration stay in `~/.config/FrameORec`. Videos stay in your chosen directory.
- **For local updates**, make the `releases` directory accessible on the headset, for example on a mounted share. Installing directly from a full `releases/vX.Y.Z/` tree remembers that location. Otherwise set the headset-visible path below.
- **A standalone package** works offline. Network checks stay disabled until a source is configured. With a source, the launcher checks in the background at most once a day on startup. It checks the Ed25519 signature, SHA-256, architecture and self-test before switching releases. The new version takes effect at next launch. An active recording continues with its original files.

```sh
app="$HOME/.local/share/FrameORec/frameorec"
"$app" --source /path/to/releases
"$app" --update
```

| Action | Command after defining `app` |
| --- | --- |
| Show installed version or source | `"$app" --version` or `"$app" --source` |
| Check runtime dependencies | `"$app" --doctor` |
| Stop checking for updates | `"$app" --source off` |
| Restore the previous package and disable updates | `"$app" --rollback` |
| Turn off autostart | `"$app" --autostart off` |
| Remove the package and keep settings and recordings | `"$app" --uninstall` |

Before removal, turn off autostart and restart SteamVR to close the overlay. If you upgraded a manual installation, uninstalling restores the old executable with autostart disabled.

## Build from source

Use Linux or WSL with CMake 3.20+, Git, a C++17 compiler, Vulkan headers, Python 3.9+ and OpenSSL 3. For an offline build, pass `-DOPENVR_ROOT=/path/to/openvr` with SDK 2.15.6. Otherwise CMake fetches a pinned OpenVR revision.

```sh
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --parallel
ctest --test-dir build/native --output-on-failure
build/native/frameorec --self-test
```

Capture requires Python 3.9+, libyuv, FFmpeg with PulseAudio, AAC, libx264, the `fd` protocol and `setts` bitstream filter, FFprobe, `pactl` and `parec`. Iris requires `qcom-iris-encoder`, `v4l2-ctl` and `stdbuf`. Update verification requires OpenSSL 3. The recorder needs a V4L2 device named `SteamVR` with 1920 × 1080 RGB3 frames. Some Linux x64 and i686 PCs lack this source.

[Build and sign ARM64, x64 and i686 packages](docs/RELEASES.md) · [Third-party notices](NOTICE.md)
