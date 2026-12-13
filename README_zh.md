[English](https://github.com/UVJkiNTQ/obs-streamlink/blob/master/README.md)

<div align="center">
  <h1><a href="https://github.com/UVJkiNTQ/obs-streamlink/" target="_blank">OBS-StreamLink (OBS 33 Fork)</a></h1>

![语言](https://img.shields.io/badge/%E8%AF%AD%E8%A8%80-c++-orange?style=flat-square)
![构建使用](https://img.shields.io/badge/%E6%9E%84%E5%BB%BA%E4%BD%BF%E7%94%A8-cmake-red?style=flat-square&logo=cmake)
![平台](https://img.shields.io/badge/%E5%B9%B3%E5%8F%B0-Windows%20x64-blue?style=flat-square&logo=windows)
![OBS](https://img.shields.io/badge/obs-33.x-brightgreen?style=flat-square)
![Python](https://img.shields.io/badge/python-3.12%20%E5%86%85%E7%BD%AE-blue?style=flat-square)
![Streamlink](https://img.shields.io/badge/streamlink-8.6.3-brightgreen?style=flat-square)
[![许可](https://img.shields.io/github/license/UVJkiNTQ/obs-streamlink?style=flat-square)](https://github.com/UVJkiNTQ/obs-streamlink/blob/master/LICENSE)

</div>

使用 [Streamlink](https://streamlink.github.io/) 直接拉取直播流的 [OBS Studio](https://obsproject.com/) 来源插件。

> **Fork 说明**：本仓库基于 [dd-center/obs-streamlink](https://github.com/dd-center/obs-streamlink) 维护，针对 **OBS Studio 33** 与 **Streamlink 8.x**（**Windows x64**）进行了适配与稳定性修复。

## 📌 Fork 支持情况与更新内容

| 项目 | 支持情况 |
| --- | --- |
| **OBS Studio** | **OBS 33.x**（基于 OBS 33.0.3 编译测试，采用 OBS 33 新的 `plugins/obs-streamlink/` 目录结构） |
| **支持平台** | 仅支持 **Windows x64**（暂不支持 macOS / Linux） |
| **内置运行时** | 内置 **Python 3.12** + **Streamlink 8.6.3** + **FFmpeg 5.1.2**（`avcodec-59`），无需系统安装 Python |
| **硬件解码** | 支持 D3D11VA / DXVA2 硬件解码，失败时自动回退至软件解码 |
| **发布形式** | 提供 Inno Setup 安装包（`obs-streamlink-installer.exe`）和绿色解压包（`obs-streamlink-obs33-windows-x64.zip`） |

### 相对上游的主要改动
- 适配 **OBS 33** 及新的插件目录规范（安装版位于 `%ProgramData%\obs-studio\plugins\obs-streamlink`，便携版位于 `<OBS根目录>\plugins\obs-streamlink`）。
- 内置运行环境从 Python 3.8 升级至 **Python 3.12 + Streamlink 8.x**。
- 修复开启硬件解码时的黑屏问题（硬件帧传输前正确释放 `sw_frame`），增加硬件解码失败自动回退软解及硬件帧缩放修复。
- 修复多项内存泄漏与稳定性问题（每次开关流 16 MB `AVIOContext`/`read_buffer` 泄漏、Python C API 引用计数泄漏、隐藏/重启与拉流线程的竞态崩溃、`obs_source_info` 注册截断导致图标与媒体控制回调失效等）。
- 修复已保存清晰度设置重启失效、工作室模式预览更新、重启热键触发两次以及中英文本地化缺失/乱码问题。
- 新增 GitHub Actions 自动构建工作流，直接产出 EXE 安装程序与 ZIP 压缩包。

## 👏 截图

![Screenshot1](https://raw.githubusercontent.com/UVJkiNTQ/obs-streamlink/master/.github/img1.jpg)

![Screenshot2](https://raw.githubusercontent.com/UVJkiNTQ/obs-streamlink/master/.github/img2.jpg)

## 🌟 功能

- **只使用 OBS 即可开始转播。** 无需 Chrome、无需网页、无需额外推流转发器、无需配置 Python 环境。
- **一步上手**：只需粘贴直播间链接即可使用。
- **音频隔离**：直播流音频直接输出到 OBS，不影响系统其他软件声音，支持同时转播多个直播并通过 OBS 音频监听收听。
- 使用 [**Streamlink**](https://streamlink.github.io/) 解析直播源，支持丰富的 [平台插件](https://streamlink.github.io/plugin_matrix.html)。
- 支持通过 JSON 配置自定义 Streamlink 选项与代理设置。
- 复用 OBS 原生媒体播放管线并支持硬件解码，CPU 占用低。

## 🔔 系统需求

- **Windows x64**
- **OBS Studio 33.x**
- 插件已内置 Python 3.12 与 Streamlink，无需系统单独安装 Python。

## 💨 安装

前往 [Releases 页面](https://github.com/UVJkiNTQ/obs-streamlink/releases/latest) 下载最新版本：

- **安装程序（推荐）**：下载并运行 `obs-streamlink-installer.exe`，安装程序会自动识别安装版或便携版 OBS 路径并安装到对应的 OBS 33 插件目录。
- **ZIP 解压包**：下载 `obs-streamlink-obs33-windows-x64.zip`，安装版 OBS 解压覆盖到 `%ProgramData%\obs-studio`，便携版 OBS 解压覆盖到 OBS 根目录（确保存在 `plugins\obs-streamlink\obs-streamlink.dll`）。

## 👉 使用

- 在场景中添加一个 `Streamlink 源`。
- 将直播间地址粘贴到属性窗口中，点击 `刷新分辨率列表`。如有需要，展开高级设置配置 HTTP/HTTPS 代理。
- 选择清晰度（或保留默认的 `best`）并点击确定。
- 如需自定义 Streamlink 参数，可在 **自定义Streamlink选项** 中填写 JSON 对象，例如：`{"http-cookies": "Foo: Bar"}`。
- 如需添加自定义 Streamlink 插件，请将 `.py` 文件放入内置运行时的 `streamlink\plugins` 目录：
  - 安装版 OBS：`%ProgramData%\obs-studio\plugins\obs-streamlink\data\Python312\Lib\site-packages\streamlink\plugins`
  - 便携版 OBS：`<OBS根目录>\plugins\obs-streamlink\data\Python312\Lib\site-packages\streamlink\plugins`
  （不支持 `plugin-dirs` 选项。）

## 💬 BUG 和问题反馈

欢迎在 [Issues](https://github.com/UVJkiNTQ/obs-streamlink/issues/new) 中反馈问题。如遇播放或黑屏问题，请附上 OBS 日志中以 `MP:` 和 `[Streamlink Source]` 开头的日志行。

## 💻 贡献

欢迎提交 PR。原始项目归功于 [dd-center/obs-streamlink](https://github.com/dd-center/obs-streamlink)。

## ⚠ 许可

GPL-v3.0
