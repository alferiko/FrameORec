# <img src="recorder/ui/icon.png" width="36" height="36" alt=""> FrameORec

[Русский](README.md) · **English** · [Latest release](https://github.com/alferiko/FrameORec/releases/latest) · [Release guide](docs/RELEASES.md)

**Record VR gameplay on Steam Frame from your wrist.** FrameORec is a SteamVR overlay that captures the full mirror on the headset, including game audio and an optional microphone. Start or stop recording, mute your mic and check free space without leaving the game. The interface supports English, Russian and German.

**Download** · [Windows installer for Steam Frame](https://github.com/alferiko/FrameORec/releases/latest/download/FrameORec-Install-from-Windows.zip) · [Steam Frame ARM64 package](https://github.com/alferiko/FrameORec/releases/latest/download/FrameORec-SteamFrame-arm64.pyz)

<p align="center">
  <img src="docs/wrist-active-en.png" width="460" alt="Wrist panel during capture showing time, CPU load, temperature, free space, Stop and microphone controls">
</p>

## Install on Steam Frame

### From a Windows PC

1. Wake the headset, start SteamVR and finish any current recording. The PC needs the Windows OpenSSH client and SSH access to the headset.
2. [Download the Windows ZIP](https://github.com/alferiko/FrameORec/releases/latest/download/FrameORec-Install-from-Windows.zip), extract the entire archive and run **`Install.cmd`** from the extracted folder.
3. Press Enter for `steamos@frame` or enter an address such as `steamos@192.0.2.10` with your headset's IP. A saved SSH alias works too.
4. Restart SteamVR and open **Steam → FrameORec**. Look for the white F with a red dot.

The installer verifies the checksum, transfers the package over SSH and enables SteamVR autostart. No compiler or Python installation is needed on the PC. The headset installation runs as your normal user.

### Directly on the headset

Download [FrameORec-SteamFrame-arm64.pyz](https://github.com/alferiko/FrameORec/releases/latest/download/FrameORec-SteamFrame-arm64.pyz) to the headset, start SteamVR and run this command from the folder containing the package.

```sh
python3 FrameORec-SteamFrame-arm64.pyz
```

Restart SteamVR. Add `--no-register` to install without registering the overlay. If SteamVR was unavailable, start it and retry registration with `~/.local/share/FrameORec/frameorec --autostart on`.

[Linux x64 and i686 packages](https://github.com/alferiko/FrameORec/releases/latest) require a compatible SteamVR V4L2 mirror. See the [package guide](docs/RELEASES.md) for checksums and offline installation.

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

**Capture area.** FrameORec records the full SteamVR mirror. On the tested Steam Frame it is a 16∶9 image. The REC indicator appears in both eyes 28.4° above center, above the tested mirror boundary. Changes in field of view can move the boundary. Menus and the wrist panel can appear inside the recorded area. FrameORec does not open headset cameras.

**Storage.** The MP4 needs roughly as much additional space as the MKV. Choose **MKV only** to save space. Recording stops with a 256 MiB reserve. Check for a recoverable MKV after interruption. Cancelling before REC removes the aborted output.

## Update and uninstall

Fresh installs from [GitHub Releases](https://github.com/alferiko/FrameORec/releases/latest) check for updates in the background on launch, at most once a day. The launcher verifies the Ed25519 signature, SHA-256 and architecture and runs a self-test. A new version takes effect at the next launch. Recordings and preferences stay on your device.

An existing installation keeps its update source. To switch from a local build to GitHub or check immediately, run these commands on the headset.

```sh
app="$HOME/.local/share/FrameORec/frameorec"
"$app" --source alferiko/FrameORec
"$app" --update
```

You can also run `Install.cmd` from the latest ZIP. It preserves language and wrist calibration in `~/.config/FrameORec`. For [offline updates](docs/RELEASES.md), use a directory the headset can read.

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

---

<p align="center">
  <img src="docs/ai-en.svg" alt="Developed with AI assistance">
</p>
