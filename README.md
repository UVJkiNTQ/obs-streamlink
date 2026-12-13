[中文](https://github.com/UVJkiNTQ/obs-streamlink/blob/master/README_zh.md)

<div align="center">
  <h1><a href="https://github.com/UVJkiNTQ/obs-streamlink/" target="_blank">OBS-StreamLink (OBS 33 Fork)</a></h1>

![Language](https://img.shields.io/badge/language-c++-orange?style=flat-square)
![Build](https://img.shields.io/badge/build%20with-cmake-red?style=flat-square&logo=cmake)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-blue?style=flat-square&logo=windows)
![OBS](https://img.shields.io/badge/obs-33.x-brightgreen?style=flat-square)
![Python](https://img.shields.io/badge/python-3.12%20embedded-blue?style=flat-square)
![Streamlink](https://img.shields.io/badge/streamlink-8.6.3-brightgreen?style=flat-square)
[![License](https://img.shields.io/github/license/UVJkiNTQ/obs-streamlink?style=flat-square)](https://github.com/UVJkiNTQ/obs-streamlink/blob/master/LICENSE)

</div>

[OBS Studio](https://obsproject.com/) source plugin to receive livestreams directly using [Streamlink](https://streamlink.github.io/).

> **Fork Notice**: This repository is a maintained fork of [dd-center/obs-streamlink](https://github.com/dd-center/obs-streamlink) updated for **OBS Studio 33** and **Streamlink 8.x** on **Windows x64**.

## 📌 Fork Support Matrix & Changes

| Item | Status |
| --- | --- |
| **OBS Studio** | **OBS 33.x** (built & tested against OBS 33.0.3, using the OBS 33 `plugins/obs-streamlink/` layout) |
| **Platform** | **Windows x64** only (macOS / Linux are not supported) |
| **Bundled Runtime** | Embedded **Python 3.12** + **Streamlink 8.6.3** + **FFmpeg 5.1.2** (`avcodec-59`), no system Python required |
| **Hardware Decoding** | Supported (D3D11VA / DXVA2) with automatic fallback to software decoding |
| **Distribution** | Inno Setup EXE installer (`obs-streamlink-installer.exe`) & ZIP package (`obs-streamlink-obs33-windows-x64.zip`) |

### Key changes since upstream
- Ported to **OBS 33** and its plugin directory layout (`%ProgramData%\obs-studio\plugins\obs-streamlink` for installed OBS, `<OBS root>\plugins\obs-streamlink` for portable OBS).
- Upgraded the bundled runtime from Python 3.8 to **Python 3.12 + Streamlink 8.x**.
- Fixed hardware-decoding black screen (`sw_frame` unref before HW transfer), added HW-to-SW fallback, and fixed HW frame scaling.
- Fixed major memory leaks (16 MB `AVIOContext`/`read_buffer` leak per open/close, Python C API refcount leaks), `hide`/`restart` vs `read_packet` use-after-free races, and `obs_source_info` registration truncation (`icon_type`, `media_restart`, `media_stop`).
- Fixed saved stream definition loading, Studio Mode preview updates, restart hotkey behavior, and missing/garbled locale strings.
- Added automated GitHub Actions builds producing both an Inno Setup installer and a portable ZIP package.

## 👏 Screenshots

![Screenshot1](https://raw.githubusercontent.com/UVJkiNTQ/obs-streamlink/master/.github/img1.jpg)

![Screenshot2](https://raw.githubusercontent.com/UVJkiNTQ/obs-streamlink/master/.github/img2.jpg)

## 🌟 Features

- Broadcast using **ONLY OBS**. No Chrome, no webpage, no external stream relay, and no extra environment required.
- **Handy**: just provide the channel URL.
- **Isolated Audio**: livestream audio goes directly into OBS, allowing you to monitor or rebroadcast multiple streams simultaneously without capturing desktop audio.
- Powered by [**Streamlink**](https://streamlink.github.io/) and its [plugin ecosystem](https://streamlink.github.io/plugin_matrix.html).
- Supports custom Streamlink options (including proxies and platform-specific arguments) via JSON.
- Low CPU overhead using OBS's native media playback pipeline (with optional hardware decoding).

## 🔔 Requirements

- **Windows x64**
- **OBS Studio 33.x**
- No system Python installation is required (Python 3.12 and Streamlink are bundled).

## 💨 Install

Download from the [latest release](https://github.com/UVJkiNTQ/obs-streamlink/releases/latest):

- **Installer (recommended)**: run `obs-streamlink-installer.exe`. It detects your OBS Studio installation (standard or portable) and installs the plugin to the right OBS 33 plugin directory automatically.
- **ZIP package**: extract `obs-streamlink-obs33-windows-x64.zip` over `%ProgramData%\obs-studio` (for installed OBS) or over your portable OBS root folder (so that `plugins\obs-streamlink\obs-streamlink.dll` exists).

## 🛠 Building (Windows)

A GitHub Actions workflow (`.github/workflows/build-windows.yml`) builds the plugin on `windows-2022`. Push to `master` or trigger the workflow manually to produce:

- `obs-streamlink-windows-x64-dll` – the plugin DLL only.
- `obs-streamlink-obs33-windows-x64` – ready-to-use OBS 33 ZIP package (`plugins/obs-streamlink/` with Python 3.12, Streamlink 8.6.3, and FFmpeg 5.1.2).
- `obs-streamlink-obs33-windows-x64-installer` – Inno Setup EXE installer (`obs-streamlink-installer.exe`).

The workflow fetches OBS 33 headers from the `obs-studio` git tag, generates `obs.lib`/`w32-pthreads.lib` from the official OBS 33 release, and links against FFmpeg 5.1.2 from `obs-deps` (`avcodec-59`).

## 👉 Usage

- Add a `Streamlink Source` to your scene.
- Paste your channel URL and click `Refresh Definitions`. Configure HTTP/HTTPS proxy under Advanced Settings if needed.
- Choose a stream definition (or leave the default `best`) and click OK.
- For custom Streamlink arguments, enter a JSON object in **Streamlink options**, e.g. `{"http-cookies": "Foo: Bar"}`.
- To add custom Streamlink plugins, place `.py` files in the bundled `streamlink/plugins` directory:
  - Installed OBS: `%ProgramData%\obs-studio\plugins\obs-streamlink\data\Python312\Lib\site-packages\streamlink\plugins`
  - Portable OBS: `<OBS root>\plugins\obs-streamlink\data\Python312\Lib\site-packages\streamlink\plugins`
  (`plugin-dirs` Streamlink option is not supported.)

## 💬 Bugs & Issues

Feel free to [open an issue](https://github.com/UVJkiNTQ/obs-streamlink/issues/new). When reporting playback issues, please attach the OBS log containing lines starting with `MP:` and `[Streamlink Source]`.

## 💻 Contributions

PRs are welcome! Upstream credit goes to [dd-center/obs-streamlink](https://github.com/dd-center/obs-streamlink).

## ⚠ License

GPL-v3.0
