# MicaTune 项目手册

> 文档基准日期：2027-01-03
> 当前已发布运行版本：`0.1.0`（正式版）
> 当前迁移目标：`0.2.0`（纯 C++ / 无 .NET）
> 当前源码里程碑：`v0.2.0-alpha.1` 已完成（AppCore 基础切片，无分发产物）

本文档是 MicaTune 的全量工程手册，记录当前代码的真实行为、架构、数据格式、构建方式、设计决策、验证记录、已知限制和维护方法。`README.md` 是快速入口，本手册是项目的事实基线。

---

## 目录

1. [项目概览](#1-项目概览)
2. [当前功能清单](#2-当前功能清单)
3. [技术栈与环境](#3-技术栈与环境)
4. [仓库结构](#4-仓库结构)
5. [总体架构](#5-总体架构)
6. [应用启动与关闭流程](#6-应用启动与关闭流程)
7. [界面结构与视觉规范](#7-界面结构与视觉规范)
8. [交互行为](#8-交互行为)
9. [播放引擎与队列规则](#9-播放引擎与队列规则)
10. [音乐库服务](#10-音乐库服务)
11. [封面缓存](#11-封面缓存)
12. [主题、Mica 与标题栏](#12-主题mica-与标题栏)
13. [数据目录与持久化格式](#13-数据目录与持久化格式)
14. [日志与错误处理](#14-日志与错误处理)
15. [核心类与接口速查](#15-核心类与接口速查)
16. [构建、运行与发布产物](#16-构建运行与发布产物)
17. [开发与调试指南](#17-开发与调试指南)
18. [测试与验证记录](#18-测试与验证记录)
19. [已知限制与技术债](#19-已知限制与技术债)
20. [设计决策记录](#20-设计决策记录)
21. [演进历史](#21-演进历史)
22. [常见问题](#22-常见问题)
23. [高优先级工程路线与后续建议](#23-高优先级工程路线与后续建议)
24. [许可证与第三方声明](#24-许可证与第三方声明)

---

## 1. 项目概览

MicaTune 是一个面向 Windows 的本地音频播放器，使用纯 WinUI 3、XAML 和 C# 实现。

当前版本的核心定位：

- 只播放本机音频文件，不上传、不下载、不联网。
- 以 Windows 11 原生应用观感为目标。
- 使用 Windows 系统播放器和系统媒体控件处理音频。
- 使用 `NavigationView`、`ListView`、`AutoSuggestBox`、`ContentDialog`、`InfoBar`、`Slider` 等原生控件。
- 使用 `MicaBackdrop`、系统强调色和 Fluent 主题资源。
- 界面文案为简体中文。
- 当前只支持 Windows x64。

项目不是：

- 在线音乐平台。
- 音乐库标签编辑器。
- 音频转码器。
- 视频播放器。
- 需要 WebView2 页面承载前端的混合应用。

---

## 2. 当前功能清单

### 2.1 音乐库

- 通过系统文件选择器一次选择多个音频文件。
- 通过系统文件夹选择器递归添加音乐文件夹。
- 支持把一个或多个文件、文件夹拖入主窗口。
- 自动去重。
- 支持搜索歌曲标题、文件名、相对路径和格式。
- 支持从列表移除单首歌曲。
- 支持通过确认对话框清空整个音乐库。
- 不复制源音频文件，不删除源音频文件。
- 启动时自动移除已经不存在的源文件。
- 启动时移除不在当前硬性白名单中的曲目条目及对应封面缓存，但不删除源文件。

当前硬性放行的扩展名：

```text
.mp3
.flac
.wav
.m4a
.aac
```

白名单依据 Microsoft Learn《Supported codecs》中 Windows 随附音频 codec/format 支持表：`.mp3` 对应 MPEG-3/MP3，`.flac` 对应 FLAC，`.wav` 对应 RIFF/WAV，`.m4a` 对应 MPEG-4 音频（AAC-LC/ALAC 等），`.aac` 对应 ADTS/AAC。应用不做运行时编解码器探测，也不依据设备额外安装的编解码器动态放行格式。

`.ogg` 与 `.opus` 不在 Windows 随附音频格式支持表中，当前硬性禁用：文件选择器、文件夹扫描、拖放/新增和启动恢复都会拒绝或清理这些格式。即使在个别设备上安装额外编解码器后可以播放，当前版本也不会放行。实际文件仍可能因损坏、编码配置或本机媒体组件状态而触发 `MediaFailed`。

### 2.2 播放控制

- 播放、暂停。
- 上一首、下一首。
- 拖动进度条跳转。
- 音量滑块。
- 静音按钮中的扬声器图标使用 Windows 内置矢量字形，在静音、一档、二档、三档间直接切换；不播放动画，不改变高光、明暗或缩放。
- 鼠标悬停在静音按钮（音量图标）或音量滑块控件上时，可用滚轮调节音量：向上增加、向下降低；每档步长来自 `autoexec.cfg` 的 `volume_wheel_step_percent`（默认 `2`，0 表示禁用）。
- 静音、取消静音。
- 列表循环、单曲循环、顺序播放。
- 随机播放。
- 双击式行为不存在；单击列表行即切歌并播放。
- “播放全部”会从队列第一首开始播放。
- 当前歌曲播放结束后自动切歌。

### 2.3 队列规则

- 播放队列就是音乐库的完整歌曲集合。
- 搜索只过滤界面中可见的歌曲，不改变实际队列顺序。
- 上一首、下一首基于完整队列，不基于搜索结果。
- 顺序模式到达队尾时停止。
- 列表循环到达队尾后回到第一首。
- 单曲循环会在当前歌曲结束后重新播放。
- 随机模式在未播放候选中选择，并维护当前会话内的随机历史。

### 2.4 封面

- 歌曲加入或用户主动切歌时，在后台读取封面；启动恢复音乐库时只读取已持久化的封面缓存。
- 缓存位于 `cache/covers/`，文件名为曲目 TrackID，保存系统缩略图的原始字节。
- 启动阶段缓存未命中时直接保留回退图标，不调用 Shell 缩略图提供程序；新导入或用户主动选择/切歌时缓存未命中，才使用 Windows `StorageFile.GetThumbnailAsync(ThumbnailMode.MusicView, ...)` 并在解码成功后写入缓存。
- 解码后的 `BitmapImage` 挂到进程内 `TrackItem.CoverImage`；磁盘缓存文件跨重启持久化。
- 移除歌曲、清空音乐库或启动恢复时清理已失联曲目，会同步删除对应封面缓存；尚未实现全目录孤儿扫描或源文件修改时间失效。
- 无封面时：
  - 列表行显示音乐图标。
  - 底部栏显示标题首字母。
  - “正在播放”页显示标题首字母或音乐图标。

### 2.5 外观与窗口

- 侧栏底部提供“设置”选项卡；原侧栏“外观”和“关于”入口均迁入设置页。
- “设置 → 外观”页面包含：
  - **选择模式**：`ComboBox`，顺序为“跟随系统”、“深色”、“浅色”。
  - **透明效果**：`ToggleSwitch`，副标题“取决于 Windows 是否启用了「透明效果」”。系统关闭透明效果时开关强制为关且禁用，同时 MicaTune 使用纯色背景；系统启用时允许用户开关 MicaTune 的 Mica 透明效果。
  - **主题色**：“跟随系统”选项加 36 个 Windows 11 预设颜色；手动选择后即时覆盖 MicaTune 的强调色画刷，按钮、导航指示、滑块、开关等同步变色。
- Mica 窗口背景；关闭透明效果时回退到 Fluent 纯色窗口背景。
- 自定义 XAML 标题栏：应用图标、名称、系统最小化/最大化/关闭按钮。
- 标题栏按钮颜色随实际主题切换。
- 窗口尺寸变化时自动切换紧凑导航和紧凑播放栏。

### 2.6 状态恢复

持久化拆分为两个固定职责的文件：

- `cache/playback-states.cfg`：当前曲目 ID、当前播放位置（秒）。
- `userdata/config/autoexec.cfg`：循环模式、随机播放开关、音量、静音状态、音量滚轮步长百分比、外观模式、透明效果偏好、手动主题色（为空时跟随系统）。

应用重启后恢复上述状态，但不会自动发声，恢复为暂停状态。

### 2.7 系统集成

- `MediaPlayer.SystemMediaTransportControls`。
- 更新系统媒体的标题、艺术家和专辑字段。
- 向系统报告播放/暂停状态。
- 处理系统媒体控制器的上一首、下一首命令。
- 使用 Windows App SDK `AppInstance` 保持单实例运行；再次启动时将激活转发到已有主窗口并唤起窗口。
- 支持文件关联和命令行 `%1` 文件打开：兼容 `Launch`、`CommandLineLaunch`、`File` 激活及启动命令行，校验文件存在且扩展名属于 `.mp3/.flac/.wav/.m4a/.aac` 后，将文件加入音乐库、选中并立即播放。
- 安装器通过 ProgID、扩展名 `OpenWithProgids` 和 `Capabilities` 注册上述五种格式；不写入扩展名默认值，不覆盖 Windows 用户选择，并在安装完成页提供打开 `ms-settings:defaultapps` 的选项。

当前系统媒体元数据固定为：

```text
Title: 当前曲目标题
Artist: 本地音乐
AlbumTitle: 文件扩展名，例如 FLAC
```

### 2.8 关于与开放源代码许可

- 侧栏底部“设置”页提供“关于”和“外观”两个入口。
- 关于页显示应用图标、名称、`Version 0.1.0`、`Copyright 2026 MRG0721` 和 Apache-2.0 范围；名称下不显示产品说明。
- 关于页顶部提供返回设置按钮。
- “开放源代码许可”入口打开应用内许可页。
- “在 Github 上查看”入口使用系统默认浏览器打开 `https://github.com/MRG0721/MicaTune`，URL 不显示在界面上。
- 许可页提供 17 个离线许可/声明文档：
  - MicaTune Apache-2.0 全文与 NOTICE。
  - Microsoft .NET Runtime 11.0.1 的 MIT 许可证与第三方声明。
  - Windows App SDK、WinUI、Windows ML Runtime、WebView2、Windows SDK BuildTools、System.Numerics.Tensors 等许可证和第三方声明。
- 其中 16 项来自程序集嵌入资源，另 1 项 Windows SDK BuildTools / SDK.NET.Ref 许可参考为 `LicenseRegistry` 内联文本；离线可查看，不依赖发布目录中的外部文本或网络。
- 后续新增许可时，只需在 `LicenseRegistry.Documents` 中注册并加入嵌入资源。

### 2.9 水印叠加层

- 在完整应用界面之上叠加一层 `testing` 水印，不拦截鼠标或键盘操作。
- 文本按向上倾斜 45° 排列成行，奇数行水平错开半格，并随窗口尺寸重新计算覆盖范围。
- 使用主题第三级文本画刷与 `0.18` 不透明度，适配浅色和深色主题。
- 水印是测试专用标记，必须与程序本体严格隔离，不得污染程序业务代码。
- 水印样式、排布、尺寸、挂载辅助全部封装在独立 `Controls/WatermarkOverlay` 组件中；`MainWindow.xaml` 不引用水印，`MainWindow.xaml.cs` 仅保留受 `#if WATERMARK_ENABLED` 保护的最小挂载调用。
- 水印根据应用版本自动决定：`Version` 带预发布后缀（如 `-alpha.n`、`-beta.n`、`-rc.n`）时编译，正式稳定版本不编译；该行为与 Debug/Release 配置无关。
- `/p:EnableWatermark=true|false` 仅用于本地诊断，不得用于给正式稳定版强制附带水印。

---

## 3. 技术栈与环境

### 3.1 应用技术栈

| 项目 | 值 |
|---|---|
| 语言 | C# `LangVersion=latest`；C++20 原生配置、存储与播放引擎核心 |
| C++ 运行库 | MSVC 静态 C/C++ 运行库；Debug `/MTd`，Release `/MT` |
| C++20 模块化策略 | 模块优先：可复用 C++ 库/领域边界统一采用 C++20 命名模块并编译进静态库；当前 `Config.Core` 已为 `micatune.config`，`Runtime`/`Engine.Core`/`AppCore` 公共边界列入后续模块化收口，新 AppCore 切片直接使用模块。C ABI、外部 WinRT/SDK/FFmpeg 适配器、可执行入口和测试驱动保持非模块边界 |
| UI | WinUI 3 / XAML |
| 目标框架 | `net11.0-windows10.0.26100.0` |
| 最低平台版本 | `10.0.19041.0` |
| 架构 | x64 |
| 运行时标识符 | `win-x64` |
| 应用模型 | 非打包桌面应用，`WindowsPackageType=None` |
| 应用图标 | `res/MicaTune.ico`（16–256 px，32-bit）；嵌入可执行文件并作为窗口/标题栏资源携带 |
| Windows App SDK | `2.7.2`，自包含 |
| Windows SDK Build Tools | `10.0.28000.3231` |
| MSIX 工具 | 关闭，`EnableMsixTooling=false` |
| 音频引擎 | `Windows.Media.Playback.MediaPlayer` |
| 当前运行播放引擎 | `MicaTune.Engine`，纯 C# `net11.0` 类库 |
| C++ 播放引擎迁移核心 | `MicaTune.Engine.Core`，纯 C++20 静态库；第一阶段尚未接入当前 C# 运行链路 |
| C++ 通用运行时基础 | `MicaTune.Runtime`，纯 C++20 静态库；提供执行器、有界任务池、取消/任务生命周期和 `Error`/`Result<T>`，尚未接入当前 C# 运行链路 |
| C++ AppCore 基础 | `MicaTune.AppCore`，纯 C++20 静态库；提供三套 CFG 的领域模型与映射、`IConfigStore` 事务门面、曲库生命周期、偏好与播放协调、可注入时钟及按作用域去重的结构化保存失败，尚未接入当前 C# 运行链路 |
| C++/WinRT 媒体契约探针 | `MicaTune.MediaPlayer.Probe`，独立 C++20/C++/WinRT 控制台验证工程；直接验证 `MediaPlayer`/SMTC 与 `IPlaybackBackend`，不接入当前 C# 运行链路 |
| 原生持久化核心 | `MicaTune.Config.Core`（静态库、C++20 module）、`MicaTune.Config.Native`（C ABI DLL）、`MicaTune.Storage.Native`（事务 I/O DLL） |
| 状态存储 | 命令式 CFG，经 C++20 `MicaTune.Config.Core`/`MicaTune.Config.Native` 解析与序列化，由 `MicaTune.Storage.Native` 事务读写；`autoexec.cfg`/`playback-states.cfg` 为 v1，`library.cfg` 为 v2；旧结构化 JSON 与旧 schema 不读取、不迁移 |
| 封面读取 | Windows 音乐缩略图接口 |
| 第三方标签解析库 | 当前没有 |
| Web 前端 | 当前没有 |

项目本身没有设置 `.NET SelfContained=true`。`WindowsAppSDKSelfContained=true` 只表示 Windows App SDK 运行时随普通构建输出复制；运行机器仍需具备与目标框架匹配的 .NET 运行时。便携发布脚本会在 `Publish` 阶段显式设置 `SelfContained=true`，把 .NET 11 Runtime 一并放入分发目录。

所有自编 C++ 项目（包括原生模块、C++20 引擎、Runtime、AppCore、C++/WinRT 前端和 C++ 自动化测试）统一使用 MSVC 静态 C/C++ 运行库：Debug 为 `/MTd`（`MultiThreadedDebug`），Release 为 `/MT`（`MultiThreaded`），不依赖另行安装的 VC++ Runtime。实现优先使用 C++20 标准库；只有操作系统集成确实需要时才使用 Win32、WinRT、C++/WinRT 和 Windows App SDK 等官方接口。尽量不引入第三方库；确需引入时，优先选择能以 `/MT` 编译的源码或静态库。Windows App SDK、WinUI 和 Windows 系统组件属于不可重编的平台二进制，仍按各自默认运行库分发，但不得与本项目自编代码跨 ABI 传递 CRT 所有权对象。

C++20 模块化采用 D-028 的“模块优先”基本路线：凡适合作为可复用 C++ 库或领域接口的内容，一律使用 C++20 命名模块并编译进静态库，不长期维护模块接口与公开头文件双份声明；C ABI、外部 SDK/WinRT 适配器、可执行入口和测试驱动保留非模块边界。具体规则见 17.9。

### 3.2 审计时本机环境

- .NET SDK：`11.0.101`
- MSBuild：Visual Studio 2026 `18.13.2`
- C++：MSVC `14.52.37025`，平台工具集 `v145`
- Windows SDK Include：`10.0.26100.0`
- 当前机器系统强调色为绿色；MicaTune 默认跟随系统，并支持在“设置 → 外观”中手动覆盖。

### 3.3 构建配置

`MicaTune.App.csproj` 关键属性：

```xml
<OutputType>WinExe</OutputType>
<TargetFramework>net11.0-windows10.0.26100.0</TargetFramework>
<TargetPlatformMinVersion>10.0.19041.0</TargetPlatformMinVersion>
<RootNamespace>MicaTune</RootNamespace>
<AssemblyName>MicaTune</AssemblyName>
<Version>0.1.0</Version>
<InformationalVersion>$(Version)</InformationalVersion>
<Platforms>x64</Platforms>
<PlatformTarget>x64</PlatformTarget>
<RuntimeIdentifier>win-x64</RuntimeIdentifier>
<ApplicationIcon>..\..\res\MicaTune.ico</ApplicationIcon>
<UseWinUI>true</UseWinUI>
<WindowsPackageType>None</WindowsPackageType>
<WindowsAppSDKSelfContained>true</WindowsAppSDKSelfContained>
<EnableMsixTooling>false</EnableMsixTooling>
<Nullable>enable</Nullable>
<ImplicitUsings>enable</ImplicitUsings>
<NuGetAudit>false</NuGetAudit>
<EnableWatermark Condition="'$(EnableWatermark)' == ''">$([System.String]::Copy('$(Version)').Contains('-'))</EnableWatermark>
```

说明：

- `NuGetAudit=false` 是为了在受限网络环境中避免还原时持续访问 NuGet 漏洞源。
- `<InformationalVersion>` 直接引用 `$(Version)`，因此关于页显示版本与预发布水印判断保持一致；`AssemblyVersion`/`FileVersion` 仍按发布策略单独维护。
- `EnableWatermark` 未由外部指定时，根据 `Version` 是否包含 `-` 自动计算：`0.1.0-alpha.10`、`0.3.0-beta.3`、`1.2.0-rc.2` 启用，`0.1.0`、`0.2.0` 等稳定版本禁用。
- 可在命令行用 `/p:EnableWatermark=true` 强制启用，或用 `/p:EnableWatermark=false` 强制禁用；这类覆盖仅限本地诊断，正式稳定版不得强制启用。
- 仅 `EnableWatermark=true` 时定义 `WATERMARK_ENABLED`，并保留 `Controls/WatermarkOverlay.xaml(.cs)` 的 `Page`/`Compile` 项；禁用时会移除这两个构建项。
- `ApplicationIcon` 将 `res/MicaTune.ico` 嵌入 `MicaTune.exe`，供资源管理器、快捷方式和文件关联图标使用；同一文件以 `MicaTune.ico` 复制到构建与发布根目录，供 `AppWindow.SetIcon`、自定义标题栏和关于页加载。
- 项目没有显式 `Microsoft.Web.WebView2` 包引用；输出目录中的 `WebView2Loader.dll` 是 Windows App SDK/WinUI 依赖链的传递产物，应用当前不使用 WebView。
- `app.manifest` 启用 `PerMonitorV2` DPI 感知和长路径感知。

---

## 4. 仓库结构

当前包含 67 个 C#/XAML 应用与引擎源码文件（其中水印组件的 2 个文件仅在 `EnableWatermark=true` 时参与编译），另有 6 个 C++20 项目、8 套自动化测试程序和 2 个独立 C++/WinRT 验证工程（WinUI 3 最小验证、MediaPlayer/SMTC 契约探针）：

```text
MicaTune/
├─ MicaTune.sln
├─ README.md
├─ HANDBOOK.md
├─ LICENSE
├─ NOTICE
├─ THIRD-PARTY-NOTICES/
├─ res/
│  └─ MicaTune.ico
├─ .editorconfig
├─ .gitignore
├─ .gitattributes
├─ packaging/
│  └─ MicaTune.iss
├─ scripts/
│  └─ Package-Portable.ps1
├─ tests/
│  ├─ MicaTune.App.Config.Tests/
│  ├─ MicaTune.Config.Tests/
│  ├─ MicaTune.Config.Native.Tests/
│  ├─ MicaTune.Engine.Core.Tests/
│  ├─ MicaTune.Engine.Tests/
│  ├─ MicaTune.AppCore.Tests/
│  ├─ MicaTune.MediaPlayer.Probe/
│  ├─ MicaTune.Runtime.Tests/
│  ├─ MicaTune.Storage.Tests/
│  └─ MicaTune.WinUI.Validation/
└─ src/
   ├─ MicaTune.App/
   │  ├─ MicaTune.App.csproj
   │  ├─ app.manifest
   │  ├─ App.xaml
   │  ├─ App.xaml.cs
   │  ├─ MainWindow.xaml
   │  ├─ MainWindow.xaml.cs
   │  ├─ Controls/
   │  │  ├─ PlayerBar.xaml
   │  │  ├─ PlayerBar.xaml.cs
   │  │  ├─ WatermarkOverlay.xaml
   │  │  └─ WatermarkOverlay.xaml.cs
   │  ├─ Models/
   │  │  ├─ AccentColorOption.cs
   │  │  ├─ AccentColorPalette.cs
   │  │  ├─ AppPlaybackState.cs
   │  │  ├─ AppPreferences.cs
   │  │  ├─ AppThemeMode.cs
   │  │  ├─ ConfigArgument.cs
   │  │  ├─ ConfigCommand.cs
   │  │  ├─ ConfigDiagnostic.cs
   │  │  ├─ ConfigDocument.cs
   │  │  ├─ LicenseDocument.cs
   │  │  ├─ LicenseDocumentView.cs
   │  │  ├─ LibraryRoot.cs
   │  │  ├─ LibraryState.cs
   │  │  ├─ TrackEntry.cs
   │  │  ├─ TrackItem.cs
   │  │  └─ UserNotification.cs
   │  ├─ Properties/
   │  │  └─ AssemblyInfo.cs
   │  ├─ Resources/
   │  │  └─ ControlStyles.xaml
   │  ├─ Services/
   │  │  ├─ ActivationFileResolver.cs
   │  │  ├─ AppLog.cs
   │  │  ├─ AppPaths.cs
   │  │  ├─ AppPreferencesConfigMapper.cs
   │  │  ├─ ConfigFileTransaction.cs
   │  │  ├─ CoverCacheService.cs
   │  │  ├─ LibraryConfigMapper.cs
   │  │  ├─ LibraryService.cs
   │  │  ├─ LicenseRegistry.cs
   │  │  ├─ PathContainment.cs
   │  │  ├─ Native/
   │  │  │  ├─ ConfigNativeApi.cs
   │  │  │  ├─ ConfigNativeClient.cs
   │  │  │  ├─ StorageNativeApi.cs
   │  │  │  └─ StorageNativeClient.cs
   │  │  ├─ PlaybackStateConfigMapper.cs
   │  │  ├─ PlaybackService.cs
   │  │  ├─ PlaybackStateService.cs
   │  │  └─ PreferencesService.cs
   │  ├─ ViewModels/
   │  │  ├─ AppearanceState.cs
   │  │  ├─ CoverScheduler.cs
   │  │  ├─ LibraryTrackCollection.cs
   │  │  ├─ PlaybackCoordinator.cs
   │  │  └─ PlayerViewModel.cs
   │  └─ Views/
   │     ├─ AboutPage.xaml
   │     ├─ AboutPage.xaml.cs
   │     ├─ AppearancePage.xaml
   │     ├─ AppearancePage.xaml.cs
   │     ├─ LibraryPage.xaml
   │     ├─ LibraryPage.xaml.cs
   │     ├─ LicensesPage.xaml
   │     ├─ LicensesPage.xaml.cs
   │     ├─ NowPlayingPage.xaml
   │     ├─ NowPlayingPage.xaml.cs
   │     ├─ SettingsPage.xaml
   │     └─ SettingsPage.xaml.cs
   ├─ MicaTune.Config.Core/
   │  ├─ MicaTune.Config.Core.vcxproj
   │  └─ micatune.config.ixx
   ├─ MicaTune.Config.Native/
   │  ├─ MicaTune.Config.Native.vcxproj
   │  ├─ MicaTune.Config.Native.cpp
   │  └─ include/
   │     └─ MicaTune.Config.Native.h
   ├─ MicaTune.Runtime/
   │  ├─ MicaTune.Runtime.vcxproj
   │  ├─ cancellation.cpp
   │  ├─ executor.cpp
   │  ├─ task_lifetime.cpp
   │  ├─ task_pool.cpp
   │  └─ include/
   │     └─ micatune/
   │        └─ runtime/
   │           ├─ cancellation.h
   │           ├─ error.h
   │           ├─ executor.h
   │           ├─ result.h
   │           ├─ runtime.h
   │           ├─ task_lifetime.h
   │           └─ task_pool.h
   ├─ MicaTune.Storage.Native/
   │  ├─ MicaTune.Storage.Native.vcxproj
   │  ├─ MicaTune.Storage.Native.cpp
   │  └─ include/
   │     └─ MicaTune.Storage.Native.h
   ├─ MicaTune.AppCore/
   │  ├─ MicaTune.AppCore.vcxproj
   │  ├─ config_facade.cpp
   │  ├─ library_mapper.cpp
   │  ├─ library_service.cpp
   │  ├─ mapping_utils.h
   │  ├─ path_containment.cpp
   │  ├─ playback_coordinator.cpp
   │  ├─ playback_state_mapper.cpp
   │  ├─ preferences_mapper.cpp
   │  └─ include/
   │     └─ micatune/
   │        └─ appcore/
   │           ├─ appcore.h
   │           ├─ clock.h
   │           ├─ config_facade.h
   │           ├─ config_mappers.h
   │           ├─ config_store.h
   │           ├─ cover_cache.h
   │           ├─ library_file_system.h
   │           ├─ library_service.h
   │           ├─ models.h
   │           ├─ path_containment.h
   │           └─ playback_coordinator.h
   ├─ MicaTune.Engine.Core/
   │  ├─ MicaTune.Engine.Core.vcxproj
   │  ├─ engine.cpp
   │  ├─ executor.cpp
   │  └─ include/
   │     └─ micatune/
   │        └─ playback/
   │           ├─ types.h
   │           ├─ backend.h
   │           ├─ executor.h
   │           └─ engine.h
   └─ MicaTune.Engine/
      ├─ MicaTune.Engine.csproj
      ├─ IPlaybackBackend.cs
      ├─ PlaybackBackendState.cs
      ├─ PlaybackEngine.cs
      ├─ PlaybackSelectionResult.cs
      ├─ RepeatMode.cs
      └─ TrackData.cs
```

当前源码规模（不含生成目录）：

| 文件 | 行数 | 职责 |
|---|---:|---|
| `MicaTune.App.csproj` | 134 | 目标框架、版本、依赖、应用图标、引擎/原生项目引用、原生 DLL 输出与发布复制、水印条件、许可资源规则 |
| `MicaTune.Engine.csproj` | 24 | 纯 C# `net11.0` x64 播放引擎类库 |
| `IPlaybackBackend.cs` | 48 | 平台无关播放后端抽象 |
| `PlaybackBackendState.cs` | 11 | 后端播放状态枚举 |
| `PlaybackEngine.cs` | 714 | 队列、随机/循环、切歌、加载竞态、失败重试、播放状态与后端协调 |
| `PlaybackSelectionResult.cs` | 13 | 曲目选择结果枚举 |
| `RepeatMode.cs` | 11 | 引擎循环模式枚举 |
| `TrackData.cs` | 13 | 引擎运行时曲目数据模型 |
| `app.manifest` | 21 | PerMonitorV2 DPI 与长路径感知 |
| `MainWindow.xaml` | 201 | 主窗口壳层、自定义标题栏图标、导航/`ContentControl` 页面宿主、拖放覆盖层、InfoBar 与导航按钮样式 |
| `MainWindow.xaml.cs` | 1135 | 选择器、拖放、响应式布局、窗口图标、主题/透明/强调色应用、页面实例持有与 `ContentThemeTransition` 导航、独立控件事件协调、文件激活排队与条件水印挂载 |
| `PlayerBar.xaml` | 219 | 底部播放栏、曲目信息、播放控制、进度、音量滑块和四档内置字形图标 |
| `PlayerBar.xaml.cs` | 227 | 播放栏状态同步、交互事件、滑块、滚轮与音量字形映射逻辑 |
| `WatermarkOverlay.xaml` | 34 | 水印叠加层视觉样式与倾斜画布 |
| `WatermarkOverlay.xaml.cs` | 91 | 水印挂载、重复排布、窗口尺寸响应与裁剪 |
| `ControlStyles.xaml` | 85 | 应用级共享按钮、切换按钮与歌曲列表项样式 |
| `AboutPage.xaml` | 168 | 独立关于页布局、应用图标、版本信息和外部入口 |
| `AboutPage.xaml.cs` | 74 | 版本显示、返回/许可导航事件与 GitHub 外链 |
| `AppearancePage.xaml` | 219 | 独立外观页的模式、透明效果与主题色布局 |
| `AppearancePage.xaml.cs` | 150 | 外观状态同步、选项管理、系统色块和交互事件 |
| `LibraryPage.xaml` | 373 | 独立音乐库页布局、搜索、概览、列表与空状态 |
| `LibraryPage.xaml.cs` | 162 | 音乐库状态同步、搜索/选择/移除/清空/打开请求事件 |
| `LicensesPage.xaml` | 136 | 独立许可页列表与 `DataTemplate` 文档查看布局 |
| `LicensesPage.xaml.cs` | 132 | 许可条目加载、文档内容替换、`ContentThemeTransition` 与视口裁剪 |
| `NowPlayingPage.xaml` | 137 | 独立正在播放页布局 |
| `NowPlayingPage.xaml.cs` | 62 | 当前曲目内容同步与紧凑高度布局 |
| `SettingsPage.xaml` | 116 | 独立设置主页布局与外观/关于入口 |
| `SettingsPage.xaml.cs` | 29 | 设置页导航请求事件 |
| `AppearanceState.cs` | 76 | 外观模式、透明效果偏好、强调色规范化与偏好快照写入 |
| `CoverScheduler.cs` | 252 | 封面缓存读取、Shell 缩略图回退、并发门控、按曲目取消与完成通知 |
| `LibraryTrackCollection.cs` | 122 | 音乐库完整集合、过滤集合、搜索查询与按 ID 查找 |
| `PlaybackCoordinator.cs` | 322 | 持有 `PlaybackEngine`，协调播放操作、引擎事件和双文件持久化 |
| `PlayerViewModel.cs` | 546 | 面向 UI 的薄门面，保留公开状态/操作并编排上述组件、外部文件打开与通知投影 |
| `LibraryService.cs` | 588 | 文件扫描、稳定顺序、音乐库去重、路径安全、批量 `ulong` 自然数 ID 分配、`library.cfg v2` 事务读写与封面缓存清理 |
| `PathContainment.cs` | 59 | 基于规范化绝对路径和 `Path.GetRelativePath` 的根目录包含判断，支持盘符根与 UNC 共享根并拒绝根外遍历 |
| `LicenseRegistry.cs` | 147 | 17 个许可文档注册、资源读取和文本缓存 |
| `PlaybackService.cs` | 227 | `IPlaybackBackend` 的 Windows `MediaPlayer`/SMTC 适配、源版本门控与 UI 线程事件派发 |
| `PlaybackStateService.cs` | 101 | 缓存播放状态 `cache/playback-states.cfg` 写前语义校验与事务读写 |
| `PreferencesService.cs` | 101 | 用户偏好 `userdata/config/autoexec.cfg` 写前语义校验与事务读写 |
| `CoverCacheService.cs` | 154 | `cache/covers/<TrackID>` 封面缓存校验、原始缩略图写入与删除 |
| `AppPaths.cs` | 78 | 数据目录探测、CFG 路径、`cache`/`userdata` 目录创建 |
| `AppLog.cs` | 48 | 轻量文本日志，写入 `cache/micatune.log` |
| `TrackItem.cs` | 121 | 列表项、`TrackData` 引用、首字母、时长文本、内存封面属性 |
| `LicenseDocument.cs` | 15 | 许可文档注册模型 |
| `LicenseDocumentView.cs` | 6 | 许可标题与正文的临时展示模型 |
| `AppPlaybackState.cs` | 11 | 缓存播放状态模型（当前曲目、位置） |
| `AppPreferences.cs` | 32 | 用户偏好设置模型与音量滚轮步长默认/范围常量 |
| `AppThemeMode.cs` | 11 | 外观模式枚举 |
| `UserNotification.cs` | 6 | 用户提示消息模型 |
| `AccentColorOption.cs` | 66 | 单个主题色选项、色块和选择通知 |
| `AccentColorPalette.cs` | 104 | 36 个 Windows 预设主题色与颜色解析/规范化 |
| `LibraryState.cs` | 11 | 音乐库根状态容器 |
| `LibraryRoot.cs` | 11 | 音乐库目录根模型 |
| `TrackEntry.cs` | 17 | 音乐库持久化曲目条目 |
| `ActivationFileResolver.cs` | 156 | `Launch`/`CommandLineLaunch`/`File` 激活与启动命令行文件路径解析、白名单和存在性校验 |
| `App.xaml(.cs)` | 142 | WinUI 应用入口、单实例注册与激活转发、日志初始化、共享资源合并与控件资源 |

CFG 托管持久化层规模：

| 文件 | 行数 | 职责 |
|---|---:|---|
| `ConfigDocument.cs` | 20 | 中性版本化命令文档 |
| `ConfigCommand.cs` | 20 | 中性命令名与参数集合 |
| `ConfigArgument.cs` | 21 | 中性参数值与引号标记 |
| `ConfigDiagnostic.cs` | 13 | 原生解析/序列化诊断的托管表示 |
| `ConfigFileTransaction.cs` | 101 | 字节读取、解析、序列化、往返校验与原子写入门面 |
| `AppPreferencesConfigMapper.cs` | 289 | 偏好领域模型与 CFG 命令之间映射、取值与默认值校验 |
| `PlaybackStateConfigMapper.cs` | 144 | 播放状态领域模型与 CFG 命令之间映射，`current_track_id` 使用 `ulong` |
| `LibraryConfigMapper.cs` | 215 | `library.cfg v2` 的 `ulong` ID、显式 position 映射、排序、业务校验与写前文档校验 |
| `ConfigNativeApi.cs` | 187 | `MicaTune.Config.Native` 稳定 C ABI 声明 |
| `ConfigNativeClient.cs` | 382 | 解析结果、文档构造、序列化与诊断复制 |
| `StorageNativeApi.cs` | 55 | `MicaTune.Storage.Native` C ABI 声明 |
| `StorageNativeClient.cs` | 192 | 完整字节读取、事务写入、UTF-8 路径与错误转换 |
| `AssemblyInfo.cs` | 6 | 托管配置测试程序集友元声明 |

项目与测试规模：

| 项目 | 文件/行数 | 职责 |
|---|---:|---|
| `MicaTune.Config.Core` | 2 文件 / 1227 行 | C++20 模块接口、共享类型、Lexer、Parser、Serializer |
| `MicaTune.Config.Native` | 3 文件 / 884 行 | Config C ABI、解析结果访问、文档构造与序列化桥接 |
| `MicaTune.Storage.Native` | 3 文件 / 839 行 | Windows 完整快照读取、临时文件、刷盘与原子替换 |
| `MicaTune.Runtime` | 12 文件 / 1069 行 | 通用串行执行器、有界任务池基础、取消/任务生命周期与 `Error`/`Result<T>` |
| `MicaTune.AppCore` | 20 文件 / 3888 行 | 三套 CFG 领域模型与映射、`IConfigStore` 事务门面、按作用域去重的保存失败、曲库生命周期/扫描、路径包含、偏好/播放协调、可控时钟、文件系统与封面缓存注入接口 |
| `MicaTune.Engine.Core` | 7 文件 / 1754 行 | 纯 C++20 多线程安全播放 actor、数字强类型 ID/路径、命令邮箱、不可变快照、执行器与抽象后端契约 |
| `MicaTune.Config.Tests` | 2 文件 / 722 行 | Lexer/Parser/Serializer 与往返、诊断测试 |
| `MicaTune.Config.Native.Tests` | 2 文件 / 469 行 | C ABI 解析、文档构造、序列化与错误处理测试 |
| `MicaTune.Storage.Tests` | 2 文件 / 451 行 | UTF-8 路径、覆盖、空文件、失败保留与临时文件清理测试 |
| `MicaTune.Engine.Core.Tests` | 6 文件 / 1918 行 | C++20 播放核心、确定性手动执行器、假后端、多线程并发、跨线程事件与邮箱合并测试 |
| `MicaTune.Runtime.Tests` | 2 文件 / 347 行 | `Error`/`Result`、取消通知、串行执行器、有界任务池、`TaskLifetime` 与关停测试 |
| `MicaTune.AppCore.Tests` | 5 文件 / 3173 行 | CFG 黄金兼容、旧 JSON 忽略、事务失败与连续失败去重、曲库排序/ID/位置、恢复清理、格式白名单、路径包含、扫描、封面缓存删除，以及偏好/播放协调、异步切歌竞态、节流、失败重试、移除/清空和关停清理测试 |
| `MicaTune.App.Config.Tests` | 2 文件 / 974 行 | 默认 CFG、`library.cfg v2`、稳定顺序、ID 复用、写前校验、旧 JSON 忽略、根目录包含、格式白名单、封面缓存删除、损坏文件保持、ViewModel 职责组件、文件激活解析与音量字形映射检查 |
| `MicaTune.Engine.Tests` | 4 文件 / 1231 行 | 假 `IPlaybackBackend`、确定性随机源，以及队列/循环/随机/加载竞态/失败重试/定位/失败/结束处理测试 |
| `MicaTune.WinUI.Validation` | 14 文件 / 456 行 | C++/WinRT WinUI 3 最小窗口、XAML、`x:Bind`、异步事件、自包含发布与 UI Automation 验证 |
| `MicaTune.MediaPlayer.Probe` | 7 文件 / 3396 行 | 独立 C++20/C++/WinRT `MediaPlayer`/SMTC 契约探针：线程亲和性、异步源加载/取消/版本隔离、媒体事件、旧源隔离、SMTC 命令回调与 Dispose 清理 |

生成目录 `bin/`、`obj/`、`.vs/`、`.dotnet-cli/` 和便携数据 `MicaTuneData/` 已在 `.gitignore` 中忽略。

---

## 5. 总体架构

```text
App
├─ AppLog
│  └─ cache/micatune.log
└─ MainWindow (XAML + code-behind)
   ├─ NavigationView / PageHost
   │  ├─ LibraryPage（Views/LibraryPage）
   │  ├─ NowPlayingPage（Views/NowPlayingPage）
   │  ├─ SettingsPage（Views/SettingsPage）
   │  ├─ AppearancePage（Views/AppearancePage）
   │  ├─ AboutPage（Views/AboutPage）
   │  │  └─ GitHub 外部链接入口
   │  └─ LicensesPage（Views/LicensesPage）
   │     └─ LicenseRegistry
   ├─ PlayerBar（Controls/PlayerBar）
   ├─ WatermarkOverlay (UserControl，预发布版本启用)
   │  └─ 45° 半透明 “testing” 水印
   ├─ FileOpenPicker / FolderPicker / Drag & Drop
   └─ PlayerViewModel（面向 UI 的薄门面）
      ├─ LibraryTrackCollection
      │  └─ ObservableCollection<TrackItem>、过滤集合与搜索状态
      ├─ CoverScheduler
      │  ├─ CoverCacheService
      │  │  └─ cache/covers/<TrackID>
      │  └─ 封面任务
      │     ├─ cache/covers/<TrackID>
      │     └─ StorageFile.GetThumbnailAsync
      ├─ AppearanceState
      │  └─ 主题、透明度与强调色状态
      ├─ PlaybackCoordinator
      │  ├─ PlaybackEngine（MicaTune.Engine，纯 C#）
      │  │  ├─ 队列、当前曲目、循环/随机、加载竞态与播放状态
      │  │  └─ IPlaybackBackend
      │  │     └─ PlaybackService（App 侧 Windows 适配器）
      │  │        └─ Windows MediaPlayer + SMTC
      │  ├─ PlaybackStateService
      │  │  └─ cache/playback-states.cfg
      │  └─ PreferencesService
      │     └─ userdata/config/autoexec.cfg
      └─ LibraryService
         └─ userdata/playlists/library.cfg
```

### 5.1 分层原则

- `MainWindow.xaml`：声明式视觉结构。
- `MainWindow.xaml.cs`：只做 UI 编排和平台入口，不直接管理音频。
- `Resources/ControlStyles.xaml`：应用级共享控件样式；当前提供图标按钮、音量按钮、图标切换按钮、小图标按钮、色板按钮和歌曲列表项样式，由 `App.xaml` 合并。
- `Views/LibraryPage`：独立音乐库页 `UserControl`，负责搜索、概览、歌曲列表、空状态和清空确认，通过事件请求搜索、播放、移除、清空和打开文件/文件夹。
- `Views/SettingsPage`：独立设置页 `UserControl`，只负责外观/关于入口布局并发出导航请求事件。
- `Views/AppearancePage`：独立外观页 `UserControl`，自己管理三个模式项、36 个主题色选项、选中状态和系统色块；实际主题、Mica 与强调色资源仍由 `MainWindow` 应用。
- `Views/AboutPage`：独立关于页 `UserControl`，自己处理版本显示、GitHub 外链和导航请求事件，不直接操作 `MainWindow`。
- `Views/LicensesPage`：独立许可页 `UserControl`，自己管理 17 个许可条目、文档加载、视口裁剪和许可内容转场，只通过返回事件通知宿主。
- `Views/NowPlayingPage`：独立正在播放页 `UserControl`，负责当前曲目信息、封面回退和紧凑高度布局。
- `Controls/PlayerBar`：独立底部播放栏 `UserControl`，负责播放控制显示、进度/音量滑块和音量滚轮计算，通过事件请求播放、切歌、定位、音量和静音操作。
- `WatermarkOverlay`：独立水印组件，自包含样式、排布与尺寸响应；仅在 `EnableWatermark=true` 时参与编译，不读写播放器状态，也不拦截输入。
- `C++20 模块边界`：可复用的 C++ 库和领域接口采用命名模块与模块分区，模块编译进静态库而不拆成模块 DLL；公开 API 以模块接口为唯一权威定义，C ABI 与外部 SDK 适配器保持普通头文件边界，详见 17.9 与 D-028。
- `MicaTune.Engine`：独立纯 C# `net11.0` 类库，不引用 WinUI、WinRT 或 App 服务；负责队列、循环/随机、加载竞态、播放状态机、定位与 `IPlaybackBackend` 契约。
- `MicaTune.Engine.Core`：纯 C++20 播放核心，使用数字强类型 `TrackId`/`RootId` 与 `std::filesystem::path` 路径类型；完成行为测试但尚未接入 App。
- `MicaTune.Runtime`：纯 C++20 通用基础库，提供串行执行器、有界任务池、取消/任务生命周期和 `Error`/`Result<T>`；不包含播放器业务类型。
- `MicaTune.AppCore`：纯 C++20 AppCore 基础、曲库与播放协调切片，提供三套 CFG 的领域模型、映射、`IConfigStore` 注入、按 `Library/Preferences/PlaybackState` 作用域去重的结构化 `SaveResult`、曲库生命周期/扫描、路径包含、`ILibraryFileSystem`/`ICoverCache` 注入接口、`IClock` 和包装 `Engine.Core` 的 `PlaybackCoordinator`；尚未接入现有 C# 应用。
- `PlayerViewModel`：面向 UI 的薄门面，保留供页面和播放栏使用的公开状态/操作，并负责组件编排、当前曲目同步和 UI 事件投影。
- `ViewModels/LibraryTrackCollection`：只维护音乐库完整集合、搜索结果集合、搜索查询和按 ID 查找，不执行扫描或持久化。
- `ViewModels/CoverScheduler`：只负责封面缓存命中、按需 Shell 缩略图读取、并发门控、按曲目取消与封面完成通知。
- `ViewModels/AppearanceState`：只负责外观模式、透明效果偏好、强调色规范化和偏好快照写入，不直接操作窗口资源。
- `ViewModels/PlaybackCoordinator`：持有 `PlaybackEngine`，协调播放命令、引擎事件、播放状态缓存和完整用户偏好文件写入；它不持有 UI 控件或 `TrackItem`。
- `PlaybackService`：`IPlaybackBackend` 的 Windows 适配器，封装 `MediaPlayer`/SMTC，并将平台事件派发回 UI 线程。
- `LibraryService`：只负责文件集合和曲目引用。
- `PlaybackStateService`：只负责 `cache/playback-states.cfg`；文件缺失时直接写入默认 CFG，不读取旧 JSON。
- `PreferencesService`：只负责 `userdata/config/autoexec.cfg`；文件缺失时直接写入默认 CFG，不读取旧 JSON。
- `ConfigFileTransaction`：通过 `Storage.Native` 读取完整字节、调用 `Config.Native` 解析/规范化、执行往返校验并原子写入；不解释业务命令。
- `AppPreferencesConfigMapper` / `PlaybackStateConfigMapper` / `LibraryConfigMapper`：领域模型与中性 `ConfigDocument` 之间的唯一映射和业务校验层。
- `CoverCacheService`：只负责 `cache/covers/` 中原始封面缓存的路径安全、读取检查与持久化。
- `AppPaths` / `AppLog`：基础设施、目录树创建与 `cache/micatune.log`。

### 5.2 当前数据绑定方式

项目没有使用 CommunityToolkit.Mvvm，也没有给 `PlayerViewModel` 实现 `INotifyPropertyChanged`。

当前模式是：

- `MainWindow` 通过 `LibraryPage.SetItemsSource(ViewModel.FilteredTracks)` 将 `ObservableCollection<TrackItem>` 提供给独立音乐库页。
- `TrackItem` 实现 `INotifyPropertyChanged`，用于 `DurationText` 和 `CoverImage`。
- `AppearancePage` 内部的 `AccentColorItemsControl.ItemsSource` 绑定 36 个 `AccentColorOption`；该模型实现 `INotifyPropertyChanged`，用于更新选中环与对勾可见性。
- `PlaybackCoordinator` 持有并订阅 `PlaybackEngine` 的状态、进度、打开、失败和保存检查点事件；`PlayerViewModel` 再订阅其公开事件，通过 `StateChanged`、`LibraryChanged`、`Notification` 通知窗口。
- `MainWindow.UpdateLibraryLayout()` 委托 `LibraryPage.UpdateState`，`UpdateUiState()` 委托 `LibraryPage.UpdateSelection`、`NowPlayingPage.UpdateState` 和 `PlayerBar.UpdateState`，`UpdateAppearancePage()` 委托 `AppearancePage.UpdateState`。

这种模式代码量较小、行为直观；所有页面、正在播放页、底部播放栏和水印均已拆为独立控件，`MainWindow` 只保留窗口壳层、导航、拖放、InfoBar 和事件协调。

---

## 6. 应用启动与关闭流程

### 6.1 构造阶段

`App.OnLaunched`：

1. 调用 `AppLog.EnsureLogFile()`，确保 `cache/micatune.log` 存在。
2. 创建 `MainWindow`。
3. 调用 `Activate()`。

`MainWindow` 构造函数：

1. 先创建 `PlayerViewModel`。
2. 创建 `UISettings` 并调用 `InitializeComponent()`。
3. 所有页面和 `PlayerBar` 均作为独立控件构造；只将 `LibraryPage` 挂载到 `PageHost`，为它设置 `FilteredTracks` 数据源，并初始化 36 个主题色选项、版本信息与 17 个许可条目。
4. 订阅 ViewModel 事件、`LibraryPage` 的搜索/播放/移除/清空/打开请求、其他页面导航与外观事件、播放栏操作事件，以及系统透明效果/强调色变化事件。
5. 设置 `MicaBackdrop`，类型为 `MicaKind.Base`。
6. 开启自定义标题栏：
   - `ExtendsContentIntoTitleBar=true`
   - `SetTitleBar(AppTitleBar)`
7. 将窗口尺寸设为 `1180 × 780` 像素。
8. 将标题栏高度选项设为 `TitleBarHeightOption.Tall`。
9. 订阅主题变化、Loaded 和 Closed。
10. 应用上一次保存的外观模式、手工强调色和透明效果偏好。
11. 做第一轮 UI 与响应式布局更新。

`AppPaths` 在首次解析数据根目录时创建 `cache`、`cache/covers`、`userdata`、`userdata/config` 与 `userdata/playlists`。`PlaybackCoordinator` 构造阶段会立即读取两个文件，并把偏好快照加载到 `AppearanceState`：

- `cache/playback-states.cfg`：上次曲目 ID、上次播放位置。
- `userdata/config/autoexec.cfg`：循环模式、随机开关、音量、静音、音量滚轮步长、外观模式、透明效果偏好、手动主题色。

CFG 缺失时服务直接静默写入当前版本的默认 CFG；旧结构化 JSON 和旧 schema 文件即使存在也会被忽略并保持原样。`LibraryService` 构造时若 `userdata/playlists/library.cfg` 不存在，会写入空的 `version 2` 曲库。此时尚未加载音乐库内容。

### 6.2 Loaded 阶段

`RootGrid_Loaded` 执行一次：

1. 应用透明效果和外观页状态。
2. 根据实际窗口尺寸计算响应式布局。
3. 调用 `PlayerViewModel.InitializeAsync()`。
4. `LibraryService.Restore()` 读取并清理 `userdata/playlists/library.cfg`；不支持的 v1 文件回退为空库且不主动覆盖原文件。
5. 将曲目转换为 `TrackItem`，加入完整集合和过滤集合。
6. 选择上次曲目；找不到时选择第一首。
7. 为所有曲目启动仅缓存模式的封面后台任务（`allowShellFallback=false`），当前曲目优先；只加载 `cache/covers/<TrackID>`，缓存未命中时保留回退且不调用 Shell。
8. 调用 `SelectTrackAsync(current, autoplay=false, savedPosition, allowShellFallback=false)`：
   - 解析文件为 `StorageFile`。
   - 向 `MediaPlayer` 设置媒体源。
   - `MediaOpened` 后设置保存位置。
   - 保持暂停。
9. 更新列表、空状态、正在播放页和底部栏。
10. 尝试把初始焦点移出 `NavigationView` 默认折叠按钮。

### 6.3 启动恢复的设计约束

- 恢复曲目但不会自动播放，避免“应用一打开就发声”。
- 如果保存的位置已经到达或超过时长，会回退到结束后约 50ms 之前。
- 如果保存的曲目不存在，会选第一首并从头开始。
- 如果音乐库为空，则进入标准空状态。

### 6.4 关闭阶段

`MainWindow.Closed`：

1. 取消订阅 `UISettings` 事件。
2. 调用 `ViewModel.SaveState()`，分别事务写入 `cache/playback-states.cfg` 与 `userdata/config/autoexec.cfg`。
3. 调用 `ViewModel.Dispose()`：
   - 取消 `CoverScheduler` 的封面任务。
   - 由 `PlaybackCoordinator` 再保存一次两个状态文件。
   - 释放 `PlaybackEngine`，由其失效加载版本并释放 Windows 后端 `MediaPlayer`。

常规暂停、位置变化和关闭窗口会写入播放状态缓存；循环、随机、音量、静音、音量滚轮步长、外观、透明效果与主题色变化只写入用户偏好文件。新切到的曲目会在后续位置更新、暂停或关闭时落盘。

---

## 7. 界面结构与视觉规范

### 7.1 根布局

`RootGrid` 三行：

| 行 | 高度 | 内容 |
|---|---|---|
| 0 | 48 | 自定义标题栏 `AppTitleBar` |
| 1 | `*` | `NavigationView` 和页面 |
| 2 | `Auto` | 底部播放栏，默认 88 |

根 Grid 设置：

- `Background=Transparent`，让 `MicaBackdrop` 透过。
- `AllowDrop=True`。
- 拖入、拖离、释放事件。

当 `EnableWatermark=true` 时，`WatermarkOverlay` 是 `RootGrid` 最后一个子节点，覆盖第 0～2 行，位于标题栏、页面和播放栏之上，同时保持 `IsHitTestVisible=False`。

### 7.2 标题栏

包含：

- 系统强调色音乐图标底块。
- 文字 `MicaTune`。
- 右侧系统原生命令按钮。
- 标题栏拖拽区域由 `SetTitleBar(AppTitleBar)` 提供。

标题栏颜色不写死单一主题：

- 前景：浅色主题 `#1A1A1A`，深色主题白色。
- 非活动前景：浅色 `#606060`，深色 `#A0A0A0`。
- 悬停背景：浅色 `#E5E5E5`，深色 `#3A3A3A`。
- 按下背景：浅色 `#D6D6D6`，深色 `#484848`。
- 标题栏背景和按钮默认背景为透明。

### 7.3 NavigationView 侧栏

参数：

- `OpenPaneLength=224`
- `CompactPaneLength=48`
- `PaneDisplayMode=Left`
- `IsPaneOpen=True`
- `IsBackButtonVisible=Collapsed`
- `IsSettingsVisible=False`
- `AlwaysShowHeader=False`
- `PaneTitle` 为空

菜单项：

1. 音乐库，Tag=`library`，默认选中。
2. 正在播放，Tag=`nowPlaying`。
3. 分隔线。
4. 打开文件，Tag=`openFiles`，`SelectsOnInvoked=False`。
5. 打开文件夹，Tag=`openFolder`，`SelectsOnInvoked=False`。

PaneFooter：

- 仅保留 `SettingsButton`（图标 `E713`，文案“设置”）。
- 点击后以主选项卡纵向动画进入 `SettingsPage`。
- 原侧栏“外观”和“关于”按钮已移除，入口迁入设置页。

### 7.4 音乐库页面

由 `src/MicaTune.App/Views/LibraryPage.xaml(.cs)` 独立承载，三行：

#### 顶部标题行

- 左侧标题“音乐库”。
- 副标题“播放和管理此电脑上的本地音乐”。
- 右侧 `AutoSuggestBox`：
  - 宽度 240。
  - `PlaceholderText=搜索歌曲`。
  - `QueryIcon=Find`。
  - 当前使用 WinUI 默认样式。

重要历史：曾尝试自定义“胶囊 + 左侧图标 + 自定义强调线”搜索框，后续因为玩不明白逐级回退，最终恢复到当前标准 `AutoSuggestBox`。不要在无新需求时重新引入自定义模板。

#### 音乐库概览卡片

- `CardBackgroundFillColorDefaultBrush`
- `CardStrokeColorDefaultBrush`
- CornerRadius 8
- 46×46 音乐图标块
- 标题“我的音乐”
- `OverviewSubtitleText` 根据状态显示：
  - 空：`打开本地音乐文件或文件夹`
  - 正常：`N 首歌曲 · 本地媒体库`
  - 搜索：`N 首歌曲 · 找到 M 首`
- 右侧 `PlayAllButton`：
  - `AccentButtonStyle`
  - 原生 `SymbolIcon Symbol="Play"`
  - 文案“播放全部”

#### 歌曲区

标题行：

- `SubtitleTextBlockStyle` 的“歌曲”。
- `QueueCountText` 圆角计数徽章。
- 清空按钮，使用垃圾桶字形。

表头列宽：

```text
34 | 40 | * | 64 | 46 | 30
```

对应：

1. 播放符号
2. 封面
3. 标题与相对路径
4. 格式
5. 时长
6. 移除

列表行：

- 最小高度 52。
- 左侧 `Symbol.Play`，通过 `Viewbox` 缩到 12。
- 36×36 封面框：
  - 底层音乐图标。
  - 上层 `Image Source="{x:Bind CoverImage, Mode=OneWay}"`。
- 标题：`BodyStrongTextBlockStyle`，单行省略。
- 相对路径：`CaptionTextBlockStyle`，单行省略。
- 格式徽章：边框圆角 3，文本如 `FLAC`。
- 时长：当前曲目播放后显示，否则通常为 `--:--`。
- 移除按钮：`SmallIconButtonStyle`，Tag 绑定曲目 ID。

空状态：

- 音乐图标 56×56。
- “音乐库中还没有歌曲”。
- “打开文件、文件夹，或把音乐直接拖到窗口中”。
- 两个按钮：打开文件、打开文件夹。

搜索无结果：

- 搜索图标。
- “没有找到匹配的歌曲”。

### 7.5 正在播放页面

由 `src/MicaTune.App/Views/NowPlayingPage.xaml(.cs)` 独立承载，`ScrollViewer` + 居中 `StackPanel`；主窗口仅通过 `UpdateState` 传入曲目、标题、元数据、状态和封面，通过 `SetCompactHeight` 切换紧凑高度。

内容：

- 封面区域 `NowPlayingArtwork`
  - 宽高：普通 220，紧凑高度 140。
  - CornerRadius 12。
  - 无曲目：音乐图标。
  - 有曲目无封面：标题首字母。
  - 有封面：`NowPlayingCoverImage`。
- 标题，最多 2 行，居中。
- 元数据 `格式 · 相对路径`，最多 2 行。
- 播放状态胶囊：`准备播放 / 正在打开 / 已暂停 / 正在播放`。
- 信息卡片：
  - 文件名
  - 格式
  - 所在目录（单行省略，Tooltip 显示完整路径）

### 7.6 底部播放栏

由 `src/MicaTune.App/Controls/PlayerBar.xaml(.cs)` 独立承载；显示状态通过 `UpdateState(PlayerViewModel)` 集中同步，用户操作通过 `PlayPauseRequested`、`PreviousRequested`、`NextRequested`、`ShuffleRequested`、`RepeatRequested`、`SeekRequested`、`VolumeRequested` 和 `MuteRequested` 事件交给主窗口调用 ViewModel。

外层 `Border`：

- `LayerFillColorDefaultBrush`
- 顶部 `DividerStrokeColorDefaultBrush`

`PlayerBarGrid` 三列：

```text
1* (MinWidth 170) | 1.45* (MinWidth 330) | 1* (MinWidth 140)
```

左侧：

- 48×48 封面，CornerRadius 6。
- 底层首字母。
- 上层封面图片。
- 当前标题。
- `格式 · 相对路径`。

中间：

- 随机、上一首、播放/暂停、下一首、循环。
- 进度行：
  - 当前时间宽度 34。
  - `SeekSlider` 范围 0～1000。
  - 总时长宽度 34。

右侧：

- 静音按钮。
- `MuteButton` 内容为单个 `FontIcon`，使用 `SymbolThemeFontFamily` 的 Windows 内置音量字形，在静音、一档、二档和三档间直接切换。
- `VolumeSlider` 0～1，步进 0.01，宽 82。
- 百分比文字，宽 32。
- `MuteButton` 与 `VolumeSlider` 在 `PlayerBar` 内监听 `PointerWheelChanged`；鼠标滚轮每 120 单位增量使用 `ViewModel.VolumeWheelStepPercent / 100`（默认 0.02，0 为禁用）计算目标音量，限制在 0～1 后通过 `VolumeRequested` 交给主窗口。外部 StackPanel 空白与音量百分比文字不响应。
- `MuteButton` 使用独立 `VolumeIconButtonStyle`：模板仅包含 `ContentPresenter`，没有 `VisualStateManager`、背景过渡或按下缩放。按钮内容 `VolumeSymbolIcon` 直接替换 Windows 内置字体字形；没有图标动画、高光、变暗或缩放。

### 7.7 控制图标规范

除四档音量图标与播放/暂停圆按钮外，控制按钮继续使用 `SymbolIcon`；播放/暂停圆按钮使用 `FontIcon`，从 `SymbolThemeFontFamily` 取用实心白色字形，以匹配强调色圆形按钮。音量图标使用 `FontIcon` 的 Windows 内置矢量字形，直接切换四档，详见 D-026：

| 控件 | 图标 |
|---|---|
| 正在播放导航 | `SymbolIcon`：`Play` |
| 播放全部 | `SymbolIcon`：`Play` |
| 列表播放列 | `SymbolIcon`：`Play` |
| 随机 | `SymbolIcon`：`Shuffle` |
| 上一首 | `SymbolIcon`：`Previous` |
| 播放/暂停 | `FontIcon`：`U+F5B0`（播放）/ `U+F8AE`（暂停） |
| 下一首 | `SymbolIcon`：`Next` |
| 列表循环 | `SymbolIcon`：`RepeatAll` |
| 单曲循环 | `SymbolIcon`：`RepeatOne` |
| 音量/静音 | `FontIcon`：`U+E74F` 静音、`U+E993` 一档、`U+E994` 二档、`U+E995` 三档 |

尺寸来自父按钮 `FontSize`：

- 普通图标按钮：18。
- 图标 ToggleButton：16。
- 列表播放图标：Viewbox 12。
- 播放圆按钮：36×36、圆角 18、Padding 0、内容居中；内部 `FontIcon` 使用 FontSize 16，并以 0.94 横向缩放略微收窄。

普通控制图标保持官方符号；四档音量图标是经 D-026 明确允许的例外，因为 `SymbolIcon` 只有静态 `Volume`/`Mute`。`SymbolThemeFontFamily` 同时提供 Segoe Fluent Icons 与 Segoe MDL2 Assets 回退，所选四个码位在 Windows 10 与 Windows 11 的对应字体中均存在；不再使用自绘路径或动画。

### 7.8 拖放覆盖层

`DropOverlay` 位于内容区和播放栏上方：

- `SolidBackgroundFillColorBaseBrush`，不透明度 0.96。
- 2px 系统强调色描边。
- 图标 + “释放以添加到音乐库” + “支持文件与文件夹”。
- `IsHitTestVisible=False`，不干扰 Drop 事件。

### 7.9 InfoBar

`StatusInfoBar`：

- 位于右下角、播放栏上方。
- `Margin=0,0,20,94`。
- 最大宽度 560。
- 可手动关闭。
- Informational 背景覆盖为不透明的 `SolidBackgroundFillColorBase`（浅色 `#F3F3F3`、深色 `#202020`），不使用 WinUI 默认的半透明 `InfoBarInformationalSeverityBackgroundBrush`，避免弹窗透出页面内容和 Mica。
- Informational 消息 2.8 秒后自动关闭。
- Error 不自动关闭。
- 使用递增版本号避免旧定时器关闭新消息。

### 7.10 响应式规则

由 `RootGrid.SizeChanged` 触发。

宽度小于 860：

- `PaneDisplayMode=LeftCompact`
- `IsPaneOpen=false`

宽度大于等于 860：

- `PaneDisplayMode=Left`
- `IsPaneOpen=true`

高度小于 650：

- `PlayerBar.SetCompactHeight(true)` 将播放栏高设为 76，否则 88。
- 音乐库页 Padding：`20,12,20,14`，否则 `28,18,28,18`。
- `NowPlayingPage.SetCompactHeight(true)` 将正在播放封面设为 140、StackPanel Spacing 设为 8、内容上下边距设为 2；普通高度分别为 220、14、12。

### 7.11 设置、外观、关于与许可页

侧栏 PaneFooter 仅包含 `SettingsButton`。`SettingsPage` 是主层级页面，提供两个入口：

- 实现于 `src/MicaTune.App/Views/SettingsPage.xaml(.cs)`，是独立 `UserControl`，只发出外观/关于导航请求。
- `SettingsAppearanceButton`：进入独立的 `AppearancePage`。
- `SettingsAboutButton`：进入 `AboutPage`。

`AppearancePage`：

- 实现于 `src/MicaTune.App/Views/AppearancePage.xaml(.cs)`，是独立 `UserControl`。
- 顶部返回按钮返回设置页。
- “选择模式”卡片：`ComboBox` 顺序为“跟随系统”、“深色”、“浅色”，直接替代原侧栏外观循环按钮。
- “透明效果”卡片：开关式 `ToggleSwitch`，副标题为“取决于 Windows 是否启用了「透明效果」”。系统未启用透明效果时开关为关且禁用，并由窗口使用纯色背景；系统启用时控制是否使用 MicaBackdrop。
- “主题色”卡片：说明文案为“设置 MicaTune 的强调色”，提供“跟随系统”与 36 个 Windows 11 预设颜色。选择预设后直接更新当前主题的 `AccentFillColor*`、`AccentTextFillColor*` 与相关强调色画刷，覆盖系统强调色；选择“跟随系统”后恢复 `UISettings` 提供的系统强调色。
- 当前选中的主题色显示选择环与对勾，卡片底部显示“当前：跟随系统”或对应颜色名称。
- 外观页自己维护模式选择、透明开关状态、36 个主题色选项和系统色块，并通过事件把模式/透明/主题色选择交给 `MainWindow`；`MainWindow` 继续负责实际 `RequestedTheme`、Mica、强调色资源、标题栏和持久化协调。

`AboutPage`：

- 实现于 `src/MicaTune.App/Views/AboutPage.xaml(.cs)`，是独立 `UserControl`。
- 作为设置子页，顶部提供返回设置按钮。
- 72×72 应用图标。
- MicaTune 和 `Version 0.1.0` 信息版本；版本文本不附加阶段后缀，名称下不显示产品说明。
- 卡片显示 `Copyright 2026 MRG0721` 与“源代码的原创部分采用 Apache License 2.0 许可”。
- `OpenSourceLicensesButton` 打开应用内许可页。
- `ViewOnGithubButton` 位于许可入口下方，显示“在 Github 上查看”，点击后使用默认浏览器打开项目仓库，不在界面展示 URL。
- Microsoft 商标和不隶属/不背书说明。

`LicensesPage`：

- 实现于 `src/MicaTune.App/Views/LicensesPage.xaml(.cs)`，是独立 `UserControl`。
- 顶部返回按钮和标题“开放源代码许可”。
- 左侧 `LicenseList`：17 个许可/声明文档。
- 右侧 `LicenseText`：只读、可选择、自动换行、等宽字体的文本查看区。
- 大体积 Notice（>300KB）按选择加载并缓存于内存。
- 16 项许可文本来自程序集嵌入资源，另 1 项为 `LicenseRegistry` 内联参考文本；不读取外部文件，也不发起网络请求。
- 列表数据源、文档切换、`LicensesBody`/`LicenseDocumentViewport` 裁剪和 `LicenseDocumentContent` 20 DIP 转场均由页面自身维护；主窗口只负责页面级导航和 `PageHost` 生命周期。

### 7.12 水印叠加层

`WatermarkOverlay` 是独立的 `UserControl`，仅在 `EnableWatermark=true` 时参与编译；启用时由 `MainWindow` 在 `WATERMARK_ENABLED` 条件下调用 `AttachTo(RootGrid)`，作为 `RootGrid` 最后一个子节点覆盖第 0～2 行：

- 文本固定为 `testing`，`FontSize=28`、`FontWeight=SemiBold`、`CharacterSpacing=20`、`Opacity=0.18`。
- 前景使用 `ThemeResource TextFillColorTertiaryBrush`，随浅色/深色主题变化。
- 内部画布使用 `RotateTransform Angle=-45`，视觉上形成向上倾斜 45° 的成行水印。
- 排布间距为水平 180、垂直 96；奇数行水平错开 90，形成交错重复。
- 画布边长取窗口对角线加 120 的冗余量，并按窗口尺寸裁剪；画布尺寸变化不足 24 时不重建。
- `IsHitTestVisible=False`，输入事件透传到下方界面；`AutomationProperties.AccessibilityView=Raw`，避免重复水印进入常规无障碍树。
- 样式、常量和生成逻辑只存在于 `src/MicaTune.App/Controls/WatermarkOverlay.xaml(.cs)`；`MainWindow` 只保留受 `#if WATERMARK_ENABLED` 保护的挂载调用。
- 正式稳定版禁止使用 `EnableWatermark` 覆盖来保留水印；该参数只用于本地诊断。

### 7.13 页面与许可内容转场

当前实现采用 WinUI 内建 `ContentThemeTransition`，不再使用自定义 Storyboard。

- `MainWindow.xaml` 的 `PageHost` 是 `ContentControl`；六个页面对象由 `MainWindow.xaml.cs` 创建并长期持有，通过设置 `PageHost.Content` 切换。
- 页面切换前由 `MainWindow` 创建新的 `TransitionCollection`，其中只包含一个 `ContentThemeTransition`：
  - 主选项卡（音乐库、正在播放、设置）：`VerticalOffset = +140`。
  - 设置进入外观/关于、关于进入开放源代码许可：`HorizontalOffset = +160`。
  - 外观/关于返回设置、开放源代码许可返回关于：`HorizontalOffset = -160`。
- 方向枚举 `PageTransitionKind` 直接使用 `FromBottom / FromLeft / FromRight`，表示新内容进入的起始方向；实际偏移与内容切换由 `CreatePageTransitions` 和 `PageHost.Content` 驱动。
- WinUI 负责时长、缓动、透明度和退出内容行为。`ContentThemeTransition` 不公开 duration、easing 或 speed 属性，因此当前过渡速率不可调整；应用只控制位移距离和是否启用。
- 系统关闭动画效果（`UISettings.AnimationsEnabled=false`）时，`MainWindow` 为 `PageHost` 设置空 `TransitionCollection`，直接显示目标内容。
- `PageHost`、`LicensesBody` 和 `LicenseDocumentViewport` 继续按实际尺寸裁切；页面注册在代码中完成，不再依赖 XAML 中六个同级页面和 `Visibility="Collapsed"`。

许可页使用 `LicenseDocumentView` 作为标题与正文的临时展示模型：

- `LicenseDocumentContent` 是 `ContentControl`，其 `ContentTemplate` 包含标题文本和正文 `TextBox`。
- 切换许可文档时，`LicensesPage` 为该文档创建新的 `LicenseDocumentView` 并替换 `Content`，同时设置 `ContentThemeTransition.VerticalOffset = +20`。
- 初次进入许可页时使用空过渡，避免与页面级转场叠加；后续在页面可见时切换文档才播放内容转场。
- 许可文档切换同样受 `UISettings.AnimationsEnabled` 控制；列表容器和右侧卡片保持不动，只有文档内容区域播放内建过渡。

长期可选的方案 B 是迁移到 `Frame + NavigationThemeTransition`，使用 `SlideNavigationTransitionInfo` 或 `DrillInNavigationTransitionInfo` 管理页面级导航。该方案尚未实现，也不属于当前页面宿主结构；当前代码仅保留 `PageTransitionKind` 和 `CreatePageTransitions` 作为独立导航动效边界。

---

## 8. 交互行为

### 8.1 打开文件

入口：

- 侧栏“打开文件”
- 空状态“打开文件”

实现：

1. 创建 `Windows.Storage.Pickers.FileOpenPicker`。
2. 起始位置为音乐库，视图为列表。
3. 使用 `InitializeWithWindow.Initialize` 绑定窗口句柄。
4. 为全部支持扩展名添加过滤器。
5. 调用 `PickMultipleFilesAsync()`。
6. 把文件路径交给 `ViewModel.AddFilesAsync`。
7. 新文件加入后立即启动封面读取。
8. 如果原本没有当前曲目，第一首新歌会成为当前曲目并加载为暂停状态。

### 8.2 打开文件夹

入口：

- 侧栏“打开文件夹”
- 空状态“打开文件夹”

实现：

1. 创建 `FolderPicker`，添加 `*` 过滤器。
2. 绑定窗口句柄。
3. 在后台线程调用 `LibraryService.ScanFolder`。
4. 递归枚举受支持音频。
5. 将所选目录保存为 LibraryRoot。
6. 添加新曲目并排队读取封面。

### 8.3 拖放

DragOver：

- 仅接受 `StandardDataFormats.StorageItems`。
- 操作类型 `Copy`。
- 显示拖放覆盖层。
- 拖放提示标题“添加到音乐库”。

DragLeave：

- 隐藏覆盖层。

Drop：

- 区分 `StorageFile` 和 `StorageFolder`。
- 文件夹在后台递归扫描。
- 合并文件列表。
- 调用与文件选择相同的添加流程。

### 8.4 搜索

`SearchBox_TextChanged` 直接调用：

```csharp
ViewModel.ApplySearch(sender.Text);
```

搜索前先 `Trim()`，不区分大小写，匹配：

- `Title`
- `FileName`
- `RelativePath`
- `Extension`

搜索结果通过重建 `FilteredTracks` 显示，完整 `Tracks` 不变。

### 8.5 列表操作

单击曲目行：

- 调用 `SelectTrackAsync(track, autoplay: true, TimeSpan.Zero)`。

移除按钮：

- `Button.Tag` 携带曲目 ID。
- 调用 `RemoveTrackAsync`。
- 如果移除的是当前曲目，会停止当前播放，并选择删除位置附近的替代曲目，但不自动播放。

清空按钮：

- 先显示 `ContentDialog`。
- 确认后调用 `ClearLibrary()`。
- 只清理应用数据，不删除源文件。

### 8.6 播放栏

播放/暂停：

- 切换 `MediaPlayer`。
- 暂停状态且已到结尾附近时，先回到 0。

上一首：

- 当前播放位置超过 3 秒：回到当前曲目开头。
- 否则按队列规则切到上一首。

下一首：

- 按当前循环/随机状态计算下一首。

随机 Toggle：

- 改变 `Shuffle`。
- 清空本次会话随机历史。

循环 Toggle：

- 每次点击在 `All → One → Off → All` 间循环。
- 内部枚举仍为 `All / One / Off`。

静音：

- 切换 `MediaPlayer.IsMuted`。

音量：

- 滑块变化调用 `SetVolume`。
- 调整音量会自动解除静音。

静音按钮外观：

- `MuteButton` 使用独立 `VolumeIconButtonStyle`，自定义 `ControlTemplate` 只包含 `ContentPresenter`。
- 模板没有 `VisualStateManager`、`BackgroundTransition`、`PointerDownThemeAnimation` 或任何缩放/位移动画；悬停、按下和禁用都不会改变背景、边框、前景、尺寸或布局。
- 按钮内容 `VolumeSymbolIcon` 只替换 `Glyph`，四个字形全部来自 Windows 内置字体：`U+E74F`、`U+E993`、`U+E994`、`U+E995`。
- 映射规则：静音、非有限音量或 `volume <= 0.001` 使用 `U+E74F`；其余音量以 `1/3`、`2/3` 为界依次使用 `U+E993`、`U+E994`、`U+E995`。
- 档位变化只做一次 `FontIcon.Glyph` 直接赋值，不创建动画或变换，不改变高光、明暗、背景、边框和布局尺寸。
- 该图标只反映应用内 `MediaPlayer.Volume`，不读写 Windows 系统主音量；滚轮事件继续由 `MuteButton.PointerWheelChanged` 处理。

鼠标滚轮：

- 光标位于静音按钮（音量图标）或 `VolumeSlider` 控件范围内时，`VolumeControl_PointerWheelChanged` 读取 `MouseWheelDelta`。
- 外部 StackPanel 空白与音量百分比文字不绑定滚轮事件。
- 向上滚动（正向增量）增加音量，向下滚动（负向增量）降低音量。
- 每 120 单位增量按 `VolumeWheelStepPercent` 百分比调整（默认 2%，0 为禁用）；多档增量按比例计算，最终限制在 0～1。
- 通过 `SetVolume` 应用，因此会同步滑块、百分比显示、解除静音并事务写入 `userdata/config/autoexec.cfg`。
- 步长从 `userdata/config/autoexec.cfg` 的 `volume_wheel_step_percent` 读取；未来设置页可调用 `SetVolumeWheelStepPercent(double)` 立即保存并刷新。
- 无曲目时音量控件禁用，滚轮不产生调整。

进度：

- 滑块 0～1000 映射到 0～1。
- `MainWindow._updatingUi` 防止程序更新滑块时反向触发 Seek。

### 8.7 关于页外部链接

入口为关于页的 `ViewOnGithubButton`：

1. 点击后调用 `Launcher.LaunchUriAsync`。
2. 目标地址固定为 `https://github.com/MRG0721/MicaTune`，仅保存在 `GithubRepositoryUri` 中，不渲染为界面文本。
3. 系统使用默认浏览器打开该地址。
4. 启动失败或抛出异常时记录日志，并通过 `StatusInfoBar` 显示“无法打开浏览器”。

### 8.8 设置与外观

设置入口：

- 侧栏 `SettingsButton` 进入 `SettingsPage`。
- `SettingsAppearanceButton` 进入独立的 `AppearancePage`。
- `SettingsAboutButton` 进入 `AboutPage`；关于页顶部 `AboutBackButton` 返回设置。

外观页交互：

1. “选择模式” `ComboBox` 的索引映射为 `0=System`、`1=Dark`、`2=Light`；触发 `ThemeModeComboBox_SelectionChanged` 后调用 `ViewModel.SetThemeMode` 与 `ApplyTheme`。
2. “透明效果” `ToggleSwitch` 先读取 `UISettings.AdvancedEffectsEnabled`；系统禁用透明效果时控件强制为关且禁用。系统启用时用户可切换 `ViewModel.TransparencyEnabled`，并立即调用 `ApplyTransparency`。
3. “主题色”区域的 `SystemAccentButton` 将 `AccentColorHex` 置空并恢复系统强调色；36 个颜色按钮将对应 `#RRGGBB` 写入 `AccentColorHex`。
4. 每次选择后调用 `ApplyAccentColor` 更新活跃主题强调色画刷，并调用 `UpdateAppearancePage` 刷新选中环、对勾和“当前：…”文本。
5. `PreferencesService` 将 `RepeatMode`、`Shuffle`、`Volume`、`IsMuted`、`VolumeWheelStepPercent`、`ThemeMode`、`TransparencyEnabled`、`AccentColorHex` 映射为 CFG 命令并写入 `userdata/config/autoexec.cfg`。

---

## 9. 播放引擎与队列规则

### 9.1 PlaybackService

`MicaTune.Engine.PlaybackEngine` 负责平台无关的队列和播放状态机；`MicaTune.App.Services.PlaybackService` 实现 `IPlaybackBackend`，是 Windows 适配层。它内部只持有一个 `MediaPlayer`：

```csharp
_player = new MediaPlayer
{
    AutoPlay = false
};
```

订阅事件：

- `MediaOpened`
- `MediaEnded`
- `MediaFailed`
- `PlaybackSession.PlaybackStateChanged`
- `PlaybackSession.PositionChanged`
- `PlaybackSession.NaturalDurationChanged`
- `CommandManager.NextReceived`
- `CommandManager.PreviousReceived`

`PlaybackService` 将平台状态映射为 `PlaybackBackendState`，并把媒体事件派发回 UI 线程；系统下一首/上一首事件会设置 `Handled=true` 后转发给 `PlaybackEngine`。

### 9.2 加载新曲目

`PlaybackEngine.SelectTrackAsync` 使用版本号和取消令牌防止异步竞态：

- `_loadVersion`：每次发起新加载递增。
- `_sourceVersion`：当前加载请求对应的源版本；`MediaOpened` 返回的版本必须同时匹配 `_loadVersion` 与 `_sourceVersion`。
- `_pendingLoadCancellation`：取消被新选择、清空队列或释放操作取代的在途加载。
- `_pendingTrackId`：等待打开的曲目 ID。

流程：

1. 递增加载版本并取消此前仍在等待的后端源请求。
2. 暂停当前音频。
3. 设置新当前曲目与 `_sourceVersion`。
4. 记录 `_pendingAutoplay` 与 `_pendingSeek`。
5. 状态标记 `_isBusy=true`。
6. 调用 `IPlaybackBackend.SetSourceAsync(filePath, sourceVersion, cancellationToken)`；Windows 适配器异步解析 `StorageFile`，只有请求仍是最新且未取消时才设置 `MediaPlayer.Source`。
7. 后端返回已应用且版本仍有效时返回 `LoadStarted`；过期请求返回 `Superseded`。
8. `MediaOpened` 后：
   - 校验事件携带的源版本、加载版本、当前 `_sourceVersion` 和曲目 ID。
   - 记录 `_sourceTrackId`。
   - 读取自然时长。
   - 更新系统媒体元数据。
   - 触发当前封面读取。
   - 应用待跳转位置。
   - 根据 `_pendingAutoplay` 决定是否播放。

如果中间又选择了另一首，旧异步结果不再修改后端 Source，迟到的旧 `MediaOpened` 也会因源版本不匹配而被忽略。清空队列和释放引擎同样会使在途加载失效。

- 当前曲目已经选定但 Source 未加载时，`TogglePlayPauseAsync` 先检查 `_isBusy`：
  - 正在加载：只设置 `_pendingAutoplay=true`，等待当前加载打开后播放，不重复调用后端。
  - 加载失败或打开前 `MediaFailed`：使用原 `_pendingSeek` 重新选择当前曲目并设置 `autoplay=true`，不自动跳到下一首，也不修改现有错误提示或播放状态文案。

### 9.3 播放状态

后端 `PlaybackState == PlaybackBackendState.Playing` 时，`PlaybackEngine.IsPlaying` 才为真。

状态变化时：

- 更新引擎 `_isPlaying`。
- 通过后端更新系统媒体状态。
- 引擎发出 `PlayingChanged(false)` 时由 ViewModel 保存状态。
- 触发 UI 更新。

### 9.4 总时长

- `MediaOpened` 时读取 `NaturalDuration`。
- `NaturalDurationChanged` 也会更新。
- `TrackItem.SetDuration` 更新列表显示。
- 当前版本只对已经打开过的曲目设置时长；尚未播放/打开的曲目通常显示 `--:--`。

### 9.5 结束行为

`PlaybackEngine` 收到后端 `MediaEnded` 后：

- 单曲循环：
  - 位置归零。
  - 重新 `Play()`。
- 其他模式：
  - 调用 `GetAdjacentTrackId(+1, fromEnded: true)`。
  - 有下一首则加载并自动播放。
  - 没有下一首则停在 0 并保存状态。

`_handlingMediaEnded` 防止重复进入结束处理。

### 9.6 顺序和循环

当前索引来自引擎完整队列 `_tracks`：

```text
target = currentIndex + direction
```

- 越界且 Off：返回 `null`。
- 越界且 All/One：环形回绕。
- 单曲循环的重复播放由 `MediaEnded` 先行处理，手动下一首仍正常移动。

### 9.7 随机算法

随机播放只在“下一首”方向生效。

候选集合：

```text
所有不是当前曲目，且不在引擎 `_shuffleHistory` 中的曲目
```

候选用完时：

- Off：返回 `null`，队列结束。
- All/One：清空历史后，从“除当前曲目外”的集合重新选择。

上一首不走随机算法，仍按队列索引前进。

### 9.8 位置保存频率

- 引擎位置更新：ViewModel 最多每 5 秒写一次 `cache/playback-states.cfg`。
- 拖动进度：最多每 350ms 写一次 `cache/playback-states.cfg`。
- 暂停、同一曲目重选/跳转、关闭窗口：立即保存播放状态。
- 模式、随机、音量、静音、音量滚轮步长、外观、透明效果与主题色变化：立即事务写入 `userdata/config/autoexec.cfg`。
- 新曲目打开后：由播放位置节流、暂停或关闭窗口触发播放状态保存。

异常退出时可能丢失最近约 5 秒的播放位置。

### 9.9 系统媒体控制

`PlaybackService.UpdateMetadata` 由 `PlaybackEngine` 在媒体打开后调用：

```csharp
controls.IsEnabled = true;
controls.DisplayUpdater.Type = MediaPlaybackType.Music;
controls.DisplayUpdater.MusicProperties.Title = track.Title;
controls.DisplayUpdater.MusicProperties.Artist = "本地音乐";
controls.DisplayUpdater.MusicProperties.AlbumTitle = track.Extension;
controls.DisplayUpdater.Update();
```

`UpdateTransportStatus`：

- 播放：`MediaPlaybackStatus.Playing`
- 暂停：`MediaPlaybackStatus.Paused`

所有 SMTC 调用都包在 try/catch 中，系统不支持时不影响应用内播放。

---

## 10. 音乐库服务

### 10.1 硬性放行扩展名

`LibraryService.SupportedExtensions` 是唯一扩展名白名单，文件选择器和扫描器都依赖它：

```csharp
[
    ".mp3",
    ".flac",
    ".wav",
    ".m4a",
    ".aac"
]
```

比较不区分大小写。白名单严格对应 Microsoft Learn《Supported codecs》列出的 Windows 随附音频格式；不进行运行时编解码器探测，也不因设备安装了额外编解码器而动态放行。

`.ogg` 与 `.opus` 被硬性排除：新增文件、拖放和文件夹扫描不会接收；`Restore()` 会从现有 `library.cfg` 中移除对应条目、重排剩余 `position`、清理对应封面缓存并写回文件，但不删除源音频文件。

### 10.2 Root 与 Track 关系

`LibraryRoot` 表示一个被添加的目录：

- `Id`：无符号 64 位自然数，`root_id` 命名空间内唯一。
- `Path`：规范化后的绝对目录路径。

`TrackEntry` 表示根目录下的一首曲目：

- `Id`：无符号 64 位自然数，`track_id` 命名空间内唯一。
- `RootId`：所属根目录的无符号 64 位 ID。
- `Position`：0-based 连续队列顺序 `0..N-1`，不依赖行顺序。
- `RelativePath`：相对于根目录的路径。
- `Title`：当前来自不带扩展名的文件名。

### 10.3 添加文件

先规范化、过滤并按“文件名 → 完整路径”稳定排序，再逐个处理：

1. `Path.GetFullPath`。
2. 确认文件存在且扩展名受支持。
3. Root 使用该文件的父目录。
4. 计算相对路径。
5. 去重。
6. 创建 TrackEntry，分配当前最小的空闲 `track_id`，追加到队列末尾。
7. 返回顺序与本次分配的 `position` 一致，避免运行期队列和重启恢复顺序不同。

### 10.4 添加文件夹

1. Root 使用用户选中的文件夹。
2. `ScanFolder` 递归扫描；`AddScannedFolder` 自身仍会对传入文件按完整路径稳定排序。
3. 排序后逐个加入，每个新增曲目分配最小空闲 `track_id`。
4. 返回顺序与持久化的 `position` 一致，重启恢复不改变队列顺序。

### 10.5 扫描选项

```csharp
new EnumerationOptions
{
    RecurseSubdirectories = true,
    IgnoreInaccessible = true,
    ReturnSpecialDirectories = false,
    AttributesToSkip = FileAttributes.ReparsePoint | FileAttributes.System
}
```

含义：

- 递归。
- 忽略无权限目录。
- 跳过重解析点，避免符号链接/目录联接循环。
- 跳过 System 属性文件。
- 不跳过 Hidden 文件。

### 10.6 去重

去重键：

```text
rootId + relativePath（不区分大小写）
```

这意味着：

- 同一目录内重复添加同一首不会重复。
- 同一个目录先按文件、再按目录添加会复用 Root，通常不会重复。
- 特殊情况：如果一首深层文件先以“文件父目录”为 Root 添加，之后又以“更上层父文件夹”为 Root 添加，由于 RootId 和 RelativePath 均不同，可能形成两个条目。

### 10.7 Root ID 与 Track ID

- `root_id` 与 `track_id` 是两个独立的 `ulong` 命名空间，均使用 0-based 无符号十进制整数。
- 新增对象时从 `0` 开始寻找当前未占用的最小值；删除后释放的 ID 可在后续新增时复用。
- Track ID 不依赖路径、文件内容或哈希，因此同一路径删除后重新添加会重新分配当时的最小空闲 ID。
- ID 已释放后会被复用，所以删除 Track 时必须同时清除或替换播放状态、封面缓存；未来歌单引用也必须先解除。
- `position` 独立表达队列顺序；ID 复用不改变现有曲目的显示顺序。

### 10.8 路径安全检查

同时执行两种检查：

- 添加时：完整路径必须以 Root 前缀开头，相对路径不能以 `..` 开头，且不能再次是绝对路径。
- 恢复时：`Path.GetFullPath(Path.Combine(root.Path, relativePath))` 仍必须位于 Root 下。

用于防止手工修改 `userdata/playlists/library.cfg` 后越界访问其他文件。

### 10.9 恢复清理

`Restore()`：

- Root 目录不存在：删除 Root。
- Track 文件不存在：删除 Track。
- Track 对应的 Root 无效：删除 Track。
- 删除失联 Track 时同步删除对应封面缓存。
- 没有任何 Track 的 Root：删除 Root。
- 剩余 Track 重新规范为连续 `position 0..N-1`。
- 有变化时事务重写 `userdata/playlists/library.cfg`。

### 10.10 移除与清空

- 移除单曲：从 `Tracks` 删除；Root 下没有其他曲目时一起删除 Root。
- 移除后其余曲目重新规范为连续 `position 0..N-1`。
- 清空：直接替换为空 `LibraryState`；已释放的 ID 将在后续新增时从 `0` 起复用。
- 两者都会删除 `cache/covers/` 中对应的封面缓存文件，但不操作真实音乐文件。

---

## 11. 封面缓存

### 11.1 设计原则

按最终产品决策：

- 创建应用级封面缓存目录 `cache/covers/`。
- 缓存文件以曲目 Track ID 的十进制 `ulong` 字符串命名，例如 `cache/covers/42`。
- 缓存保存系统缩略图的原始字节，不做二次转码或重编码，因此文件扩展名不是固定的 `.jpg`/`.png`；实际样本为 BMP 数据。
- 缓存的图片在当前进程内解码为 `BitmapImage` 并挂到 `TrackItem.CoverImage`；磁盘缓存文件跨重启持久化。
- 启动阶段只读取已有缓存，不调用 Windows Shell 缩略图提供程序；Shell 回退仅用于新导入或用户主动选择/切歌的曲目。
- 移除歌曲、清空音乐库或启动恢复时清理失联曲目，会删除对应缓存；尚未实现与当前曲库无关的全目录孤儿扫描或源文件修改时间失效。

Windows 系统本身可能内部维护缩略图提供程序缓存；MicaTune 只读写自己的 `cache/covers/`。

### 11.2 触发时机

封面任务仍沿用原 3 路并发和调度结构，但启动阶段与按需阶段的 Shell 回退策略不同：

- 启动恢复音乐库：所有曲目按当前曲目优先排队，但 `allowShellFallback=false`，只读 `cache/covers/`。
- 打开文件或文件夹后：所有新增曲目允许 Shell 回退并写入缓存。
- 单击切歌、下一首、上一首或播放全部：目标曲目允许 Shell 回退。
- `MediaOpened`：仅再次确认缓存封面（`allowShellFallback=false`），因为选择曲目时已经发起允许 Shell 回退的任务，避免重复调用。

### 11.3 并发控制

```csharp
private const uint CoverDecodeWidth = 384;
private readonly HashSet<TrackItem> _coverLoads;
private readonly Dictionary<TrackItem, CancellationTokenSource> _coverTrackCancellations;
private readonly SemaphoreSlim _coverGate = new(3, 3);
private readonly CancellationTokenSource _coverCancellation = new();
```

- 最多 3 个封面读取同时进行。
- `_coverLoads` 按 `TrackItem` 对象防止同一曲目重复排队；复用数值 ID 的新曲目不会与旧任务冲突。
- 已有封面的 Track 不再读取。
- 应用关闭时取消全部任务；移除或清空曲目时取消对应在途任务，且不会在取消后提交缓存。
- 加载完成前再次确认 Track 仍在音乐库。
- 并发上限仍为 3；缓存命中和未命中都经过同一信号量。

### 11.4 实际读取流程

```text
EnsureCoverAsync(track, allowShellFallback)
  ↓
等待 _coverGate
  ↓
检查缓存 cache/covers/{track.Id}
  ├─ 存在且非空：
  │    StorageFile.GetFileFromPathAsync(cachePath)
  │    OpenReadAsync()
  │    BitmapImage { DecodePixelWidth = 384 }
  │    SetSourceAsync(stream)
  │    track.SetCover(cachedBitmap)
  │    结束
  │
  └─ 不存在、为空或解码失败：
       allowShellFallback == false?
         ├─ 是：结束，保留回退图标，不调用 Shell
         └─ 否：
              StorageFile.GetFileFromPathAsync(track.FilePath)
              ↓
              file.GetThumbnailAsync(
                  ThumbnailMode.MusicView,
                  384,
                  ThumbnailOptions.ResizeThumbnail)
              ↓
              检查 thumbnail
                ├─ null：放弃
                ├─ Type != ThumbnailType.Image：放弃，保留回退图标
                └─ Size == 0：放弃
              ↓
              thumbnail.Seek(0)
              BitmapImage { DecodePixelWidth = 384 }
              ↓
              SetSourceAsync(thumbnail)
              ↓
              thumbnail.Seek(0)
              CoverCacheService.SaveThumbnailAsync(...)
                └─ 写入 covers/{track.Id}.tmp → 原子替换 covers/{track.Id}
              ↓
              track.SetCover(bitmap)
```

`ThumbnailType.Image` 检查很关键：没有封面的音频可能返回系统通用图标，当前实现会把它当作 `Icon` 丢弃，继续显示自定义回退。启动阶段缓存未命中会直接结束，避免在窗口出现后调用 Shell 缩略图提供程序导致桌面图标闪烁；导入或用户主动选择时保留原系统缩略图读取流程与并发控制。缓存命中时直接读取本地文件；若缓存文件存在但无法解码，启动阶段按未命中结束，按需阶段则回退到系统缩略图流程并在成功后覆盖写入有效缓存。

### 11.5 UI 更新

列表：

- `TrackItem.CoverImage` 变化触发 `INotifyPropertyChanged`。
- `x:Bind CoverImage, Mode=OneWay` 自动更新对应行。

底部栏和正在播放页：

- 只有当该曲目是当前曲目时，封面加载完才触发 `StateChanged`。
- `MainWindow.UpdateUiState()` 更新 `PlayerArtworkImage` 和 `NowPlayingCoverImage`。

### 11.6 回退状态矩阵

| 条件 | 列表 | 底部播放栏 | 正在播放页 |
|---|---|---|---|
| 无曲目 | 不显示行 | 首字母 `M` | 音乐图标 |
| 当前曲目无封面 | 音乐图标 | 标题首字母 | 标题首字母 |
| 当前曲目有封面 | 封面 | 封面 | 封面 |
| 非当前曲目有封面 | 封面 | 不适用 | 不适用 |

### 11.7 已验证格式

- 带内嵌封面的 FLAC：成功提取并显示。
- 无封面的 WAV：返回非图片缩略图或被忽略，保持回退。
- 带内嵌封面的 FLAC 在 `0.1.0-alpha.3` 通过导入/选择流程首次读取后生成 `cache/covers/<TrackID>`（原始 BMP 缩略图，样本 589,878 字节），再次启动日志确认走 `Loaded cached cover` 路径。
- 无封面 WAV 不生成封面缓存文件。
- 启动缓存夹具验证：预置 `cache/covers/<TrackID>` 的曲目日志记录 `Loaded cached cover`；另一个无缓存曲目在启动阶段不调用 Shell、不写缓存文件。
- 历史实测封面读取约 40ms（本机样本，不代表所有文件）。

---

## 12. 主题、Mica 与标题栏

### 12.1 外观模式

枚举：

```csharp
public enum AppThemeMode
{
    System,
    Light,
    Dark
}
```

“设置 → 外观”的“选择模式”下拉框按以下顺序显示：

```text
跟随系统 → 深色 → 浅色
```

选择后立即更新 `RootGrid.RequestedTheme` 并持久化到 `userdata/config/autoexec.cfg`。

### 12.2 XAML 主题

`ApplyTheme`：

```text
System → ElementTheme.Default
Light  → ElementTheme.Light
Dark   → ElementTheme.Dark
```

设置到 `RootGrid.RequestedTheme`，主题资源向所有子控件传播。

### 12.3 Mica

构造函数中设置：

```csharp
SystemBackdrop = new MicaBackdrop
{
    Kind = MicaKind.Base
};
```

`RootGrid` 背景透明，页面大面积容器使用半透明 Fluent 资源，不绘制复杂背景图。仅当 Windows 的 `UISettings.AdvancedEffectsEnabled` 与 MicaTune 的“透明效果”开关同时为真时启用 Mica；否则 `SystemBackdrop=null`，窗口改用纯色背景（深色 `#202020`、浅色 `#F3F3F3`）。监听 `AdvancedEffectsEnabledChanged`，系统设置变化时实时更新开关可用状态与窗口背景。

当前实现只根据 `UISettings.AdvancedEffectsEnabled` 和应用内的透明效果偏好切换 `MicaBackdrop` / 纯色背景，没有检查操作系统版本或 Mica 能力。Mica 是 Windows 11 的视觉材料；Windows 11 环境已验证 Mica 表面正常，一般 Windows 10 环境目前也未观察到运行异常，但 Windows 10 Build 19041 及以上版本上实际采用何种背景材质、降级形态和开关视觉语义尚未正式记录。当前已接受的产品路线是保持渐进增强，不增加强制 OS 版本门控或 Acrylic 分支，仅在出现具体 issue 时重新评估。

### 12.4 标题栏主题联动

- 监听 `RootGrid.ActualThemeChanged`。
- 每次实际主题改变时重新设置 `AppWindow.TitleBar`。
- 系统模式下 `ElementTheme.Default` 跟随 Windows 应用主题。
- 不强制 `CoreWebView2Profile.PreferredColorScheme`，因为项目已不使用 WebView。

### 12.5 系统强调色

所有主要强调色使用：

- `AccentFillColorDefaultBrush`
- `AccentTextFillColorPrimaryBrush`
- `AccentButtonStyle`

没有在业务 UI 中硬编码“Windows 默认蓝”；仅在 `UISettings` 读取失败时使用 `#0078D4` 作为兜底。系统强调色变化时，按钮、选中标记、播放圆按钮等会随之变化。

### 12.6 手动主题色覆盖

- `AccentColorPalette` 保存从 Windows 11 设置“颜色”页采样得到的 36 个预设颜色（4×9 色板）及中文名称。
- “跟随系统”使用 `UISettings.GetColorValue(UIColorType.Accent)` 及 `AccentLight1..3`、`AccentDark1..3`。
- 手动颜色根据基础色计算 `Light1..3`（向白色混合 10%/20%/30%）与 `Dark1..3`（向黑色混合 10%/20%/30%）。
- `ApplyAccentColor` 原地更新当前主题实际使用的 `AccentFillColor*`、`AccentTextFillColor*`、`AccentButtonBackground*` 及相关强调色画刷，因此 `AccentButtonStyle`、导航指示、滑块、开关和自绘图标会同步更新。
- 深色主题使用 `Light2/Light3` 作为填充和强调文字，浅色主题使用 `Dark1/Dark2/Dark3`；主题切换时重新计算写回。
- 监听 `UISettings.ColorValuesChanged` 更新系统色预览与系统强调色。

---

## 13. 数据目录与持久化格式

### 13.1 数据目录选择

`AppPaths.DataDirectory` 使用懒加载，只解析一次。

优先级：

1. `%LocalAppData%\MicaTune`
2. 可执行文件旁的 `MicaTuneData`
3. `%TEMP%\MicaTune`

每个候选目录都会先创建完整子目录树，再进行可写探测：

```text
创建 cache / cache/covers / userdata / userdata/config / userdata/playlists
写入 .write-test-{PID}
删除探测文件
```

全部失败时直接创建临时目录及其子目录并返回。`AppPaths` 只在进程首次访问时解析一次，但各服务保存时会再次确保自己的父目录存在。

### 13.2 数据文件

```text
{DataDirectory}/
├─ cache/
│  ├─ micatune.log
│  ├─ playback-states.cfg
│  └─ covers/
│     └─ <TrackID>                 （十进制 ulong，原始缩略图字节）
└─ userdata/
   ├─ config/
   │  └─ autoexec.cfg
   └─ playlists/
      └─ library.cfg
```

首次启动后，`AppPaths` 创建全部目录；`AppLog.EnsureLogFile()` 创建空的 `cache/micatune.log`；`PlaybackStateService`、`PreferencesService` 和 `LibraryService` 在当前 CFG 不存在时事务写入默认 CFG。旧结构化 JSON 是否存在不影响该流程，也不会被读取或修改。每个文件只保存自己的职责范围，不跨 `cache`/`userdata` 边界。

### 13.3 CFG 通用持久化规则

三个 cfg 均采用 D-022 定义的命令式语法、UTF-8 无 BOM 和 LF 结尾；每个文件以独立的 `version <n>` 作为该文件类型的持久化 schema 版本头。当前 `autoexec.cfg` 与 `playback-states.cfg` 为 `version 1`，`library.cfg` 为 `version 2`。完整语法、命令表和规范写出规则见 D-022。

- C++ `MicaTune.Config.Core` 负责纯内存 Lexer/Parser/Serializer；`MicaTune.Config.Native` 提供 C ABI。
- C# 中性 `ConfigDocument`/`ConfigCommand`/`ConfigArgument` 是临时持久化 DTO；内存中的 `AppPreferences`、`AppPlaybackState`、`LibraryState` 仍为权威运行时数据。
- `ConfigFileTransaction` 通过 `MicaTune.Storage.Native` 完整读取字节，先完成解析、映射和业务校验，再替换内存状态。
- 保存时先在内存中完成领域映射和语义校验（例如 `library.cfg` 的 ID、Root 引用和连续 `position`），再序列化并执行 Parser 语法往返校验，最后由 `Storage.Native` 写入目标目录内排他临时文件、调用 `FlushFileBuffers`，并使用 Windows 原子替换提交；失败时旧文件保持并清理临时文件。
- CFG 已存在但语法、版本或业务语义无效时记录错误并回退默认状态，加载阶段不主动覆盖原文件。
- 未知命令忽略；标量设置命令重复出现时最后一次生效；`root`/`track` 是声明式记录，`track` 的业务顺序由显式 `position` 决定。

### 13.4 `cache/playback-states.cfg`

只保存缓存型播放状态：

```cfg
version 1
current_track_id 42
position_seconds 42.75
```

默认值：

| 命令 | 默认 |
|---|---|
| `current_track_id` | `""`（无当前曲目） |
| `position_seconds` | `0` |

- 空参数 `""` 映射为 `null` 当前曲目；非空值必须是 `ulong` 十进制 ID，旧十六进制 ID 会被拒绝并按默认播放状态回退。
- 文件缺失时直接写入默认 CFG，不读取旧 `playback-states.json`。
- 加载或保存异常写入日志并回退默认值或忽略失败；损坏 CFG 不会被主动覆盖。
- `PositionSeconds` 在 ViewModel 中约束为非负；启动恢复若超过曲目时长，会按现有规则回退到结束前约 50ms。

### 13.5 `userdata/config/autoexec.cfg`

保存用户偏好设置：

```cfg
version 1
repeat_mode One
shuffle true
volume 0.35
muted false
volume_wheel_step_percent 2
theme_mode Dark
transparency true
accent_color #0078D4
```

默认值：

| 命令 | 默认 |
|---|---|
| `repeat_mode` | `All` |
| `shuffle` | `false` |
| `volume` | `0.8` |
| `muted` | `false` |
| `volume_wheel_step_percent` | `2`（0 表示禁用，技术范围 0～100） |
| `theme_mode` | `System` |
| `transparency` | `true` |
| `accent_color` | `""`（跟随 Windows 系统强调色） |

- 每次启动由 `PreferencesService.Load()` 事务读取并映射，`PlaybackCoordinator` 对音量和 `VolumeWheelStepPercent` 做范围规范化，`AppearanceState` 对主题色做格式规范化；`MainWindow` 立即应用外观、透明效果和主题色。
- `volume_wheel_step_percent` 默认 `2`；非有限值回退 `2`，其余限制在 `0`～`100`。当前暂无设置 UI，可由 `autoexec.cfg` 手动修改或通过 `PlayerViewModel.SetVolumeWheelStepPercent(double)` 预留接口写入。
- 所有用户设置变化只写此文件并采用原子替换；程序重写 CFG 时不保留手工注释和原行顺序。
- 加载或保存异常写入日志并回退默认值或忽略失败；损坏 CFG 不会被主动覆盖。

### 13.6 `userdata/playlists/library.cfg`

`version 2` 音乐库保存 Root、曲目引用与显式顺序：

```cfg
version 2
root 0 "D:\Music\Library"
track 2 0 0 "Artist\Album\first.flac" "first"
track 0 0 1 "Artist\Album\second.flac" "second"
```

- `root_id`、`track_id` 和 `position` 均以不带引号的 Invariant 十进制整数写出；`root_id`/`track_id` 为 `ulong`，`position` 为连续的 0-based `0..N-1`。
- `LibraryService` 构造时若 CFG 不存在，立即写入空的 `version 2` 曲库；旧 `library.json` 不会读取或迁移。
- 映射器校验版本、参数数量、十进制 ID、重复 Root/Track ID、孤立 Track、连续 position；任一错误使整个文件回退为空库。
- 文件行顺序不承担业务顺序，加载后按显式 `position` 排序；规范写出同样按 `position` 输出。
- 新增 Root/Track 使用各自命名空间中的最小空闲 `ulong`；删除或清空后空闲 ID 可复用。
- 目录/文件存在性检查、Track 到 Root 解析、路径越界检查、去重和恢复清理保持有效。
- 加载损坏或不支持的 CFG 时回退为空库且不在加载阶段覆盖；用户后续修改曲库时才会写入新的 v2 内容。

### 13.7 `cache/micatune.log`

日志文件位置为 `cache/micatune.log`，启动时确保存在；格式和错误处理见第 14 节。

### 13.8 旧版根目录布局兼容性

`0.1.0-alpha.4` 已移除旧版根目录布局的迁移兼容：

- 不再读取或迁移数据根目录下的 `library.json`、`playback-state.json`、`micatune.log`。
- 运行时服务只使用 `userdata/playlists/library.cfg`、`cache/playback-states.cfg`、`userdata/config/autoexec.cfg` 和 `cache/micatune.log`。
- 若根目录仍残留旧版文件，它们不会被读取、改写或删除；缺少新结构文件时，启动流程会静默创建默认新文件。
- 当前兼容策略不提供旧布局自动迁移；旧文件保持原样，需要保留旧数据时只能手动转换或重新添加音频。

### 13.9 Beta 阶段兼容策略与旧文件处理

- `0.1.0-alpha.*` 已完成历史使命，不提供跨版本兼容性保证；schema、命令语义和默认数据在 alpha 阶段可直接调整，不要求为旧 alpha 数据增加迁移层。
- `0.1.0-beta.1` 起进入功能冻结与稳定化阶段：不再主动改变 CFG schema、外部行为、默认值或数据职责；必要的破坏性缺陷修复必须明确记录、完成回归验证，并作为 Beta 兼容变化处理。
- `playback-states.json`、`autoexec.json` 与 `library.json` 不再读取、迁移或写入；若它们已经存在，应用会保持原文件不变并直接创建或使用当前 CFG。
- `library.cfg v1` 按不支持版本处理并回退为空库，加载阶段不覆盖；用户后续修改曲库时会保存为 v2。
- CFG schema 版本按文件类型独立维护；当前 `autoexec.cfg` 与 `playback-states.cfg` 为 v1，`library.cfg` 为 v2。
- `0.1.0` 正式版发布后，正式版建立的数据格式、行为和约定成为后续版本的兼容基线；此后不兼容变化需要版本提升与迁移设计。

---

## 14. 日志与错误处理

### 14.1 AppLog

日志文件：

```text
{DataDirectory}/cache/micatune.log
```

单行格式：

```text
2026-12-23T23:31:32.1234567+08:00 [INFO] message
2026-12-23T23:31:32.1234567+08:00 [ERROR] message: exception
```

特点：

- 静态全局锁，线程安全。
- 同步追加。
- `AppLog.EnsureLogFile()` 在启动时创建空日志文件；文件缺失时后续追加会自动重建。
- 目录或写入失败时静默忽略，日志永不阻止应用启动。

当前会记录：

- 打开媒体文件。
- `Media opened` 和时长。
- `Media ended`。
- `Media failed`。
- 封面读取成功（原始读取或缓存命中）。
- 封面缓存读取/写入异常。
- 文件/文件夹选择器异常。
- 添加、扫描、拖放异常。
- 状态加载/保存异常。

注意：媒体打开失败日志包含完整源路径，日志只保存在本地。

### 14.2 用户可见反馈

使用底部右侧 `InfoBar`：

| 场景 | 级别 | 关闭 |
|---|---|---|
| 添加成功 | Informational | 2.8 秒 |
| 重复歌曲 | Informational | 2.8 秒 |
| 空文件夹 | Informational | 2.8 秒 |
| 随机开启/关闭 | Informational | 2.8 秒 |
| 循环模式切换 | Informational | 2.8 秒 |
| 主题切换 | Informational | 2.8 秒 |
| 无法打开选择器 | Error | 手动 |
| 无法打开媒体 | Error | 手动 |
| 播放失败 | Error | 手动 |
| 扫描/拖放失败 | Error | 手动 |

### 14.3 状态异常

| 情况 | 行为 |
|---|---|
| 目录或文件缺失 | 启动时静默创建目录、空日志与当前版本默认 CFG；旧结构化 JSON 不参与读取 |
| `userdata/playlists/library.cfg` 损坏或版本不支持 | 记录错误、按空库启动，不覆盖损坏文件 |
| `cache/playback-states.cfg` 损坏或版本不支持 | 记录错误、使用默认播放状态，不覆盖损坏文件 |
| `userdata/config/autoexec.cfg` 损坏或版本不支持 | 记录错误、使用默认偏好，不覆盖损坏文件 |
| 旧结构化 JSON 或 `library.cfg v1` 存在 | 保持原文件不变但完全忽略，当前 CFG 缺失时创建默认当前版本文件 |
| 状态/偏好保存失败 | 记录错误，播放继续 |
| 音源文件消失 | 启动恢复时从库中移除、重排 `position` 并删除对应封面缓存 |
| 媒体格式不支持 | `MediaFailed` → InfoBar Error |
| 封面缓存无法解码 | 记录日志，回退到系统缩略图流程；成功时覆盖写入有效缓存 |
| 封面读取失败 | 记录日志，保留回退图标 |
| 弹窗被关闭 | 保持当前状态不变 |

---

## 15. 核心类与接口速查

### 15.1 `PlayerViewModel`

`PlayerViewModel` 是页面与播放栏当前使用的 UI 门面，内部已拆分为四个职责组件；它保留属性/方法投影和跨组件编排，不再直接持有封面任务表、外观字段或 `PlaybackEngine`。

主要公开属性：

| 属性 | 类型 | 说明 |
|---|---|---|
| `FilteredTracks` | `ObservableCollection<TrackItem>` | 列表绑定源 |
| `Tracks` | `IReadOnlyList<TrackItem>` | 完整队列 |
| `CurrentTrack` | `TrackItem?` | 当前曲目 |
| `HasTracks` | `bool` | 音乐库非空 |
| `HasVisibleTracks` | `bool` | 搜索结果非空 |
| `TrackCount` | `int` | 完整数量 |
| `VisibleTrackCount` | `int` | 过滤后数量 |
| `IsPlaying` | `bool` | 是否播放中 |
| `IsBusy` | `bool` | 是否正在打开媒体 |
| `IsMuted` | `bool` | 静音 |
| `Shuffle` | `bool` | 随机 |
| `Volume` | `double` | 0～1 |
| `VolumeWheelStepPercent` | `double` | 滚轮每档音量百分比，默认 2；0 表示禁用 |
| `RepeatMode` | `RepeatMode` | 循环模式 |
| `ThemeMode` | `AppThemeMode` | 外观模式 |
| `TransparencyEnabled` | `bool` | MicaTune 透明效果偏好 |
| `AccentColorHex` | `string?` | 手动主题色；`null` 表示跟随系统 |
| `Position` | `TimeSpan` | 当前进度 |
| `Duration` | `TimeSpan` | 总时长 |
| `ProgressValue` | `double` | 0～1000 |
| `SearchQuery` | `string` | 搜索词 |
| `CurrentTitle` | `string` | 当前标题或占位 |
| `CurrentMeta` | `string` | 格式与相对路径 |
| `PlaybackStatusText` | `string` | 中文状态 |
| `RepeatModeLabel` | `string` | 中文模式 |
| `ThemeModeLabel` | `string` | 中文主题 |

主要方法：

| 方法 | 说明 |
|---|---|
| `InitializeAsync()` | 恢复音乐库和当前曲目 |
| `ApplySearch(string?)` | 更新过滤结果 |
| `AddFilesAsync(...)` | 添加多个文件 |
| `AddScannedFolderAsync(...)` | 添加预扫描文件夹 |
| `OpenExternalFileAsync(filePath)` | 打开安装器或命令行传入的受支持文件；必要时加入音乐库并立即播放 |
| `RemoveTrackAsync(id)` | 移除单曲 |
| `ClearLibrary()` | 清空库 |
| `SelectTrackAsync(track, autoplay, startAt, allowShellFallback)` | 触发封面检查并委托 `PlaybackCoordinator` 打开曲目 |
| `TogglePlayPauseAsync()` | 委托引擎播放/暂停 |
| `PlayAllAsync()` | 委托引擎从第一首播放 |
| `NextAsync(bool)` | 委托引擎下一首，并按需显示队列结束提示 |
| `PreviousAsync()` | 委托引擎上一首或回到开头 |
| `SeekToFraction(double)` | 委托引擎按 0～1 定位并处理状态落盘 |
| `SeekBy(TimeSpan)` | 委托引擎相对定位并保存状态 |
| `SetVolume(double)` | 委托引擎设置音量并保存偏好 |
| `SetVolumeWheelStepPercent(double)` | 设置并保存滚轮步长（后续设置 UI 的预留接口） |
| `ToggleMute()` | 委托引擎切换静音并保存偏好 |
| `ToggleShuffle()` | 委托引擎切换随机并保存偏好 |
| `CycleRepeatMode()` | 委托引擎切换循环并保存偏好 |
| `SetThemeMode(mode)` | 设置外观 |
| `SetTransparencyEnabled(bool)` | 设置透明效果偏好 |
| `SetAccentColor(string?)` | 设置手动主题色或恢复跟随系统 |
| `SavePlaybackState()` | 通过 CFG 事务写 `cache/playback-states.cfg` |
| `SavePreferences()` | 通过 CFG 事务写 `userdata/config/autoexec.cfg` |
| `SaveState()` | 依次保存播放状态与用户偏好 |
| `Dispose()` | 取消封面任务、由 `PlaybackCoordinator` 保存状态并释放 `PlaybackEngine` |

事件：

| 事件 | 触发 |
|---|---|
| `StateChanged` | 需要刷新底部栏/正在播放/列表选中 |
| `LibraryChanged` | 曲目集合或过滤结果变化 |
| `Notification` | 需要 InfoBar 轻量通知 |

内部职责组件：

| 组件 | 文件 | 职责 |
|---|---|---|
| `LibraryTrackCollection` | `ViewModels/LibraryTrackCollection.cs` | 完整曲目集合、搜索过滤集合、查询、按 ID/引用查找与单一变更事件 |
| `CoverScheduler` | `ViewModels/CoverScheduler.cs` | 封面缓存与 Shell 回退任务、并发门控、按曲目/全部取消、完成通知 |
| `AppearanceState` | `ViewModels/AppearanceState.cs` | 外观模式、透明效果、强调色规范化与偏好快照读写 |
| `PlaybackCoordinator` | `ViewModels/PlaybackCoordinator.cs` | 持有引擎与持久化服务，处理播放命令、引擎事件、节流保存和错误事件转发 |

### 15.2 `PlaybackEngine`、`PlaybackCoordinator` 与 `PlaybackService`

`micatune::playback::PlaybackEngine`（C++20，`src/MicaTune.Engine.Core/`）：

- 以 Pimpl 门面承载线程安全命令邮箱；UI、缓存和后台线程可并发提交命令或后端事件，状态机只在注入的执行器上串行写入。
- 默认 `SerialPlaybackExecutor` 使用专用播放控制线程；测试可注入 `ManualPlaybackExecutor` 获得确定性顺序。`Flush` 用于建立跨线程完成屏障。
- 命令通过 `std::future` 返回结果但不阻塞发送线程；状态通过不可变 `PlaybackSnapshot` 原子发布；事件回调在播放控制执行域触发，UI 适配层负责再投递到 UI 线程。
- 相邻 `PositionChangedEvent`/`DurationChangedEvent` 在邮箱尾部合并为最新值；命令保持 FIFO，关停会排空已接收工作并 join 执行器。
- `IPlaybackBackend` 只定义纯 C++ 后端契约和 `BackendEvent`，不包含 WinRT、WinUI 或 `MediaPlayer` 类型；媒体打开/失败事件携带单调源版本，过期事件被忽略。
- `TrackData` 使用强类型 `TrackId`/`RootId` 和 `std::filesystem::path` 路径类型，不把十进制 ID 或路径文本格式化职责带入状态机。
- 当前已覆盖原 C# 引擎的核心行为，并直接落实单曲随机队尾边界与选择后立即发出 `StateSaveRequested`。它仍是迁移候选实现，尚未接入 App；当前运行的权威实现仍是 C# `PlaybackEngine`。

`micatune::appcore::PlaybackCoordinator`（C++20，`src/MicaTune.AppCore/`）：

- 包装 `ConfigFacade` 与 `micatune::playback::PlaybackEngine`，加载并规范化 `autoexec.cfg`/`playback-states.cfg`，通过可注入 `IClock` 控制节流。
- `Restore` 将恢复队列、当前曲目与位置并保持暂停，绝不自动播放；初始恢复不覆盖持久化的播放位置。
- 偏好 setter 立即持久化；位置更新按 5 秒、定位按 350ms 节流；暂停、切歌、移除替代、清空与 `Dispose` 立即保存。
- 保存失败保留当前内存状态并通过 `SaveResult`/保存结果回调返回，不生成 UI 文案；连续失败由 `ConfigFacade` 按三个作用域去重，成功保存后重置。
- 移除当前曲目时按删除位置附近的替代曲目暂停选择；清空或移除最后曲目后保存空播放状态；`Dispose` 幂等保存并排空/释放引擎与后端。
- 当前仅由 `MicaTune.AppCore.Tests` 使用假 `IPlaybackBackend`、手动执行器、可控时钟和可注入失败存储验证，尚未接入 App。

`MicaTune.Engine.PlaybackEngine`（纯 C#，`src/MicaTune.Engine/PlaybackEngine.cs`）：

- 持有完整播放队列、当前 `TrackData`、随机历史和重复模式。
- 处理异步加载版本、待定位/待自动播放、媒体打开/结束/失败、时长/进度和播放状态机。
- 通过 `IPlaybackBackend` 调用平台后端，并对外发送 `StateChanged`、`StateSaveRequested`、`PlayingChanged`、`PositionUpdated`、`TrackOpened`、`DurationUpdated`、`OpenFailed` 和 `PlaybackFailed`。
- 不引用 WinUI、WinRT、`StorageFile`、`MediaPlayer`、App 服务或持久化实现。
- 当前行为由 `tests/MicaTune.Engine.Tests` 通过假 `IPlaybackBackend` 固化；长期路线中的 C++20 重写必须在等价行为测试通过后再替换并删除 C# 实现。

`MicaTune.App.Services.PlaybackService`（实现 `IPlaybackBackend`）：

- 封装 `MediaPlayer` 与 SMTC。
- 将 `PlaybackBackendState`、媒体事件、位置和时长派发回 UI 线程；`MediaOpened` 携带当前活动源版本。
- 实现 `SetSourceAsync(string, long, CancellationToken)`、`TrySetPosition(TimeSpan)`、`ClearSource()`、`Play()`、`Pause()`、`UpdateMetadata(TrackData)`、`UpdateTransportStatus(bool)` 和 `Dispose()`。
- 记录最新请求版本与当前活动源版本，过期或已取消的 `StorageFile` 解析结果不会覆盖 `_player.Source`。

`MicaTune.ViewModels.PlaybackCoordinator`：

- 持有 `PlaybackEngine`、`PlaybackStateService`、`PreferencesService` 和 `AppearanceState`。
- 把播放操作委托给引擎，并按既有规则保存播放状态与完整用户偏好。
- 订阅引擎事件，保留节流落盘和错误转发语义；向 `PlayerViewModel` 暴露状态变化、曲目打开、时长更新和失败事件。

该边界用于把播放规则、平台后端和 UI 协调分开。C++20 核心与 270 项假后端/多线程测试已作为迁移预研落地；`MicaTune.Runtime`、`MicaTune.AppCore` 的 alpha.1 基础、曲库生命周期/扫描及偏好/播放协调切片也已在独立静态库与测试中落地。在 C++ AppCore、C++/WinRT 前端和 Windows 媒体后端完成并一次性切换前，C# 引擎继续是 App 的权威实现。

### 15.3 `LibraryService`

方法：

- `Restore()`
- `ScanFolder(string)`
- `AddFiles(IEnumerable<string>)`
- `AddScannedFolder(string, IReadOnlyList<string>)`
- `RemoveTrack(string)`
- `ClearTracks()`

`AddFiles`、`AddScannedFolder`、`RemoveTrack` 与 `ClearTracks` 在首次修改前会确保现有 CFG 已加载，避免调用方遗漏 `Restore()` 时用空状态覆盖已有曲库。新增文件会先过滤并稳定排序，再分配 ID 与 `position`；返回顺序和持久化顺序一致。

### 15.4 存储、缓存与路径服务

- `PlaybackStateService`
  - `Load() → AppPlaybackState`
  - `Save(AppPlaybackState)`
  - 读写 `cache/playback-states.cfg`；CFG 缺失时直接写入默认状态，不读取旧 JSON。
- `PreferencesService`
  - `Load() → AppPreferences`
  - `Save(AppPreferences)`
  - 读写 `userdata/config/autoexec.cfg`；CFG 缺失时直接写入默认偏好，不读取旧 JSON。
- `ConfigFileTransaction`
  - 通过 `Storage.Native` 完整读取字节，调用 `Config.Native` 解析和规范化；服务在写入前先执行领域映射器语义校验，再由事务层执行语法往返校验与原子写入。
  - 不解释业务命令；映射与校验由 `AppPreferencesConfigMapper`、`PlaybackStateConfigMapper` 和 `LibraryConfigMapper` 负责。
- `ConfigNativeClient` / `StorageNativeClient`
  - 封装 `MicaTune.Config.Native` 与 `MicaTune.Storage.Native` 的 C ABI、诊断复制、UTF-8 路径、内存释放和错误转换。
- `CoverCacheService`
  - `TryGetExistingPath(string trackId, out string path)`
  - `SaveThumbnailAsync(string trackId, StorageItemThumbnail thumbnail, CancellationToken cancellationToken)`
  - `Delete(string trackId)`
  - 负责 Track ID 路径安全校验、空文件判断、原始缩略图字节的临时文件写入/原子替换以及删除指定缓存。
- `AppPaths`
  - `DataDirectory`
  - `CacheDirectory` / `CoversDirectory`
  - `LogPath` / `PlaybackStatesPath`
  - `UserDataDirectory` / `ConfigDirectory` / `AutoExecPath`
  - `PlaylistsDirectory` / `LibraryPath`
  - 解析可写数据根目录并创建完整子目录树。
- `AppLog`
  - `EnsureLogFile()`
  - `Info(string)` / `Error(string, Exception)`
  - 写入 `cache/micatune.log`。

### 15.5 模型

`TrackData`（`MicaTune.Engine`）：

```csharp
record TrackData(
    string Id,
    string RootId,
    string RelativePath,
    string FilePath,
    string Title,
    string FileName,
    string Extension)
```

`TrackItem`：

- 不可变身份属性：`Id / RootId / RelativePath / FilePath / Title / FileName / Extension`
- 可变通知属性：`DurationText / CoverImage / HasCover`
- 静态工具：`FormatTime(TimeSpan)`

`LibraryRoot`：

- `Id`：`ulong`。
- `Path`：规范化后的绝对目录路径。

`TrackEntry`：

- `Id` / `RootId`：`ulong`。
- `Position`：`int`，0-based 连续顺序。
- `RelativePath` / `Title`：字符串。

当前 C# `MicaTune.Engine.TrackData` 和 App `TrackItem` 继续使用十进制字符串形式传递 ID，以避免无必要地改动 C# 播放引擎与 UI 契约；C# 持久化领域模型和 CFG 使用 `ulong`。C++ `micatune::playback::TrackData` 已使用 `TrackId`/`RootId` 强类型和 `std::filesystem::path`。

`MicaTune.AppCore` 的 C++20 领域模型包括：

- `AppPreferences`：循环模式、随机、音量、静音、滚轮步长、主题模式、透明效果与可选主题色。
- `AppPlaybackState`：`std::optional<TrackId>` 当前曲目与位置秒数。
- `LibraryState`：`LibraryRoot` 与 `TrackEntry` 集合；Root/Track ID 复用 `micatune::playback` 的数字强类型，路径使用 `std::filesystem::path`。
- `IConfigStore`：按路径键读写完整字节的注入接口；当前测试使用内存存储，Windows 适配器后续包装 `MicaTune.Storage.Native`。
- `ConfigFacade`：负责缺失默认文件的创建、解析/映射、往返校验、原子写入委托，并返回带作用域的 `SaveResult`；按 `Preferences`/`PlaybackState`/`Library` 独立跟踪连续失败段，成功保存仅重置对应作用域。
- `SaveResult`：包含作用域、成功状态、结构化 `Error` 与 `repeated_failure`；`ShouldNotify()` 仅在失败连续段的首个失败时为真，不携带 UI 文案。
- `IClock` / `SteadyClock`：可注入的单调时钟接口，供播放协调器执行 5 秒位置节流与 350ms 定位节流。
- `PlaybackCoordinator` / `PlaybackRestoreResult` / `SaveStateResult`：持有引擎与配置门面，恢复偏好/当前曲目/位置且不自动播放，处理偏好即时保存、播放状态节流/立即保存、移除/清空状态与幂等 Dispose；支持结构化保存结果回调。
- `ILibraryFileSystem`：注入绝对路径规范化、文件/目录检查、父目录获取、递归文件枚举和平台路径比较。
- `ICoverCache`：按数字 Track ID 删除封面缓存的注入接口；曲库服务忽略缓存删除失败，不影响曲库状态。
- `TryGetContainedRelativePath`：基于规范化绝对路径、Root 组件前缀和路径比较器计算相对路径，拒绝跨根、根自身和越界路径，并保留 `..Song.mp3` 等合法文件名。
- `LibraryService`：负责 `Restore`、`ScanFolder`、`AddFiles`、`AddScannedFolder`、`RemoveTrack`、`ClearTracks` 与当前曲目数据构建；保留稳定排序、独立最小空闲 ID、连续 `position`、格式白名单、失联清理和保存失败时保留内存状态的语义。
- `LibraryOperationResult<T>` / `LibraryRestoreResult`：曲库操作返回结果、可选 `SaveResult` 和加载/配置错误；不生成 UI 文案。

`LicenseDocumentView`：

```csharp
record LicenseDocumentView(string Title, string Text)
```

- 仅作为许可页 `ContentControl` 的临时展示内容；切换文档时创建新实例以触发 `ContentThemeTransition`。
- 正文加载失败时使用页面提供的错误文本，不改变持久化或许可注册表。

`UserNotification`：

```csharp
record UserNotification(string Message, bool IsError = false)
```

`AccentColorOption`：

- 表示 Windows 设置色板中的一个主题色选项。
- 持有 `Id / Name / ColorHex / SwatchBrush / CheckBrush` 和选择状态通知。
- 定义在独立的 `AccentColorOption.cs` 中。

`AccentColorPalette`：

- 定义在独立的 `AccentColorPalette.cs` 中。
- 提供 36 个预设颜色、十六进制颜色解析与规范化。

`AppPlaybackState`：

- 仅保存 `CurrentTrackId`（`ulong?`，默认 `null`）和 `PositionSeconds`（默认 `0`）。
- `RepeatMode` 定义在 `MicaTune.Engine`；`AppThemeMode` 和 `UserNotification` 定义在 App 模型中。

`AppPreferences`：

- `RepeatMode`（默认 `All`）
- `Shuffle`（默认 `false`）
- `Volume`（默认 `0.8`）
- `IsMuted`（默认 `false`）
- `VolumeWheelStepPercent`（默认 `2`；`0` 表示禁用，范围 `0`～`100`；另有默认/最小/最大常量）
- `ThemeMode`（默认 `System`）
- `TransparencyEnabled`（默认 `true`）
- `AccentColorHex`（默认 `null`，表示跟随系统）

### 15.6 `WatermarkOverlay`

- 文件：`src/MicaTune.App/Controls/WatermarkOverlay.xaml(.cs)`。
- 类型：`public sealed partial class WatermarkOverlay : UserControl`。
- 编译条件：仅 `EnableWatermark=true` 时包含该类型和 XAML 页面；默认由 `Version` 的 `-alpha`/`-beta`/`-rc` 预发布后缀触发，命令行覆盖仅限本地诊断。
- 职责：渲染全窗口 `testing` 水印，自行处理画布尺寸、裁剪、重复排布和窗口缩放响应。
- 挂载接口：`AttachTo(Grid root)` 创建控件，设置 `Row=0`、`RowSpan=RowDefinitions.Count`，并追加到目标 Grid 的最后。
- 主要常量：水平间距 180、垂直间距 96、画布冗余 120、重建阈值 24。
- 不依赖 `PlayerViewModel`、`PlaybackService`、持久化或网络，仅作为纯视觉叠加层存在。

---

## 16. 构建、运行与发布产物

### 16.1 Visual Studio

1. 打开 `MicaTune.sln`。
2. 选择 `Debug | x64` 或 `Release | x64`。
3. 生成 `MicaTune.App`。

### 16.2 命令行

Debug：

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' `
  '.\src\MicaTune.App\MicaTune.App.csproj' `
  /restore /m /p:Configuration=Debug /p:Platform=x64 /p:NuGetAudit=false /v:minimal
```

Release：

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' `
  '.\MicaTune.sln' `
  /restore /m /p:Configuration=Release /p:Platform=x64 /p:NuGetAudit=false /v:minimal
```

原生 C++20 项目、六套原生测试、两套托管测试和两个独立 C++/WinRT 验证工程（WinUI 3 最小验证与 MediaPlayer/SMTC 契约探针）已纳入 `MicaTune.sln`，上面的 Release 命令会一并构建 `Config.Core`、`Config.Native`、`Storage.Native`、`Runtime`、`AppCore`、`Engine.Core` 和 `tests/`；Debug 全量构建使用同一命令并将配置改为 `Debug`。运行八套自动化测试：

```powershell
& '.\tests\MicaTune.Config.Tests\bin\x64\Debug\MicaTune.Config.Tests.exe'
& '.\tests\MicaTune.Config.Native.Tests\bin\x64\Debug\MicaTune.Config.Native.Tests.exe'
& '.\tests\MicaTune.Storage.Tests\bin\x64\Debug\MicaTune.Storage.Tests.exe'
& '.\tests\MicaTune.Engine.Core.Tests\bin\x64\Debug\MicaTune.Engine.Core.Tests.exe'
& '.\tests\MicaTune.Runtime.Tests\bin\x64\Debug\MicaTune.Runtime.Tests.exe'
& '.\tests\MicaTune.AppCore.Tests\bin\x64\Debug\MicaTune.AppCore.Tests.exe'
& '.\tests\MicaTune.App.Config.Tests\bin\x64\Debug\net11.0-windows10.0.26100.0\win-x64\MicaTune.App.Config.Tests.exe'
& '.\tests\MicaTune.Engine.Tests\bin\x64\Debug\net11.0\MicaTune.Engine.Tests.exe'
```

Release 测试使用对应的 `Release` 输出目录。

C++/WinRT WinUI 3 最小验证程序用于真实窗口、XAML、绑定、异步事件、资源与 UI Automation 检查，不是无界面自动化测试：

```powershell
& '.\tests\MicaTune.WinUI.Validation\bin\x64\Debug\MicaTune.WinUI.Validation.exe'
```

C++/WinRT MediaPlayer/SMTC 契约探针不属于八套自动化测试基线；它在唯一临时目录中生成 PCM WAV 夹具并在退出时清理，输出线程亲和性、异步隔离与命令回调检查结果：

```powershell
& '.\tests\MicaTune.MediaPlayer.Probe\bin\x64\Debug\MicaTune.MediaPlayer.Probe.exe'
```

Release 验证使用对应的 `Release` 输出目录。

### 16.3 输出路径

Debug：

```text
src\MicaTune.App\bin\x64\Debug\net11.0-windows10.0.26100.0\win-x64\
```

Release：

```text
src\MicaTune.App\bin\x64\Release\net11.0-windows10.0.26100.0\win-x64\
```

可执行文件：

```text
MicaTune.exe
```

### 16.4 发布目录特点

- 普通 Debug/Release 输出因为 `WindowsAppSDKSelfContained=true`，目录文件较多，但仍依赖本机 .NET 11 Runtime。
- 包含大量 Windows App SDK/WinUI/DirectML/本地化资源。
- 包含 `MicaTune.Config.Native.dll` 与 `MicaTune.Storage.Native.dll`；当前六个自编生产 C++ 项目、六个原生测试项目、C++/WinRT 最小验证工程与 MediaPlayer/SMTC 契约探针均显式使用 `/MT`/`/MTd` 静态运行库，不需要额外安装 VC++ Runtime。`MicaTune.Runtime`、`MicaTune.AppCore` 与 `MicaTune.Engine.Core` 是静态库，当前不增加 App 运行时分发文件。
- 可能包含传递依赖 `WebView2Loader.dll`，但应用不使用 WebView。
- 不包含音乐文件。
- 不包含运行时生成的 `MicaTuneData`、`cache` 或 `userdata`；封面缓存位于应用数据目录，不会打入发布目录。
- 自包含便携发布会额外包含 .NET 11 Runtime，并移除 PDB、`MicaTuneData` 等非分发文件。

### 16.5 解决方案配置

`.sln` 中显示 `x86` 配置，但项目只有 x64，Visual Studio 将 `x86` 映射到项目的 `Debug|x64` / `Release|x64`。实际仍只构建 x64。

### 16.6 自包含便携 ZIP

打包脚本位于 `scripts/Package-Portable.ps1`：

```powershell
& '.\scripts\Package-Portable.ps1'
```

如本机 MSBuild 路径不同，可通过 `-MSBuildPath` 指定。脚本执行的发布配置为：

```text
Configuration=Release
Platform=x64
RuntimeIdentifier=win-x64
SelfContained=true
WindowsAppSDKSelfContained=true
PublishSingleFile=false
PublishTrimmed=false
PublishReadyToRun=false
DebugType=None
DebugSymbols=false
```

输出位置：

```text
artifacts/
├─ publish/MicaTune-<Version>-win-x64/
├─ MicaTune-<Version>-win-x64-portable.zip
└─ MicaTune-<Version>-win-x64-portable.zip.sha256
```

脚本会：

1. 读取 `MicaTune.App.csproj` 中的 `Version` 并用于目录和 ZIP 命名。
2. 执行 .NET 与 Windows App SDK 双重自包含发布，并通过 csproj 的 `CopyWinUIResourcesToPublish` 目标补齐发布流程遗漏的项目 XBF/PRI 资源；XBF 按相对目录复制，当前覆盖根目录、`Controls/`、`Resources/` 和 `Views/`。`MicaTune.ico` 由项目内容项稳定复制到发布根目录。
3. 删除所有 `.pdb` 和可能出现的 `MicaTuneData/`。
4. 复制 `README.md` 到发布目录，并保留 `LICENSE`、`NOTICE`、`THIRD-PARTY-NOTICES/`。
5. 校验 `MicaTune.exe`、`MicaTune.dll`、`MicaTune.Engine.dll`、`MicaTune.Config.Native.dll`、`MicaTune.Storage.Native.dll`、`MicaTune.ico`、核心运行时文件、`App.xbf`、`MainWindow.xbf`、`Controls\PlayerBar.xbf`、`Resources\ControlStyles.xbf`、`Views\AboutPage.xbf`、`Views\AppearancePage.xbf`、`Views\LibraryPage.xbf`、`Views\LicensesPage.xbf`、`Views\NowPlayingPage.xbf`、`Views\SettingsPage.xbf`、`MicaTune.pri`（预发布版还包含 `Controls\WatermarkOverlay.xbf`）、`includedFrameworks` 及对应版本的 .NET Runtime 许可证/第三方声明。
6. 以单一顶层目录压缩 ZIP，并生成 LF 换行的 SHA-256 校验文件。

`artifacts/` 已被 `.gitignore` 忽略，不提交到仓库。水印仍由 `Version` 自动决定：当前 `0.1.0` 为正式稳定版，构建/发布时不包含水印。

### 16.7 Inno Setup 安装器

- 受跟踪的手工安装器源位于 `packaging/MicaTune.iss`，当前使用 Inno Setup 7.1.1 编译；`artifacts/InstallerProject/MicaTune.iss` 是打包时复制的临时工作副本，不提交。打包前执行：

```powershell
Copy-Item '.\packaging\MicaTune.iss' '.\artifacts\InstallerProject\MicaTune.iss' -Force
```

- 打包源目录固定为 `artifacts/InstallerProject/publish/MicaTune-<Version>-win-x64`；每次打包前必须重新执行当前版本的自包含发布并复制 `README.md`，避免安装器携带旧二进制。
- `packaging/MicaTune.iss` 已配置为 `MyAppVersion=0.1.0`、`PublishDir=publish\MicaTune-0.1.0-win-x64` 和 `VersionInfoVersion=0.1.0.8`（从 RC.2 的 `0.1.0.7` 继续单调递增），并由 Inno Setup 7.1.1 生成正式版安装器 `MicaTune-Setup-0.1.0-win-x64.exe`（69,875,037 字节，产品版本 `0.1.0`，数值文件版本 `0.1.0.8`）。
- 安装要求 Windows 10 2004（`10.0.19041`）或更高版本和 x64；默认安装到 Program Files，要求管理员权限，安装完成页提供启动 MicaTune 或打开 `ms-settings:defaultapps` 的选项。
- 安装器注册 5 个 ProgID、扩展名 `OpenWithProgids`、`Capabilities` 和 `RegisteredApplications`；不写入扩展名默认值，不覆盖用户现有默认应用。卸载清理本应用注册项，但保留 `%LocalAppData%\MicaTune` 用户数据。
- 覆盖安装时，安装器在写入每条注册表字符串前查询当前 HKLM 值；值已存在且完全一致时跳过，缺失或不同时才写入。`DefaultIcon`、打开命令和 `Capabilities\ApplicationIcon` 使用带引号的 `{app}` 路径做同样比较；卸载清理标记保持不变。
- 安装器通过 `SetupIconFile=..\..\res\MicaTune.ico` 使用同一应用图标；开始菜单、桌面快捷方式、卸载入口、ProgID `DefaultIcon` 和 `Capabilities\ApplicationIcon` 引用 `MicaTune.exe` 内嵌图标。
- 安装器通过 `LicenseFile=..\..\THIRD-PARTY-NOTICES\Microsoft.WindowsAppSDK-2.7.2-license.txt` 嵌入完整微软 Windows App SDK 许可原文，并在代码中跳过内置 `wpLicense` 页面。许可文本不占用独立页面：“选择安装位置”页在目录输入框下方显示默认未勾选的“我同意”复选框及 `Microsoft Windows App SDK 许可协议` 链接；链接打开安装器内的只读可滚动模态查看器，点击“下一步”时若未勾选则阻止继续并提示。该文本只实现安装界面的强制确认流程，不替代针对具体发行方式的独立法律审查。
- 编译前需确认 `PublishDir`、`MyAppVersion` 和 `VersionInfoVersion` 与当前源码版本一致；Inno Setup 的 Windows 目录常量为 `{win}`。

---

## 17. 开发与调试指南

仓库内所有文本源文件、项目文件、文档、脚本和第三方许可/声明文本统一使用 UTF-8（无 BOM）与 LF 换行；`.gitattributes` 对当前和计划中的文本类型强制 `eol=lf`，二进制资源保持原始编码。C# 和通用文本风格由根目录 `.editorconfig` 统一，包括文件范围命名空间、私有字段 `_camelCase`、常量/公开成员 PascalCase、大括号、using 排序和空白格式。

### 17.1 修改 UI

主要改动位置：

- 主窗口壳层、导航和共享布局：`MainWindow.xaml(.cs)`
- 独立音乐库页：`Views/LibraryPage.xaml(.cs)`
- 独立正在播放页：`Views/NowPlayingPage.xaml(.cs)`
- 独立底部播放栏：`Controls/PlayerBar.xaml(.cs)`
- 独立设置页：`Views/SettingsPage.xaml(.cs)`
- 独立外观页与外观选项状态：`Views/AppearancePage.xaml(.cs)`
- 独立关于页：`Views/AboutPage.xaml(.cs)`
- 独立许可页与许可内容转场：`Views/LicensesPage.xaml(.cs)`、`Models/LicenseDocumentView.cs`
- 共享控件样式：`Resources/ControlStyles.xaml`（由 `App.xaml` 合并）
- 主题色条目与色板模型：`Models/AccentColorOption.cs`、`Models/AccentColorPalette.cs`
- 页面级转场：`MainWindow.xaml.cs` 的 `PageHost`/`ContentThemeTransition`；许可内容转场：`Views/LicensesPage.xaml.cs`；规则见 7.13 页面与许可内容转场
- 水印样式与排布：`Controls/WatermarkOverlay.xaml(.cs)`；不要在 `MainWindow` 内复制水印常量或样式
- 水印构建开关：`MicaTune.App.csproj` 的 `Version` 预发布检测、`EnableWatermark` 显式覆盖、`WATERMARK_ENABLED` 及 `Page`/`Compile Remove` 规则
- 状态与业务：`ViewModels/*.cs`；`PlayerViewModel.cs` 保留 UI 门面和跨组件编排

修改 XAML 控件后，确认：

- 控件 `x:Name` 是否在代码中使用。
- 事件处理器签名是否匹配。
- 是否仍使用 `ThemeResource` 而不是硬编码浅/深色。
- 窄窗口和较矮窗口是否仍能完整显示。
- 无障碍名称和 Tooltip 是否保留。

### 17.2 修改播放逻辑

重点文件：

- `src/MicaTune.Engine.Core/`：C++20 多线程安全播放 actor、命令/事件/快照、执行器和后端契约。
- `tests/MicaTune.Engine.Core.Tests/`：C++20 行为基线、确定性执行器、假后端、并发和事件合并测试。
- `tests/MicaTune.MediaPlayer.Probe/`：独立 C++/WinRT `MediaPlayer`/SMTC 契约探针，用于验证真实后端语义能否由 `IPlaybackBackend` 表达；不接入产品运行链路。
- `src/MicaTune.Runtime/`：通用串行执行器、有界任务池、取消与 `TaskLifetime`、`Error`/`Result<T>`。
- `src/MicaTune.AppCore/`：三套 CFG 的 C++ 领域模型、映射、`IConfigStore` 事务门面与按作用域去重的保存失败，曲库生命周期/扫描、路径包含、偏好/播放协调、可注入时钟和文件系统/封面缓存注入接口；当前只通过测试中的内存实现验证。
- `src/MicaTune.Engine/PlaybackEngine.cs`：队列、随机/循环、切歌、加载竞态和播放状态机。
- `src/MicaTune.Engine/IPlaybackBackend.cs`：平台无关后端契约与状态枚举。
- `tests/MicaTune.Engine.Tests/`：假后端、确定性随机源与不依赖 WinUI 的播放行为测试。
- `Services/PlaybackService.cs`：Windows `MediaPlayer`/SMTC 适配与 UI 线程事件派发。
- `ViewModels/PlaybackCoordinator.cs`：持有播放引擎、处理播放命令、转发引擎事件并协调双文件持久化。
- `ViewModels/PlayerViewModel.cs`：向 UI 提供播放状态投影和操作入口，协调封面与曲库组件。
- `ViewModels/CoverScheduler.cs`：在曲目选择/打开时调度封面缓存或按需 Shell 回退。
- `Controls/PlayerBar.xaml(.cs)`：播放/切歌/随机/循环/静音/定位/音量控件、四档内置字形映射与事件。
- `Views/NowPlayingPage.xaml(.cs)`：当前曲目和封面的正在播放展示。
- `MainWindow.xaml.cs`：接收 `PlayerBar` 事件并调用 `PlayerViewModel`。

不要同时运行两套播放状态源。当前 App 运行时唯一权威实现是 C# `PlaybackEngine`；C++20 核心是尚未接入的迁移候选，并已承担后续行为基线与两项修正。新的播放行为先更新 C++ 核心测试；完成 C++/WinRT 前端与 Windows 媒体后端并一次性切换后立即删除对应 C# 实现。

### 17.3 增加支持格式

只有 Microsoft Learn《Supported codecs》的 Windows 随附音频格式表中明确列出、且经过真实 `MediaPlayer` 播放验证的格式，才允许加入 `LibraryService.SupportedExtensions`。不根据本机额外安装的编解码器动态扩张白名单。

受它影响的地方：

- `FileOpenPicker` 过滤器自动增加。
- 文件夹扫描白名单自动增加。
- 拖放文件过滤自动使用新列表。
- `Restore()` 会保留新增格式并清理不再受支持的既有条目及封面缓存。

修改后应测试：

- `MediaPlayer` 是否能打开。
- 时长是否可读。
- 封面是否可读。
- 损坏文件是否能触发 InfoBar。
- 不支持格式在扫描、拖放、文件和文件夹添加中均被拒绝，旧条目在恢复时被清理且源文件保持不变。

### 17.4 修改持久化模型

涉及：

- `LibraryState.cs`
- `LibraryRoot.cs`
- `TrackEntry.cs`
- `src/MicaTune.Engine/TrackData.cs`
- `AppPlaybackState.cs`
- `AppPreferences.cs`
- `ConfigDocument.cs` / `ConfigCommand.cs` / `ConfigArgument.cs` / `ConfigDiagnostic.cs`
- `AppPreferencesConfigMapper.cs` / `PlaybackStateConfigMapper.cs` / `LibraryConfigMapper.cs`
- `ConfigFileTransaction.cs` / `ConfigNativeClient.cs` / `StorageNativeClient.cs`
- `ViewModels/PlayerViewModel.cs`
- `ViewModels/PlaybackCoordinator.cs`
- `ViewModels/AppearanceState.cs`
- `ViewModels/LibraryTrackCollection.cs`
- `LibraryService.cs`
- `PlaybackStateService.cs`
- `PreferencesService.cs`
- `CoverCacheService.cs`
- `AppPaths.cs`

建议：

- 新字段必须有安全默认值。
- 避免修改已有字段含义。
- 播放状态缓存与用户偏好必须分别写入 `cache/playback-states.cfg` 和 `userdata/config/autoexec.cfg`，不得跨文件混写。
- `0.1.0-alpha.*` 阶段可以推翻旧 schema；`0.1.0-beta.*` 阶段功能冻结，不再主动改变现有 CFG schema、语义和行为，仅允许为 beta 阻塞缺陷提供受控修复；`0.1.0` 正式版发布后，正式版立下的 CFG 格式、语义和行为成为后续版本的兼容基线。
- 用当前 CFG 做缺省字段、未知命令、重复命令、损坏文件、版本不兼容、往返一致和事务失败回退验证；旧版根目录布局、结构化 JSON 与 `library.cfg v1` 均应保持原样且不参与读取。

### 17.5 调试数据目录

正常机器：

```text
%LocalAppData%\MicaTune\
├─ cache\
└─ userdata\
```

在受限会话或开发验证中，如果首选目录不可写，应用可能使用：

```text
{可执行文件目录}\MicaTuneData\
├─ cache\
└─ userdata\
```

因此调试时先确认日志实际写到 `cache\micatune.log` 的哪个数据根目录。

### 17.6 UI Automation 冒烟测试

项目已有八套命令行自动化测试（六套 C++20 原生测试、`MicaTune.App.Config.Tests` 和 `MicaTune.Engine.Tests`），另有独立的 `MicaTune.MediaPlayer.Probe` 媒体后端契约探针；真实窗口和控件层仍通过 UI Automation 验证，WinUI 控件暴露了 AutomationId。

典型定位方式：

- `PlayAllButton`
- `PlayPauseButton`
- `PreviousButton`
- `NextButton`
- `ShuffleToggle`
- `RepeatToggle`
- `MuteButton`
- `SeekSlider`
- `VolumeSlider`
- `SearchBox`
- `LibraryNavItem`
- `NowPlayingNavItem`
- `SettingsButton`
- `SettingsAppearanceButton`
- `SettingsAboutButton`
- `AppearanceBackButton`
- `ThemeModeComboBox`
- `TransparencyToggleSwitch`
- `SystemAccentButton`
- `AccentColorItemsControl`
- `AboutBackButton`
- `OpenSourceLicensesButton`
- `LicensesBackButton`
- `LicenseList`
- `TrackList`
- `CurrentTitleText`
- `CurrentTimeText`
- `TotalDurationText`
- `QueueCountText`
- `OverviewSubtitleText`
- `ViewOnGithubButton`

可使用 PowerShell + `UIAutomationClient`：

```powershell
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$process = Get-Process MicaTune
$root = [System.Windows.Automation.AutomationElement]::FromHandle(
    $process.MainWindowHandle)

$condition = [System.Windows.Automation.PropertyCondition]::new(
    [System.Windows.Automation.AutomationElement]::AutomationIdProperty,
    'PlayPauseButton')

$button = $root.FindFirst(
    [System.Windows.Automation.TreeScope]::Descendants,
    $condition)

$button.GetCurrentPattern(
    [System.Windows.Automation.InvokePattern]::Pattern).Invoke()
```

### 17.7 截图验证

WinUI 窗口可通过 Win32 `PrintWindow` + `PW_RENDERFULLCONTENT` 截图。

注意：

- PowerShell 进程应先调用 `SetProcessDPIAware()`，否则高分屏下窗口矩形会被虚拟化。
- 交互触发的焦点框可能出现在截图中，不代表鼠标点击时也显示。

### 17.8 临时测试数据

可以在 Debug 输出目录下的 `MicaTuneData` 写入测试数据：

- 当前布局：`userdata\playlists\library.cfg`、`userdata\config\autoexec.cfg`、`cache\playback-states.cfg`、`cache\covers\<TrackID>`。
- 可在 CFG 缺失时放置旧结构化 `library.json`、`autoexec.json`、`playback-states.json`，验证应用忽略这些文件、保持其内容不变并生成当前版本默认 CFG。
- 可放置旧 `library.cfg v1`，验证映射器按不支持版本回退空库且加载阶段不覆盖原文件。
- 验证旧版根目录 `library.json`、`playback-state.json`、`micatune.log` 不会被读取或迁移。

测试完后应删除 `MicaTuneData`，避免影响下一次验证。Release 输出目录和便携包在交付前应保持无 `MicaTuneData`、`cache` 或 `userdata`。

### 17.9 C++20 模块优先与新增代码规则

D-028 将“模块优先”确立为长期基本路线：只要内容构成可复用的 C++ 库或领域边界且适合 C++20 模块，就一律使用命名模块，不在模块接口之外长期维护并行公开头文件。

模块化范围：

- `MicaTune.Config.Core`：`micatune.config`（当前已采用）。
- `MicaTune.Runtime`：`micatune.runtime`，按 `:error`、`:result`、`:cancellation`、`:executor`、`:task_pool` 等领域分区组织。
- `MicaTune.Engine.Core`：`micatune.playback`，按 `:types`、`:backend`、`:executor`、`:engine` 等领域分区组织。
- `MicaTune.AppCore`：`micatune.appcore`，按 `:models`、`:config`、`:library`、`:playback`、`:cover`、`:facade` 等领域分区组织。
- 后续封面调度、`ICoverProvider`、AppCore 总门面和新的可复用 C++ 业务模块直接以模块接口/分区建立，不再先写公开头文件再迁移。

不强行模块化的边界：

- `MicaTune.Config.Native.h`、`MicaTune.Storage.Native.h` 等 C ABI 头文件与 C ABI 导出实现。
- 直接包含 WinRT、WinUI、Windows SDK 或 FFmpeg 头文件的外部适配器源码；适配器可以 `import` 自编模块，但对外部头继续使用 `#include`，必要时放入 `module;` 全局模块片段。
- `main`、测试运行器、测试驱动、生成代码和第三方头文件。

实现与维护规则：

- 模块编译进现有静态库，不新增 C++ 模块 DLL；继续保持 MSVC `v145`、C++20、`/utf-8`、`/W4 /WX`、Debug `/MTd` 和 Release `/MT`。
- 使用模块分区控制接口规模；只 `export` 公共 API，内部实现、`detail` 和不应暴露的类型不导出，避免形成单个巨型接口单元。
- 一个公共接口只有一个权威声明。模块化后不再保留重复的公开头文件；保留的头文件仅用于 C ABI、外部 SDK、构建系统或无法模块化的边界。
- 初期不引入 `import std;`，标准库继续按头文件使用；跨项目模块依赖只通过命名模块 `import` 与构建系统项目引用传递。
- 模块化迁移必须保持行为、CFG/数据契约和现有测试基线不变，不同时扩展用户功能。
- 每次新增或迁移模块，都要验证干净的 Debug/Release 构建、增量构建、八套自动化测试和直接消费者的 `import` 编译；后续 C++/WinRT 工程也需要验证模块消费稳定。

---

## 18. 测试与验证记录

当前没有 xUnit/NUnit/Playwright 等测试框架工程；已有六套 C++20 原生测试、`MicaTune.App.Config.Tests` 托管配置测试和 `MicaTune.Engine.Tests` 纯托管播放引擎测试可执行程序，以及 `MicaTune.WinUI.Validation` 与 `MicaTune.MediaPlayer.Probe` 两个独立 C++/WinRT 验证工程。以下为实际执行过的构建、原生/托管契约测试、播放引擎假后端测试、媒体契约探针、窗口和 UI Automation 冒烟验证。

### 18.1 构建

- Debug x64：多次无警告通过。
- Release x64：最终版本无警告通过。
- 当前 `0.1.0` 的 Debug x64 与 Release x64 构建均无警告通过。
- 加入 `MicaTune.Engine.Core` 与 `MicaTune.Engine.Core.Tests` 后，Debug/Release 完整解决方案再次无警告构建通过。
- 加入独立水印控件与 GitHub 外链入口后，Debug/Release x64 再次通过。
- 稳定版验证：当前 `0.1.0` 在 Debug/Release 的 MSBuild 项中均移除 `Controls/WatermarkOverlay.xaml(.cs)`，且不定义 `WATERMARK_ENABLED`。
- 预发布版本验证：`/p:Version=0.3.0-beta.3` 与 `/p:Version=1.2.0-rc.2` 均自动启用 `EnableWatermark`；`/p:EnableWatermark=true|false` 可覆盖版本判断。
- 当前 `0.1.0` 的 Debug 与 Release 构建后，输出程序集不包含 `WatermarkOverlay`/`MicaTune.Controls` 符号，输出目录不包含 `Controls\WatermarkOverlay.xbf`。
- Release 可执行文件已通过空库和真实曲库两种启动验证。

### 18.2 音频播放

使用 4 秒 PCM WAV 测试文件验证：

- 真实 `MediaPlayer` 打开媒体，时长显示 `0:04`。
- 播放按钮切换为暂停图标。
- 当前时间从 `0:00` 推进到 `0:01+`。
- 暂停后时间停止。
- 列表循环下播放结束自动重播。

使用三首 WAV 验证：

- 第一首结束后自动打开并播放第二首。
- 下一首切到第三首。
- 在第三首播放 3 秒内点击上一首，切回第二首。

### 18.3 队列与控件

已验证：

- 搜索 `zzzz` 显示 0 条结果，副标题显示“找到 0 首”。
- 搜索 `Test` 显示 1 条。
- 清空搜索后恢复完整数量。
- 进度滑块 500 对应约 50% 位置。
- 音量 35%。
- 重复 Toggle 状态：All → One → Off → All。
- 随机 Toggle 开关。
- 静音与取消静音。
- 移除曲目后数量为 0，显示空状态，播放器复位。
- 清空操作使用内容确认对话框。

### 18.4 状态恢复

验证过的恢复项：

- 当前曲目。
- 暂停位置约 2 秒。
- 音量 35%。
- 随机开启。
- 深色/外观模式。

退出再启动后均能正确恢复。`0.1.0-alpha.3` 起，曲目与位置写入 `cache/playback-states.json`，音量、随机、深色与主题色等偏好写入 `userdata/config/autoexec.json`；UI Automation 验证 `autoexec.json` 中的 `themeMode=Dark`、`accentColorHex=#0078D4`、`volume=0.35`、`shuffle=true` 能恢复为“深色”、`当前：蓝色`、`35%` 与随机状态。

### 18.5 主题

- 跟随系统能读取 Windows 主题。
- 手动浅色、深色可以切换。
- 切回跟随系统后会重新使用系统主题。
- 标题栏前景、悬停、按下颜色跟随主题。
- Windows 11 环境验证 Mica 表面和主题资源正常；一般 Windows 10 环境未观察到异常，但 Mica 在 Windows 10 上的实际回退材质与开关视觉语义仍未正式记录。

### 18.6 封面

- 真实 FLAC（约 20MB）内嵌封面成功读取。
- 读取约 40ms。
- 列表行、底部播放栏、正在播放页同时显示封面。
- 无封面 WAV 不会误用系统通用图标，正确回退。
- `0.1.0-alpha.3` 起，读取成功的封面写入 `cache/covers/<TrackID>`；重启后直接从该缓存加载，无封面 WAV 不创建缓存文件。

### 18.7 窗口缩放

验证过：

- 默认 1180×780。
- 约 1000×640 时切换为紧凑导航。
- 播放栏降到 76。
- 音乐库页面和正在播放页仍可用。
- 紧凑高度下正在播放封面缩小为 140。

### 18.8 图标

- 官方 `SymbolIcon` 播放、暂停、上一首、下一首、随机、循环、单曲循环、音量、静音均可显示。
- 播放/暂停圆按钮改用 `SymbolThemeFontFamily` 的实心播放 `U+F5B0` / 暂停 `U+F8AE` 字形，白色图标与强调色圆按钮匹配，其余控制图标保持 `SymbolIcon`。
- 单曲循环使用官方 `RepeatOne` 字形。
- 静音按钮使用 `VolumeIconButtonStyle` 无视觉状态模板；UI Automation 连续点击验证 `isMuted` 可在 `False → True → False` 间切换，单击只改变 `Volume` / `Mute` 字形，不产生背景、缩放或布局变化。

### 18.9 关于页与内嵌许可

- “设置 → 关于”入口能打开关于页，顶部返回按钮可回到设置。
- 关于页显示 `版本 0.1.0-alpha.9 · 早期开发阶段` 与 `Copyright 2026 MRG0721`。
- “开放源代码许可”页显示 17 个文档。
- MicaTune 许可文档以 `Copyright 2026 MRG0721` 和 Apache-2.0 开头。
- 选择 Windows App SDK 第三方声明时，334,621 字符的文本可从内嵌资源加载。
- 加载大文本期间进程保持响应。
- 许可列表项使用可读的 `Title · Subtitle` 自动化名称。

### 18.10 水印与 GitHub 外链

- 水印拆为独立 `WatermarkOverlay` 后，Debug/Release x64 构建通过；当前预发布版 `0.1.0-alpha.9` 在两种配置下均包含水印，Release 可启动并保持响应。
- 稳定版 `0.1.0` 的 MSBuild 评估确认：无论 Debug 还是 Release 配置，都不编译水印且不定义 `WATERMARK_ENABLED`。
- 水印使用主题资源且不拦截输入；窗口缩放时由控件自身重算覆盖范围，第一版视觉效果已确认。
- UI Automation 确认关于页存在 `ViewOnGithubButton`，处于启用且可见状态。
- URL 未出现在界面文本中；自动验证未实际拉起浏览器，发布前需手动点击确认默认浏览器打开目标仓库。

### 18.11 自包含便携包（0.1.0-alpha.3）

- 本次使用 `dotnet publish`（Release、win-x64、`SelfContained=true`）重新生成 `0.1.0-alpha.3` 自包含发布目录并压缩为便携 ZIP；`scripts/Package-Portable.ps1` 继续用于后续自动化打包。
- 发布目录共 548 个文件、约 243.00 MB（254,803,956 字节）；压缩后 ZIP 约 93.81 MB（98,366,938 字节）。
- ZIP 内含单一顶层目录 `MicaTune-0.1.0-alpha.3-win-x64/`，无 PDB、无 `MicaTuneData`、无 `cache` 或 `userdata`。
- 已确认包含 `coreclr.dll`、`hostfxr.dll`、`hostpolicy.dll` 与 `.NET 11.0.1` 的 `includedFrameworks`。
- 已确认包含 `App.xbf`、`MainWindow.xbf`、`Controls/WatermarkOverlay.xbf` 和 `MicaTune.pri`；缺少这些 WinUI 资源会导致启动时在 `Microsoft.UI.Xaml.dll` 崩溃。
- 已确认包含 `README.md`、`LICENSE`、`NOTICE`，以及 14 份 LF 规范化的第三方许可/声明文本、第三方说明目录的 README 和校验清单；程序集包含 16 个嵌入许可资源。
- 仓库 48 个项目文本文件与包内 19 个自编许可/说明文本均为 UTF-8（无 BOM）+ LF；ZIP 内 `THIRD-PARTY-NOTICES` 的 14 份文件与包内 `SHA256SUMS.txt` 全部匹配。
- 当前 alpha 发布包包含水印符号；稳定版本会按版本规则自动排除。
- 将 ZIP 解压到临时目录后，`MicaTune.exe` 从解压目录成功创建真实 `MicaTune` 窗口、保持响应，关于页显示 `版本 0.1.0-alpha.3 · 早期开发阶段`，并在解压目录回退创建完整 `MicaTuneData/cache` 与 `MicaTuneData/userdata` 结构。
- ZIP 旁生成 LF 换行的 `.sha256` 校验文件；本次 ZIP 的 SHA-256 为 `86570494950acb3d9c024375a60b19ab959c68ff6cc3eeecbf82a206e309795d`，与生成文件一致。
- `0.1.0-alpha.2` 便携 ZIP 与校验文件属于历史验证产物，不是当前发布基线；可按需要重新运行打包脚本生成。

### 18.12 GUI 转场动画

> 本节记录 `v0.1.0-alpha.2` 时期的旧自定义 Storyboard 方案；该方案已由方向 A 与 D-024 取代。当前实现规则见 7.13 和 18.34。

- 本机 Windows 设置基准采集（屏幕 DPI 120，即 125%）：纵向转场从终态下方约 `175px / 140 DIP` 起滑，约 350ms；横向转场偏移约 `200px / 160 DIP`，约 400ms；位移曲线均符合 `ExponentialEase/EaseOut`、`Exponent≈10`，衰减时间常数分别约 34ms 与 40ms。
- Windows 设置的进入页面在首次可见时已保持全不透明；淡出的是旧页。观测到的 150–330ms 起始等待随页面构建量变化，属于页面准备耗时，不作为 MicaTune 的固定延迟。
- MicaTune 纵向实测：正在播放标题从起始偏移按约 33ms 时间常数快速减速，`dy` 依次收敛到 0，可见位移约在 230ms 内结束，完整 Storyboard 时长 350ms，方向向上。
- MicaTune 横向实测：进入许可页首次采样保持 `dx=200px / 160 DIP` 起始偏移，随后 `X` 单调减小归位；返回关于页时 `X` 从负偏移单调增大归位，衰减时间常数约 40ms。
- 许可列表切换沿用纵向 350ms 指数减速参数，仅右侧 `LicenseDocumentContent` 以 `Y +20 → 0` 上滑，容器与常驻列表不动。
- 已验证页面切出后从 `PageHost.Children` 移除、仅挂载当前页面；音乐库、正在播放、设置、外观、关于与许可页反复往返及转场中断恢复均正常。
- 第二次重复进入页面不再出现终态闪现；切出页面会显式停止 Storyboard 并移除可视化树，避免 `HoldEnd` 残留。
- 已抓取 Windows 设置与 MicaTune 的转场中间帧和结束帧，裁切范围内无标题栏或播放栏串层；Debug/Release x64 均构建通过。

### 18.13 设置与外观页

- 侧栏原 `ThemeButton` 与 `AboutButton` 已移除，仅保留位于原“关于”位置的 `SettingsButton`。
- UI Automation 实测：“设置”纵向滑入；设置 → 外观、设置 → 关于、外观/关于返回设置、关于 → 许可及许可返回关于的方向均为进入向左、返回向右。
- 设置层级下 `LibraryNavItem.IsSelected=false`，且通过模板 `SelectionIndicator` 显式隐藏主菜单选中条；返回主页面后恢复。
- 外观页“选择模式”为“跟随系统 / 深色 / 浅色”三项，实测切换为深色后窗口与标题栏同步切到深色主题。
- “透明效果”开关跟随 `UISettings.AdvancedEffectsEnabled`；实测关闭后窗口切换为纯色背景，重启后保持关闭状态。
- 主题色页提供 36 个从本机 Windows 11 设置“颜色”页逐项采样的预设颜色和“跟随系统”选项；实测选择“蓝色”后 Logo、导航指示、主按钮、播放按钮、滑块与开关全部变蓝，点击“跟随系统”后恢复系统绿色。
- `StatusInfoBar` 的 Informational 背景已改为不透明主题底色；浅色与深色截图确认页面内容不会透过右下角提示框。
- 重启验证 `themeMode=Dark`、`transparencyEnabled=false`、`accentColorHex=#0078D4` 可正确恢复；测试完成后已还原原始状态文件。

### 18.14 应用数据与封面缓存（0.1.0-alpha.3）

- Debug x64、Release x64 构建均通过；`0.1.0-alpha.3` 继续满足预发布水印条件。
- 旧数据不存在的首次启动：在数据根目录下自动创建 `cache/`、`cache/covers/`、`userdata/`、`userdata/config/`、`userdata/playlists/`，以及空的 `cache/micatune.log`、`cache/playback-states.json`、`userdata/config/autoexec.json` 和 `userdata/playlists/library.json`。
- 删除整个 `cache/` 与 `userdata/` 后重启，全部目录、空日志和默认 JSON 静默重建。
- 旧布局迁移测试：在根目录准备 `library.json`、`playback-state.json`、`micatune.log` 和一个 1 秒测试 WAV；启动后根目录仅剩 `cache` 与 `userdata`，音乐库恢复并显示曲目，旧日志内容并入 `cache/micatune.log`，偏好字段写入 `autoexec.json`。原 `positionSeconds=2.5` 因超过测试 WAV 时长，按既有规则回退到 `0.95` 秒。
- 偏好读取与界面应用：UI Automation 确认 `autoexec.json` 中的 `volume=0.35`、`themeMode=Dark`、`accentColorHex=#0078D4`、`shuffle=true` 恢复为 `35%`、`深色`、`当前：蓝色` 与随机开启；点击随机后仅 `autoexec.json` 的 `shuffle` 变为 `false`，`playback-states.json` 仍只含 `currentTrackId` 与 `positionSeconds` 两个字段。
- 音量滚轮步长接口：`autoexec.json` 中 `volumeWheelStepPercent=5` 启动并正常关闭后保持 `5`；缺少该字段的旧偏好写回默认 `2`；`150` 与 `-5` 分别归一化为 `100` 与 `0`。
- 封面缓存：使用带内嵌封面的真实 FLAC 通过导入/选择流程首次读取，生成 `cache/covers/1122334455667788`（589,878 字节，文件头为 BMP 原始缩略图数据），日志记录 `Loaded cover`；关闭后再次启动，日志记录 `Loaded cached cover`，确认命中本地缓存。无封面 WAV 未生成缓存文件。
- 便携 ZIP 解压启动后同样在运行时数据目录创建完整 `cache`/`userdata` 结构，且 ZIP 本身不包含这些运行数据。

### 18.15 启动阶段 Shell 缩略图导致桌面图标闪烁的修复

- 真实曲库复核：66 首曲目中 38 首 FLAC 有封面缓存，28 首 OGG/MP3 无缓存。默认启动时，主窗口出现后，封面任务会为这 28 首调用 Windows Shell `StorageFile.GetThumbnailAsync`。
- 诊断结果：跳过全部封面或只跳过 Shell 缩略图后，桌面所有图标不再闪烁；跳过 SMTC、禁用 Mica 仍会闪烁；延迟曲库初始化只会把闪烁推迟约 2 秒，确认问题来自主窗口出现后的 Shell 缩略图调用。
- 修复：启动阶段的 `QueueCoverLoads` / `SelectTrackAsync` / `MediaOpened` 使用 `allowShellFallback=false`，只读取 `cache/covers/`；新导入或用户主动选择/切歌仍保留原 Shell 回退、3 路并发与缓存写入流程。
- 夹具验证：预置缓存封面在启动时正常记录 `Loaded cached cover`；无缓存曲目在启动阶段不调用 Shell、不创建缓存文件。Debug/Release x64 构建通过。

### 18.16 移除旧版数据迁移兼容（0.1.0-alpha.4）

- `AppDataMigration.cs` 与 `App.OnLaunched` 中的迁移调用已删除；运行时只读写 `cache/` 与 `userdata/`。
- Debug x64、Release x64 构建通过；`0.1.0-alpha.4` 继续满足预发布水印条件。
- UI Automation 确认关于页显示 `版本 0.1.0-alpha.4 · 早期开发阶段`。
- 旧版兼容移除测试：在数据根目录准备旧版 `library.json`、`playback-state.json`、`micatune.log` 后启动应用；三个旧文件内容哈希保持不变，未被读取、改写或删除。
- 同一测试中，新结构自动创建并写入默认空库、默认播放状态和默认偏好（含 `volumeWheelStepPercent: 2`）；`cache/micatune.log` 为空文件，证明旧日志未被迁移。

### 18.17 代码风格与模型文件拆分（0.1.0-alpha.4）

- 根目录新增 `.editorconfig`，统一 C# 与通用文本格式：文件范围命名空间、大括号、using 排序、空行、私有字段 `_camelCase`、常量和公开成员 PascalCase 等。
- 原先混合多个类型的模型文件拆分为单类型文件：
  - `LibraryModels.cs` 拆为 `LibraryState.cs`、`LibraryRoot.cs`、`TrackEntry.cs`、`TrackData.cs`。
  - `AppPlaybackState.cs` 中的共享枚举和提示记录拆为 `AppThemeMode.cs`、`RepeatMode.cs`、`UserNotification.cs`。
  - `AccentColorPalette` 从 `AccentColorOption.cs` 拆为独立的 `AccentColorPalette.cs`。
- 窗口和服务类中的私有静态字段统一为 `_camelCase` 命名。
- 本项不改变界面、持久化格式、播放规则或用户可见行为；Debug x64 与 Release x64 构建通过。

### 18.18 拆分 AboutPage 与 LicensesPage（v0.1.0-alpha.5）

- 新增 `Views/AboutPage.xaml(.cs)` 和 `Views/LicensesPage.xaml(.cs)`，两个页面改为独立 `UserControl`。
- `MainWindow` 不再内联关于和许可页标记，也不再直接维护许可列表、文档加载、GitHub 外链或许可内容转场；只保留导航、`PageHost` 挂载和页面级转场协调。
- 关于页自己显示程序集信息版本、发出返回/打开许可事件，并负责 GitHub 外链；许可页自己管理 17 个条目、文档加载、`LicensesBody`/`LicenseDocumentViewport` 裁剪和 20 DIP/350ms 文档内容转场。
- 共享 `IconButtonStyle` 移入 `Resources/ControlStyles.xaml`，由 `App.xaml` 合并，主窗口和独立页面共用。
- `CopyWinUIResourcesToPublish` 改为按相对目录复制所有项目生成的 XBF，并在稳定版显式排除水印 XBF；`Package-Portable.ps1` 同步校验 `Resources\ControlStyles.xbf`、`Views\AboutPage.xbf` 和 `Views\LicensesPage.xbf`。
- Debug x64、Release x64 构建通过。
- 预发布发布验证：输出包含根目录、`Controls/`、`Resources/`、`Views/` XBF 以及 `MicaTune.pri`；稳定版 `Version=0.1.0` 发布验证包含页面/资源 XBF 且不包含 `Controls\WatermarkOverlay.xbf`。
- UI Automation 验证：设置 → 关于页正常显示版本信息与 GitHub 入口；打开许可页后 17 个许可条目可见，首项显示 `MicaTune · Apache License 2.0` 并加载完整文本，选择第二项更新为 `MicaTune · NOTICE`；关于页在许可页激活时已从可视化树卸载，返回关于和设置均正常。

### 18.19 拆分 SettingsPage 与 AppearancePage（0.1.0-alpha.6）

- 新增 `Views/SettingsPage.xaml(.cs)` 和 `Views/AppearancePage.xaml(.cs)`，设置主页与外观页改为独立 `UserControl`。
- `MainWindow` 不再内联设置/外观页标记，也不再直接持有 36 个主题色选项、外观页更新标志或系统强调色画刷；设置页只发出外观/关于导航请求，外观页自己管理模式、透明开关状态、主题色选项和系统色块。
- 实际主题应用、Mica/纯色切换、强调色资源、标题栏和持久化协调仍留在 `MainWindow`，通过外观页事件驱动。
- 共享 `ColorSwatchButtonStyle` 移入 `Resources/ControlStyles.xaml`，与 `IconButtonStyle` 一起由应用级资源加载。
- `Package-Portable.ps1` 增加 `Views\AppearancePage.xbf` 和 `Views\SettingsPage.xbf` 校验。
- 项目版本推进为 `0.1.0-alpha.6`，关于页回退文本、README、HANDBOOK 与编译信息版本同步更新。
- Debug x64、Release x64 构建通过；产物 ProductVersion 与关于页均显示 `0.1.0-alpha.6`；临时发布验证确认预发布/稳定版均包含 `AppearancePage.xbf`、`SettingsPage.xbf` 及其他页面/资源 XBF，稳定版仍不包含水印 XBF。
- UI Automation 验证：设置页激活时音乐库页已卸载；外观页激活时设置页已卸载；首项主题色显示“当前：跟随系统”，选择“深色”后偏好写入 `themeMode=Dark`，选择“蓝色”后显示“当前：蓝色”，恢复“跟随系统”后显示“当前：跟随系统”且 `accentColorHex` 恢复为 `null`。
- 当前验证环境中 Windows 系统透明效果关闭，透明开关按既有门控禁用；返回设置后外观页从可视化树卸载。

### 18.20 拆分 NowPlayingPage 与 PlayerBar（0.1.0-alpha.7）

- 新增 `Views/NowPlayingPage.xaml(.cs)` 和 `Controls/PlayerBar.xaml(.cs)`，正在播放页与底部播放栏改为独立控件。
- `MainWindow` 不再直接操作正在播放页或播放栏控件；它只传入显示状态并把播放栏请求转发给 `PlayerViewModel`。
- `TrackItem` 增加 `Initial` 属性，统一曲目标题首字母计算。
- 共享 `VolumeIconButtonStyle`、`IconToggleButtonStyle`、`SmallIconButtonStyle` 移入 `Resources/ControlStyles.xaml`。
- `Package-Portable.ps1` 增加 `Controls\PlayerBar.xbf` 和 `Views\NowPlayingPage.xbf` 校验。
- 项目版本推进为 `0.1.0-alpha.7`，关于页回退文本、README、HANDBOOK 与编译信息版本同步更新。
- Debug x64、Release x64 构建通过；ProductVersion 为 `0.1.0-alpha.7`，预发布/稳定版临时发布验证均包含 `PlayerBar.xbf` 和 `NowPlayingPage.xbf`，稳定版不包含水印 XBF。
- 使用 4 秒 PCM WAV 做 UI Automation 验证：播放栏显示 `Test Track`；播放后当前时间推进到 `0:01` 并暂停；音量滑块设为 35%；进度跳到 `0:02`；随机、单曲循环和静音分别写入 `shuffle=true`、`repeatMode=One`、`isMuted=true`。
- 正在播放页激活时显示 `Test Track`、`test.wav`、`WAV` 和“已暂停”，音乐库页已卸载，播放栏仍保持挂载；返回音乐库后正在播放页已卸载。

### 18.21 拆分 LibraryPage（0.1.0-alpha.8）

- 新增 `Views/LibraryPage.xaml(.cs)`，将音乐库页从 `MainWindow` 拆为独立 `UserControl`。
- `MainWindow` 通过 `LibraryPage.SetItemsSource(ViewModel.FilteredTracks)` 提供列表数据，并订阅搜索、播放全部、曲目选择、移除、清空确认、打开文件和打开文件夹事件。
- 音乐库页自己维护概览、歌曲计数、列表/空状态/搜索无结果状态、紧凑高度 Padding 和清空确认对话框。
- 共享 `TrackListItemStyle` 移入 `Resources/ControlStyles.xaml`。
- `Package-Portable.ps1` 增加 `Views\LibraryPage.xbf` 校验。
- 项目版本推进为 `0.1.0-alpha.8`，关于页回退文本、README、HANDBOOK 与编译信息版本同步更新。
- Debug x64、Release x64 构建通过；ProductVersion 为 `0.1.0-alpha.8`，预发布/稳定版临时发布验证均包含 `Views\LibraryPage.xbf`，稳定版不包含水印 XBF。
- 使用两首 WAV 曲目做 UI Automation 验证：概览显示 2 首、列表 2 项；搜索 `Beta` 后显示找到 1 首且列表过滤为 1 项；清空搜索后恢复 2 首；点击播放全部后进度推进到 `0:01`；选择第二首后播放栏标题更新为 `Beta Tone`。
- 移除 `Beta Tone` 后队列计数为 1、概览显示 1 首；确认清空后队列计数为 0 并显示空状态和打开文件入口；进入设置后音乐库页卸载，返回音乐库后重新挂载；关于页显示 `版本 0.1.0-alpha.8 · 早期开发阶段`。

### 18.22 独立播放引擎与后端抽象（0.1.0-alpha.9）

- 新增纯 C# `MicaTune.Engine.csproj`（`net11.0`，x64），不引用 WinUI、WinRT 或 App 服务。
- 引擎项目包含 `PlaybackEngine`、`IPlaybackBackend`、`PlaybackBackendState`、`PlaybackSelectionResult`、`RepeatMode` 和 `TrackData`。
- 将队列、当前曲目、随机历史、循环模式、异步加载版本、待定位/待自动播放、媒体结束处理、播放状态与进度逻辑迁入 `PlaybackEngine`。
- `PlayerViewModel` 仍在 App 层负责音乐库、封面、主题/透明/强调色、偏好与双文件持久化，通过引擎事件更新 UI。
- `PlaybackService` 改为实现 `IPlaybackBackend` 的 Windows `MediaPlayer`/SMTC 适配器，并通过 `DispatcherQueue` 将平台事件派发回 UI 线程。
- `MicaTune.sln` 加入 Engine 项目，`MicaTune.App.csproj` 增加项目引用；打包脚本校验 `MicaTune.Engine.dll`。
- 项目版本推进为 `0.1.0-alpha.9`，编译 `ProductVersion`、关于页、README、HANDBOOK 和 Engine 项目版本同步更新。
- Debug x64、Release x64 构建通过；预发布/稳定版临时发布验证均包含 `MicaTune.Engine.dll`，稳定版不包含水印 XBF。
- 使用双曲目 2 秒 WAV 轨迹采样确认循环切歌顺序为 `Alpha → Beta → Alpha → Beta`，日志中的媒体打开/结束顺序一致；4 秒 WAV 验证暂停后时间和 `positionSeconds` 保持一致。
- UI Automation 验证切歌、自动续播、进度、音量、随机、单曲循环、静音、配置持久化、页面卸载与关于页 `版本 0.1.0-alpha.9 · 早期开发阶段`。

### 18.23 C++20 配置与事务存储基础

- 新增 `MicaTune.Config.Core` C++20 module（静态库），实现共享类型、UTF-8 校验、Lexer、Parser 和规范 Serializer；Parser/Serializer 保持纯内存、无文件系统和无业务语义。
- 新增 `MicaTune.Config.Native` 薄 DLL，通过稳定 C ABI 暴露解析结果句柄、命令/参数/诊断访问、文档构造和序列化结果。
- 新增 `MicaTune.Storage.Native` DLL，实现 UTF-8 路径转换、完整字节快照读取、同目录排他临时文件、完整写入、`FlushFileBuffers`、`ReplaceFileW`/`MoveFileExW` 原子提交与失败清理；原生模块使用静态 C/C++ 运行库，不要求另装 VC++ Runtime。
- `MicaTune.sln` 已纳入三个原生项目和 `tests/` 下的自动化测试程序；Debug x64 与 Release x64 解决方案均构建通过。
- 当前原生测试结果：`MicaTune.Config.Tests` 151 项、`MicaTune.Config.Native.Tests` 65 项、`MicaTune.Storage.Tests` 39 项，Debug/Release 均全部通过。
- 覆盖命令/参数/引号/注释/空值与 Unicode 列定位、版本头诊断、规范写出与往返一致、C ABI 访问与错误码、UTF-8 路径、覆盖写、空文件、缺失目录、目录目标，以及目标被无共享句柄锁定时替换失败且旧文件保持、临时文件被清理。
- 本阶段先建立并验证原生基础；C# 映射、服务切换、旧 JSON 迁移和 App 原生 DLL 输出接入见 18.24。

### 18.24 托管配置映射、服务切换与旧 JSON 迁移

> 以下记录为 alpha.10 初始落地形态；旧 JSON 自动迁移已在 18.26 中按 alpha 无兼容规则移除。

- 新增 `MicaTune.App` 中性 CFG 模型、`ConfigNativeClient`/`StorageNativeClient`、`ConfigFileTransaction` 与三个领域映射器。
- `AppPreferencesConfigMapper`、`PlaybackStateConfigMapper`、`LibraryConfigMapper` 负责命令表映射、默认值、有限数/枚举/参数数量校验和领域模型转换；领域模型仍是权威运行时数据。
- `PreferencesService`、`PlaybackStateService`、`LibraryService` 已切换为 `autoexec.cfg`、`playback-states.cfg`、`library.cfg`：CFG 优先；CFG 缺失但旧结构化 JSON 存在时读取旧 JSON 并事务生成 CFG；旧 JSON 保留但此后被忽略。
- 损坏或不支持版本的 CFG 记录错误并回退默认状态，不覆盖原文件；旧 JSON 损坏时不生成覆盖用 CFG。
- `MicaTune.App.csproj` 增加原生项目构建依赖、两个 C ABI DLL 的输出与发布复制，并启用 `AllowUnsafeBlocks` 供固定缓冲区 C ABI 结构使用；便携打包脚本已把两个 DLL 加入必需项。
- 新增托管测试 `MicaTune.App.Config.Tests`，使用隔离临时目录验证默认 CFG、偏好/播放状态/曲库 JSON 迁移、CFG 优先级、旧 JSON 保留、损坏 CFG 不覆盖和映射校验；当前 46 项通过。
- Debug x64 与 Release x64 完整解决方案构建通过，四套自动化测试在两种配置下全部通过；App Debug/Release 输出目录均包含 `MicaTune.Config.Native.dll` 与 `MicaTune.Storage.Native.dll`。

### 18.25 真实迁移、UI Automation 与便携包验证

> 本节真实 JSON 迁移与 alpha.9 便携包属于历史验证记录，不代表当前兼容策略或 alpha.10 便携包状态。
> 更名前生成的本地历史归档文件曾保留原始文件名与哈希；这些历史归档已在清理中删除，当前 `artifacts/` 仅用于后续重新生成的版本，本手册按当前产品名统一记录。

- 在备份真实 `%LocalAppData%\MicaTune` 数据后，用 Release 构建启动真实 `MicaTune` 窗口完成自动迁移；原数据为 1 个 Root、66 首曲目、当前曲目 `78dd215a58536f74` 和约 4.56 秒位置。
- 启动后生成 `autoexec.cfg`、`playback-states.cfg` 和含 1 条 `root`、66 条 `track` 的 `library.cfg`；偏好值保持 `volume 0.72`、`repeat_mode All`、`theme_mode System` 等原值，播放位置保持 `4.5608524`。
- 三个旧结构化 JSON 均保留且迁移前后 SHA-256 完全一致，证明迁移只读旧 JSON、不改写或删除。
- UI Automation 实测：音乐库显示 `66 首歌曲 · 本地媒体库`，队列计数 66，当前标题为 `ChiliChill乐团 _ 洛天依 - 我的悲伤是水做的`，当前时间 `0:04`、总时长 `3:45`、音量 `0.72`；设置 → 关于显示 `版本 0.1.0-alpha.9 · 早期开发阶段`，窗口正常关闭退出。
- 关闭后数据目录未残留 `.micatune-storage-*.tmp`，CFG 无 CR、无行尾空格，三个文件均保持规范版本头。
- `scripts/Package-Portable.ps1` 成功生成 `artifacts/MicaTune-0.1.0-alpha.9-win-x64-portable.zip`：发布目录 559 个文件、243.39 MB，ZIP 93.98 MB，SHA-256 为 `6a83f654cb28d62b539b631e8da92762744943afeff1d798ddc61a35ca2aa130`，与 `.sha256` 一致。
- ZIP 只有一个顶层目录，包含 `MicaTune.Config.Native.dll`、`MicaTune.Storage.Native.dll`、`MicaTune.Engine.dll`、全部页面/资源 XBF、`MicaTune.pri`、README、LICENSE、NOTICE 和第三方声明；不含 PDB、`MicaTuneData`、`cache` 或 `userdata`。
- 将 ZIP 解压到独立目录后启动真实 `MicaTune` 窗口，UI Automation 得到相同的 66 首曲目、当前标题和 0.72 音量；进程模块列表确认两个原生 DLL 均从解压目录加载，窗口正常关闭退出。
- 上述真实迁移和便携包验证在最终版本号推进到 `0.1.0-alpha.10` 之前完成；版本同步后再次构建 Debug/Release 并启动 Release 窗口，关于页已确认显示 `版本 0.1.0-alpha.10 · 早期开发阶段`。该便携包属于历史验证产物，后续清理时已删除；当前 alpha.12 的重新打包与验证见 18.28。

### 18.26 Alpha 兼容规则重置与 `library.cfg v2`

- 明确 `0.1.0-alpha.*` 阶段不保证跨版本兼容性，历史 alpha 约定可直接推翻；`0.1.0` 正式版发布后再冻结兼容基线。
- `library.cfg` 升级为 `version 2`：`root_id`/`track_id` 使用 `ulong`，Root 与 Track 分别维护独立的 0-based 命名空间，新增时分配当前最小空闲值，删除或清空后空闲 ID 可复用。
- Track 增加显式 `position` 字段，映射器要求文件内位置组成连续 `0..N-1`，加载后按位置排序，规范写出不依赖文件行顺序。
- 删除曲目、清空音乐库及启动恢复清理失联曲目时重排剩余 `position`、删除对应封面缓存；封面加载按 `TrackItem` 区分，并在移除时取消在途任务，避免复用 ID 继承旧封面。
- `PreferencesService`、`PlaybackStateService`、`LibraryService` 与 `AppPaths` 移除旧结构化 JSON 路径和反序列化代码；旧 JSON 与 `library.cfg v1` 保持原样但不参与读取或迁移。
- `MicaTune.App.Config.Tests` 扩展为 86 项，覆盖 v2 往返、`ulong` 上界与溢出、位置连续性与重复 position、独立命名空间、最小空闲 ID 重启后复用、乱序文件/文件夹输入、写前领域校验、旧 JSON 保留但忽略、v1 回退、封面缓存删除、损坏文件不覆盖等行为。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；四套测试在两种配置下全部通过（151 / 65 / 39 / 86）。本轮未重新执行真实窗口 UI Automation，也未生成 alpha.10 便携包。

### 18.27 产品统一更名为 MicaTune

- 解决方案、项目与目录、C# 命名空间、C++20 模块、C ABI 前缀、DLL/EXE 文件名、资源逻辑名、XBF/PRI、测试程序和打包脚本统一更名为 `MicaTune`。
- 应用数据目录改为 `%LocalAppData%\MicaTune`、便携回退目录 `MicaTuneData`、临时目录 `%TEMP%\MicaTune`、日志 `cache/micatune.log`；Alpha 无兼容规则下不迁移旧数据目录。
- 关于页、标题栏、设置与外观说明、README、NOTICE、第三方说明目录和 GitHub 仓库链接同步改为 `MicaTune`。
- 旧工程名和旧 ABI 前缀在跟踪源码、项目文件和文档中清零；C ABI 使用 `mt_config_*`、`mt_storage_*`、`MT_CONFIG_*`、`MT_STORAGE_*`。
- `v0.1.0-alpha.11` 是更名前创建的代码隔离基线标签；当时源码与文档版本已统一推进到 `0.1.0-alpha.12`。
- 更名后的代码先在旧目录完成构建验证，随后完成工作区目录更名并清理 `.vs/`、所有 `bin/obj/` 与 `artifacts/`；再从 `MicaTune` 新路径执行干净 Restore，Debug x64 与 Release x64 完整构建和四套测试均通过（151 / 65 / 39 / 86）。
- 目录改名后的构建与测试完成后，又对 `0.1.0-alpha.12` 执行了真实窗口 UI Automation、便携打包与解压启动验证，结果见 18.28。

### 18.28 `v0.1.0-alpha.12` 分发验证

- Release 真实窗口正常启动和关闭，窗口标题为 `MicaTune`；关于页显示 `版本 0.1.0-alpha.12 · 早期开发阶段`。
- 设置 → 外观页面可打开，主题色说明为“设置 MicaTune 的强调色”，`ThemeModeComboBox` 可访问。
- 关于 → 开放源代码许可列表滚动收集到 17 个唯一许可条目，覆盖 MicaTune、.NET Runtime、Windows App SDK、WebView2、Windows ML、SDK BuildTools 和 System.Numerics.Tensors。
- Release 进程加载的程序集与原生模块均来自当前输出目录；`%LocalAppData%\MicaTune` 自动创建默认 `autoexec.cfg`、`playback-states.cfg` 和空 `library.cfg v2`，关闭后无临时文件残留，Release 输出未回退创建 `MicaTuneData`。
- `scripts/Package-Portable.ps1` 成功生成：
  - `artifacts/MicaTune-0.1.0-alpha.12-win-x64-portable.zip`
  - `artifacts/MicaTune-0.1.0-alpha.12-win-x64-portable.zip.sha256`
- 发布目录 559 个文件、243.39 MB；ZIP 560 个条目、98,553,504 字节（约 93.99 MB）；SHA-256 为 `e155be254f5565354644fab9738b0bac764390063e7aa87d759d72f267ce833b`，独立重算与 `.sha256` 一致。
- ZIP 只有一个顶层目录 `MicaTune-0.1.0-alpha.12-win-x64`，包含 `MicaTune.exe`、`MicaTune.dll`、`MicaTune.Engine.dll`、两个原生 DLL、`MicaTune.pri`、页面/资源 XBF、自包含 .NET Runtime 与许可声明；无 PDB、`MicaTuneData`、`cache` 或 `userdata`。
- 将 ZIP 解压到独立临时目录后启动真实窗口：关于页版本为 `0.1.0-alpha.12`，5 个 `MicaTune*` 模块全部从解压目录加载，其中两个原生 DLL 路径正确；窗口正常关闭，退出码 0，未创建便携目录回退数据，临时解压目录随后删除。

### 18.29 音频格式硬性白名单纠偏

- 依据 Microsoft Learn《Supported codecs》中 Windows 随附音频 codec/format 支持表，将 `LibraryService.SupportedExtensions` 固定为 `.mp3`、`.flac`、`.wav`、`.m4a`、`.aac`；不引入运行时编解码器探测或按设备能力动态放行。
- `.ogg` 与 `.opus` 被硬性排除：文件夹扫描、文件添加与拖放过滤不会接收，扩展名比较不区分大小写。
- 启动恢复时，旧 `library.cfg` 中已有的 `.ogg`/`.opus` 条目会被移除，剩余 `position` 重新规范为连续顺序，对应封面缓存被删除，源音频文件保持不变。
- `MicaTune.App.Config.Tests` 当时扩展为 96 项，覆盖白名单精确匹配、文件夹扫描过滤、文件添加过滤、旧库条目清理、`position` 重排、封面缓存删除及源文件保留。
- Debug x64 与 Release x64 完整解决方案构建通过；当时四套自动化测试在两种配置下全部通过（151 / 65 / 39 / 96）。该轮未重新执行真实窗口 UI Automation、真实 MP3/M4A/AAC 样本播放或便携打包。

### 18.30 播放引擎假后端测试基线

- 新增 `tests/MicaTune.Engine.Tests`，目标框架为纯 `net11.0` x64，仅引用 `MicaTune.Engine`，不引用 WinUI、WinRT、App 或原生配置/存储项目。
- 新增 `FakePlaybackBackend` 与 `SequenceRandom`：假后端记录加载、定位、播放/暂停、元数据、传输状态和释放调用，并可手动触发媒体打开、结束、失败、位置、时长及系统上一首/下一首事件；随机源按显式序列返回候选索引。
- 测试覆盖队列设置与空队列、曲目选择、同曲目重开、待定位和超尾回退、异步加载竞态、过期失败、释放竞态、播放/暂停、三秒上一首规则、循环模式与越界回绕、随机历史与耗尽重置、媒体结束处理、定位与时长钳制、播放状态去重、音量/静音、媒体失败、队列替换/清空、系统媒体命令和释放后事件忽略。
- `MicaTune.Engine.Tests` 在 Debug x64 与 Release x64 均通过 234 项检查；当时五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 96 / 234）。
- Debug x64 与 Release x64 完整解决方案构建通过。本轮未修改播放引擎运行行为，也未重新执行真实窗口 UI Automation、真实设备媒体播放或便携打包。

### 18.31 C++ 静态运行库与依赖约束核对

- 三个自编生产原生项目与三个原生测试项目均已显式设置 Debug 为 `/MTd`（`MultiThreadedDebug`）、Release 为 `/MT`（`MultiThreaded`）；`MicaTune.Storage.Tests` 原有的默认运行库继承已补齐为显式静态设置。
- 对 Debug/Release 的两个生产原生 DLL 与三个原生测试 EXE 执行 `dumpbin /dependents`，均未发现 `VCRUNTIME*`、`MSVCP*` 或 `ucrtbase` 动态运行库依赖。
- Debug x64 与 Release x64 完整解决方案构建通过；`MicaTune.Storage.Tests` 在两种配置下均通过 39 项检查。
- 当前最小 C++/WinRT WinUI 3 验证工程和全部自编 C++20 模块均按 D-023 使用 `/MT`/`/MTd`；Windows App SDK/WinUI 预编译平台组件按其自身运行库分发，不作为自编代码改用 `/MD` 的理由。

### 18.32 C++/WinRT WinUI 3 最小验证工程

- 新增 `tests/MicaTune.WinUI.Validation`，目标为 unpackaged x64 C++20 WinUI 3 桌面程序；项目设置 `WindowsPackageType=None`、`AppxPackage=false`、`WindowsAppSDKSelfContained=true`，最低平台版本保持 `10.0.19041.0`。
- 显式包引用只有 `Microsoft.WindowsAppSDK 2.7.2`、`Microsoft.Windows.CppWinRT 3.1.261203.4` 和 `Microsoft.Windows.SDK.BuildTools 10.0.28000.3231`；未引入 WIL 或其他第三方库，Windows App SDK 传递依赖除外。
- 工程显式使用静态运行库：Debug `/MTd`、Release `/MT`。Release EXE 的 `dumpbin /dependents` 只列出 Windows 系统 DLL，无 `VCRUNTIME*`、`MSVCP*` 或 `ucrtbase` 依赖；未采用官方示例的 HybridCRT 方案。
- XAML 编译生成 `App.xbf`、`MainWindow.xbf`、`MainPage.xbf` 和 `MicaTune.WinUI.Validation.pri`；`MainPage` 使用 `x:Bind StatusText` 验证绑定，并声明返回 `IAsyncAction` 的按钮事件处理器。
- 实测 `winrt::resume_after` 之后的 C++/WinRT 续体不保证位于 WinUI UI 线程；事件处理器通过 `DispatcherQueue.TryEnqueue` 显式回到 UI 线程后更新状态与按钮可用性。
- Debug x64 与 Release x64 构建通过。Debug/Release 真实窗口均可由 UI Automation 找到 `ValidationTitle`、`ValidationStatus` 和 `AsyncValidationButton`；初始绑定文本为 `Binding ready`，调用按钮后异步更新为 `Async event completed`，窗口正常关闭且退出码为 0。
- 将 Release 输出复制到独立临时目录后再次启动验证：目录共 298 个文件，`MicaTune.WinUI.Validation.exe`、`Microsoft.ui.xaml.dll` 和 `Microsoft.WindowsAppRuntime.dll` 均从该临时目录加载，无系统级 Windows App SDK Runtime 依赖；UI Automation 结果与构建目录一致，退出码为 0。
- 完整解决方案 Debug/Release 构建通过；当时五套自动化测试在两种配置下继续全部通过（151 / 65 / 39 / 96 / 234）。验证工程不改变正式 MicaTune 应用、版本号或打包脚本。
- `v0.1.0-alpha.13` 是该迁移前工程基线的附注标签；应用与 Engine 项目版本仍保持 `0.1.0-alpha.12`，没有生成新的便携发布包。

### 18.33 `v0.1.0-alpha.14` ViewModel 职责拆分

- 将原 883 行的 `PlayerViewModel` 拆为四个单一职责组件：`LibraryTrackCollection`（音乐库集合与搜索）、`CoverScheduler`（封面缓存/缩略图任务与取消）、`AppearanceState`（外观模式、透明效果与强调色）、`PlaybackCoordinator`（播放引擎、播放命令、事件与双文件持久化）。
- `PlayerViewModel` 收敛为面向 UI 的薄门面，保留现有公开属性、方法、事件以及 `MainWindow`、`PlayerBar`、`LibraryPage` 的调用方式，不改变 CFG 格式、播放行为或用户可见文案。
- `MicaTune.App.Config.Tests` 扩展为 122 项，新增覆盖库集合替换/搜索/添加/移除/清空以及外观状态加载、规范化和写回。
- 应用与 Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-alpha.14`。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 234）。
- Debug/Release 的 App 与 Engine `ProductVersion` 均为 `0.1.0-alpha.14`；App 输出包含 `Controls\WatermarkOverlay.xbf`，程序集包含 `WatermarkOverlay` 与四个新职责组件类型。
- 本轮为结构重构，未重新生成便携发布包，也未修改播放引擎、原生配置/存储模块或 UI 布局；未执行真实窗口 UI Automation，以避免写入本机真实 `%LocalAppData%\MicaTune` 数据。

### 18.34 `v0.1.0-alpha.15` WinUI 内建 `ContentThemeTransition` 动效调整

- `MainWindow` 的 `PageHost` 从 `Grid` 改为 `ContentControl`；六个页面由代码创建并持有，不再在 XAML 中作为同级子节点声明。
- 页面级切换改用 `ContentThemeTransition`，保留 140 DIP 纵向、160 DIP 横向偏移和进入/返回方向；许可文档内容改用 `ContentThemeTransition.VerticalOffset = +20`，通过替换 `LicenseDocumentView` 内容触发。
- 删除 `MainWindow` 与 `LicensesPage` 中全部自定义 Storyboard、`DoubleAnimation`、`ExponentialEase`、`TranslateTransform`、`HoldEnd` 停止/复位以及 `PageHost.Children` 手动挂载代码。
- `ContentThemeTransition` 的时长、缓动、透明度和速度由 WinUI 内部管理，公开 API 不提供调参入口；当前应用只控制偏移、方向与是否启用。
- 隔离数据目录下的真实窗口 UI Automation 走通音乐库、正在播放、设置、外观、关于、许可及返回路径。许可文档切换的截帧分析确认内容向上移动并逐渐显现（文本顶部约 `y=179 → 177 → 175 → 173`）。
- 应用与 Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-alpha.15`；Debug/Release 的 App 与 Engine `ProductVersion` 均为 `0.1.0-alpha.15`。
- `v0.1.0-alpha.15` 标签已创建并推送，并作为无附件的 source-only Release 发布；没有便携包、安装包或校验文件附件。
- Debug/Release 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 234）。
- 长期可选的方案 B（`Frame + NavigationThemeTransition + SlideNavigationTransitionInfo`）未实现；当前仅在代码结构上保留独立的 `PageTransitionKind` 和 `CreatePageTransitions` 边界，未来若方案 A 不足可再评估。

### 18.35 `v0.1.0-beta.1` Beta 起始快照

- 将 App/Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-beta.1`；关于页阶段文案改为“Beta 测试阶段”。
- 功能集与 `0.1.0-alpha.15` 一致，不新增功能；Beta 阶段进入功能、数据契约和架构迁移冻结。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 234）。
- Debug/Release 的 App 与 Engine `ProductVersion` 均为 `0.1.0-beta.1`；预发布水印资源保持启用。
- 隔离环境 UI Automation 确认关于页运行时显示 `版本 0.1.0-beta.1 · Beta 测试阶段`。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-beta.1-win-x64-portable.zip`：发布目录 559 文件 / 255,221,472 字节（约 243.4 MiB）；ZIP 559 文件条目 / 98,553,794 字节（约 93.99 MiB）；SHA-256 为 `473d29505b3cc80ad52d3ac350aedebb0cdf3142691914c8fab43680d9151d2a`。
- 便携包校验确认 XBF/PRI、两个原生 DLL、自包含运行时、项目许可与 14 份第三方声明齐全；无 PDB、`MicaTuneData`、`cache` 或 `userdata`；第三方声明哈希全部匹配；自编原生 DLL 无动态 VC++/UCRT 依赖。
- 解压后的 beta.1 便携包可正常启动，并在干净安装的 Windows 10 22H2 Home 上正常启动。
- 后续 Beta 迭代以缺陷修复、低风险优化和稳定性验证为主。

### 18.36 Beta.1 后续修复：切歌异步加载竞态

- `PlaybackEngine` 为每次源加载分配递增版本并传递取消令牌；新选择、清空队列和释放会使旧加载失效。
- `IPlaybackBackend.SetSourceAsync` 接收源版本与取消令牌，`MediaOpened` 返回活动源版本；Windows 适配器只在请求仍为最新时提交 `MediaPlayer.Source`，`PlaybackEngine` 只接受与当前加载匹配的打开事件。
- `MicaTune.Engine.Tests` 新增 14 项检查，覆盖新加载先完成而旧加载后完成、旧结果不得覆盖新 Source、迟到旧 `MediaOpened` 忽略、清空队列与释放取消在途加载；当前为 248 项。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 248）。
- 本次修复不改变版本号、CFG schema、UI 布局或用户可见功能；未执行真实窗口 UI Automation 和便携打包。

### 18.37 Beta.2 后续修复：加载失败后的播放重试

- `TogglePlayPauseAsync` 区分“加载进行中”和“当前 Source 未加载且没有在途加载”；后者按播放时重新调用 `SelectTrackAsync(currentTrack, autoplay: true, _pendingSeek)`。
- 修复 `SetSourceAsync` 抛出异常后播放按钮无反应，以及 `MediaFailed` 在 `MediaOpened` 之前发生时无法重试的问题。
- 重试保留原待恢复位置；加载进行中再次按播放仍只设置待自动播放，不重复触发源加载。
- 保持既有边界：不自动跳到下一首，不改变错误通知、播放状态文案、CFG schema 或 UI 布局。
- `MicaTune.Engine.Tests` 新增 14 项检查，当前为 262 项；Debug x64 与 Release x64 完整解决方案无警告构建通过，五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 262）。
- 该单独修复提交未修改版本号；随后按分发准备将版本同步到 `0.1.0-beta.3`。

### 18.38 `v0.1.0-beta.3` 分发准备

- 将 App 与 Engine 项目版本、关于页、README 和 HANDBOOK 的当前版本同步到 `0.1.0-beta.3`。
- 该版本包含 `v0.1.0-beta.2` 的异步切歌 Source 竞态修复，以及后续的加载失败后播放重试修复；功能集、CFG schema、默认值、数据职责和 Beta 架构冻结边界保持不变。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 122 / 262）。
- Debug/Release 的 App 与 Engine `ProductVersion` 均为 `0.1.0-beta.3`；预发布水印继续自动启用。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-beta.3-win-x64-portable.zip`：发布目录 559 文件 / 255,223,046 字节（约 243.4 MiB）；ZIP 为 560 条目（1 个顶层目录条目 + 559 个文件条目）/ 98,554,641 字节（约 93.99 MiB）；独立 SHA-256 与 `.sha256` 均为 `a9098707290a8f6bfaa15f8f45209bce8b04f58f0c0bcc98748d1bf4e6b0ea82`。
- ZIP 只有单顶层目录 `MicaTune-0.1.0-beta.3-win-x64`，必需 EXE/DLL、11 个 XBF、`MicaTune.pri`、自包含 .NET 11.0.1 Runtime、项目许可和 14 份第三方声明均齐全；不含 PDB、`MicaTuneData`、`cache` 或 `userdata`。
- `THIRD-PARTY-NOTICES/SHA256SUMS.txt` 的 14 份声明哈希全部匹配；两个自编 Release 原生 DLL 均无动态 `VCRUNTIME*`、`MSVCP*` 或 `ucrtbase` 依赖；包内 App/Engine/EXE `ProductVersion` 均为 `0.1.0-beta.3`，`AboutPage.xbf` 已包含 Beta.3 文本。
- 本地自动校验完成了程序集、包内容、哈希、运行时和许可检查；未自动执行解压副本的真实窗口启动或 UI Automation，以保护本机真实数据目录。`v0.1.0-beta.3` 已作为 GitHub pre-release 发布，附便携 ZIP 和 `.sha256`。

### 18.39 音量图标四档静态切换

- 回退自绘 `VolumeGlyph` 和 Composition 动画；`MuteButton` 恢复为单个 `FontIcon`，直接替换 Windows 内置字体字形。
- 使用 `SymbolThemeFontFamily` 提供的 Segoe Fluent Icons / Segoe MDL2 Assets：`U+E74F` 静音、`U+E993` 一档、`U+E994` 二档、`U+E995` 三档，四个码位在两个字体中均存在。
- 档位由 `1/3`、`2/3` 两个边界直接决定；不播放动画，不添加高光、变暗、缩放或其他视觉状态，也不读写 Windows 系统主音量。
- `MicaTune.App.Config.Tests` 新增 8 项字形映射检查，当前为 130 项；Debug x64 与 Release x64 完整解决方案无警告构建通过，五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 130 / 262）。
- 本次不增加项目 XBF 或发布必需文件，不改变 `Package-Portable.ps1` 的必需资源列表。
- 该修改发生在 `v0.1.0-beta.3` 发布之后，不包含在已发布的 Beta.3 便携 ZIP 中。

### 18.40 `v0.1.0-beta.4` 分发准备

- 将 App 与 Engine 项目版本、关于页、README 和 HANDBOOK 的当前版本同步到 `0.1.0-beta.4`。
- 该版本保持 Beta 功能、CFG schema、默认值、数据职责和 C++20 迁移冻结；包含 `v0.1.0-beta.3` 后的四档静态音量图标修复和内部代码组织整理，不包含候选缺陷修复。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 130 / 262）。
- Debug/Release 的 App 与 Engine `ProductVersion` 均为 `0.1.0-beta.4`；预发布水印继续自动启用。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-beta.4-win-x64-portable.zip`：发布目录 559 文件 / 255,228,363 字节（约 243.4 MiB）；ZIP 为 560 条目（1 个顶层目录条目 + 559 个文件条目）/ 98,557,053 字节（约 93.99 MiB）；独立 SHA-256 与 `.sha256` 均为 `cca3725ce49e1b4ec388f4d4fb19d715222ce3b1cd43c50d5876d878f84e74d1`。
- ZIP 只有单顶层目录 `MicaTune-0.1.0-beta.4-win-x64`，必需 EXE/DLL、11 个 XBF、`MicaTune.pri`、自包含 .NET 11.0.1 Runtime、项目许可和 14 份第三方声明均齐全；不含 PDB、`MicaTuneData`、`cache` 或 `userdata`。
- `THIRD-PARTY-NOTICES/SHA256SUMS.txt` 的 14 份声明哈希全部匹配；两个自编 Release 原生 DLL 仅依赖 `KERNEL32.dll`，无 `VCRUNTIME*`、`MSVCP*` 或 `ucrtbase`；包内 App/Engine/EXE `ProductVersion` 均为 `0.1.0-beta.4`，`AboutPage.xbf` 已包含 Beta.4 文本。
- 未自动执行解压副本的真实窗口启动或 UI Automation，以保护本机真实数据目录；便携 ZIP 与 `.sha256` 已生成，尚未发布。

### 18.41 文件激活、单实例与 Inno Setup 注册

- 新增 `ActivationFileResolver`，支持解析 `Launch`、`CommandLineLaunch`、`File` 激活数据及启动命令行中的文件路径，并进行引号处理、存在性检查和 `.mp3/.flac/.wav/.m4a/.aac` 白名单校验。
- `App` 使用 Windows App SDK `AppInstance` 注册固定单实例键；第二实例通过 `RedirectActivationToAsync` 将激活转发给主实例并退出，主实例将文件请求派发到 UI 线程并唤起已有窗口。
- `MainWindow` 在音乐库初始化完成前排队文件激活请求；`PlayerViewModel.OpenExternalFileAsync` 在必要时将文件加入音乐库，然后选中并立即播放。
- `MicaTune.App.Config.Tests` 新增 6 项激活路径解析检查，当前总数为 136；Debug/Release 完整解决方案无警告构建通过，五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 136 / 262）。
- 手动 Inno Setup 工程注册 5 个版本稳定 ProgID、扩展名 `OpenWithProgids` 和 `Capabilities`，并登记 `RegisteredApplications`；安装器不写入扩展名默认值，不强制覆盖用户现有选择。
- 安装完成页提供打开 `ms-settings:defaultapps` 的选项，方便用户自行选择和更换默认应用。
- Inno Setup 7.1.1 编译通过，生成 `MicaTune-Setup-0.1.0-beta.5-win-x64.exe`（69,263,186 字节，产品版本 `0.1.0-beta.5`）；安装器使用的 Beta.5 发布目录已刷新为 559 文件 / 255,235,359 字节，包含文件激活和单实例代码。
- 实际文件打开已通过安装后的应用验证；单实例转发、安装完成页默认应用设置入口以及完整安装/卸载回归仍需在隔离环境中手动验证。

### 18.42 自定义应用图标

- 添加 `res/MicaTune.ico`，包含 16、24、32、48、64、72、96、128、256 px 共 9 个 32-bit 图像帧。
- `MicaTune.App.csproj` 通过 `ApplicationIcon` 将图标嵌入 `MicaTune.exe`，并以 `MicaTune.ico` 内容项复制到构建和发布根目录。
- `MainWindow.InitializeWindowChrome` 在图标文件存在时调用 `AppWindow.SetIcon`，设置窗口、任务栏与 Alt+Tab 图标；自定义标题栏和关于页直接使用 `ms-appx:///MicaTune.ico`。
- `scripts/Package-Portable.ps1` 将 `MicaTune.ico` 加入发布必需项；受跟踪的 `packaging/MicaTune.iss` 通过 `SetupIconFile` 引用仓库中的同一图标。
- Debug/Release 完整解决方案无警告构建通过，五套测试在两种配置下全部通过（151 / 65 / 39 / 136 / 262）；已确认图标进入 `MicaTune.exe`、`MicaTune.pri`、构建输出和自包含发布输出。

### 18.43 `v0.1.0-rc.1` 候选发布准备

- 将 App/Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-rc.1`；关于页阶段文案改为“RC 测试阶段”。
- RC.1 在 Beta.5 功能集基础上并入自定义应用图标和安装器强制许可确认等分发收尾改动；继续冻结功能、CFG schema、默认值、播放规则、数据职责和 C++20 迁移，不包含后续候选缺陷修复。
- Debug/Release 完整解决方案无警告构建通过；五套测试在两种配置下全部通过（151 / 65 / 39 / 136 / 262）。
- Debug/Release 的 App、Engine 与 EXE `ProductVersion` 均为 `0.1.0-rc.1`；预发布水印继续自动启用，输出包含 `Controls\WatermarkOverlay.xbf` 和 `MicaTune.ico`，`AboutPage.xbf` 已包含 RC.1 版本与阶段文案。
- RC.1 自包含发布目录包含 560 文件 / 256,532,597 字节、11 个 XBF、`MicaTune.ico`，不含 PDB；App/Engine `ProductVersion` 均为 `0.1.0-rc.1`。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-rc.1-win-x64-portable.zip`：561 个 ZIP 条目、单顶层目录 `MicaTune-0.1.0-rc.1-win-x64`、101,977,951 字节；独立 SHA-256 与 `.sha256` 均为 `55882b043cf9c1eed2c48caeba1314aa9aaa4b896b3f53cdb3942ab36efd0337`。
- 受跟踪的 `packaging/MicaTune.iss` 已同步为 `MyAppVersion=0.1.0-rc.1`、`PublishDir=publish\MicaTune-0.1.0-rc.1-win-x64` 和 `VersionInfoVersion=0.1.0.6`，并已由 Inno Setup 7.1.1 编译为 `MicaTune-Setup-0.1.0-rc.1-win-x64.exe`（69,869,655 字节）；每次打包前需复制该脚本到 `artifacts/InstallerProject/`。

### 18.44 覆盖安装注册表条件写入

- `[Registry]` 的 29 条字符串值全部增加 `Check: HklmStringValueNeedsWrite(...)`；该函数通过 `RegQueryStringValue` 读取 HKLM 当前值，只在值缺失或与目标内容不同时写入。
- `DefaultIcon` 与 `Capabilities\ApplicationIcon` 由 `HklmIconPathValueNeedsWrite` 生成带引号和 `,0` 的期望路径；打开命令由 `HklmOpenCommandValueNeedsWrite` 生成 `"{app}\MicaTune.exe" "%1"`，安装目录变化时仍能正确更新。
- 原有 `uninsdeletekey`、`uninsdeletevalue` 保持不丢弃；相同 AppId 覆盖安装继续沿用既有卸载日志。Inno Setup 自身维护的卸载注册项和卸载日志追加行为不改变。
- 更新后的受跟踪脚本通过 Inno Setup 7.1.1 临时编译（69,870,103 字节）；已发布的 RC.1 安装器（69,869,655 字节）早于该优化，需要重新打包才能包含此行为。

### 18.45 `v0.1.0-rc.2` 候选发布准备

- 将 App/Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-rc.2`；本版本只并入 18.44 的覆盖安装注册表条件写入修复。
- Debug/Release 完整解决方案无警告构建通过；五套测试在两种配置下全部通过（151 / 65 / 39 / 136 / 262）。
- App、Engine 与 EXE `ProductVersion` 均为 `0.1.0-rc.2`；预发布水印继续启用，`AboutPage.xbf` 已包含 RC.2 版本与阶段文案。
- RC.2 自包含发布目录包含 560 文件 / 256,532,595 字节、11 个 XBF、`MicaTune.ico`，不含 PDB；App/Engine `ProductVersion` 均为 `0.1.0-rc.2`。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-rc.2-win-x64-portable.zip`：561 个 ZIP 条目、单顶层目录 `MicaTune-0.1.0-rc.2-win-x64`、101,977,985 字节；独立 SHA-256 与 `.sha256` 均为 `dd5adc530ae7a364eedb6ed3ebd53c45817be80fd052a6c0d7e3dc18918a4a60`。
- 受跟踪的 `packaging/MicaTune.iss` 已同步为 `MyAppVersion=0.1.0-rc.2`、`PublishDir=publish\MicaTune-0.1.0-rc.2-win-x64` 和 `VersionInfoVersion=0.1.0.7`，并由 Inno Setup 7.1.1 编译为 `MicaTune-Setup-0.1.0-rc.2-win-x64.exe`（69,845,943 字节）；安装器 `ProductVersion` 为 `0.1.0-rc.2`，数值文件版本为 `0.1.0.7`。

### 18.46 `v0.1.0` 正式版发布

- 将 App/Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0`；关于页静态与运行时均显示 `Version 0.1.0`，名称下不显示产品说明，不再附加阶段文案。
- 在 RC.2 基础上保留覆盖安装注册表条件写入优化，不新增功能或数据行为；`0.1.0` 正式构建确立后续版本的兼容基线。
- Debug/Release 完整解决方案无警告构建通过；五套测试在两种配置下全部通过（151 / 65 / 39 / 136 / 262）。
- App、Engine 与 EXE `ProductVersion` 均为 `0.1.0`；测试水印已从构建项、程序集和输出目录移除，`AboutPage.xbf` 包含 `Version 0.1.0`，不含产品说明或阶段后缀。
- 自包含发布目录 `MicaTune-0.1.0-win-x64` 包含 559 文件 / 256,528,419 字节、10 个 XBF、`MicaTune.ico`，不含 PDB 和水印；App/Engine/EXE `ProductVersion` 均为 `0.1.0`。
- `scripts/Package-Portable.ps1` 生成 `MicaTune-0.1.0-win-x64-portable.zip`（101,970,162 字节），SHA-256 为 `fa89fb137cc6cbdfd24232f05be383d568a28db7499694747ea57ddc1f54183f`；独立校验与 `.sha256` 一致，ZIP 不含 PDB 或水印。
- 受跟踪的 `packaging/MicaTune.iss` 配置为 `MyAppVersion=0.1.0`、`PublishDir=publish\MicaTune-0.1.0-win-x64` 和 `VersionInfoVersion=0.1.0.8`，并由 Inno Setup 7.1.1 编译为 `MicaTune-Setup-0.1.0-win-x64.exe`（69,875,037 字节）；安装器 `ProductVersion` 为 `0.1.0`，数值文件版本为 `0.1.0.8`。
- `v0.1.0` 标签已推送，GitHub Release 已于 2027-01-01 00:00 发布。

### 18.47 Library Root 路径包含校验修复

- 新增 `PathContainment.TryGetRelativePath`，先规范化根目录与候选绝对路径，再通过 `Path.GetRelativePath` 判断包含关系；拒绝跨盘符、根外路径、根目录自身以及首个路径段为 `..` 的遍历，同时不误伤 `..Song.mp3` 这类合法文件名。
- `LibraryService.TryResolveTrackPath` 复用该判断，并在组合前拒绝绝对形式的曲目相对路径；`TryGetRelativePath` 不再手工拼接容易在根目录产生重复分隔符的前缀。
- `MicaTune.App.Config.Tests` 新增 11 项检查，覆盖盘符根、UNC 共享根、共享前缀目录、不同盘符、根目录自身和双点文件名，当前共 147 项。
- Debug x64 与 Release x64 完整解决方案无警告构建通过；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 147 / 262）。

### 18.48 C++20 播放引擎核心第一阶段

- 新建纯 C++20 静态库 `MicaTune.Engine.Core`，实现 `PlaybackEngine` Pimpl 门面、线程安全邮箱、不可变 `PlaybackSnapshot`、命令/事件类型、`IPlaybackBackend`、`SerialPlaybackExecutor` 及可注入随机源。
- 状态机只在注入执行器上串行写入；UI、缓存和后台线程可并发投递命令，后端可从任意线程投递事件。相邻进度/时长事件在未消费邮箱尾部合并，关停排空队列并 join 线程。
- 新建 `MicaTune.Engine.Core.Tests`，使用确定性手动执行器、假后端和 `SequenceRandom`，通过 270 项检查；覆盖队列、切歌竞态、失败重试、播放/循环/随机/定位、系统媒体命令、两类修正行为、并发生产者、跨线程后端事件和邮箱合并。
- 单曲随机 + `RepeatMode.Off` 在 C++ 核心中统一把手动下一首和自然播完视为队尾；新曲目成为当前选择时会在等待媒体打开前发出 `StateSaveRequested`。原 C# 引擎未修改。
- Debug/Release 完整解决方案无警告构建通过；六套自动化测试在两种配置下全部通过（151 / 65 / 39 / 147 / 262 / 270）；Release 测试 EXE 仅依赖 Windows 系统同步 API 与 `KERNEL32.dll`，不依赖动态 VC++/UCRT 运行库。

### 18.49 `0.2.0-alpha.1` AppCore 基础纵切片

- 新建纯 C++20 静态库 `MicaTune.Runtime`，提供 `Error`、`Result<T>`、线程安全取消令牌与通知注册、`TaskLifetime`/`TaskLease`、`SerialExecutor` 和非阻塞有界 `BoundedTaskPool`；关停会排空已接收任务并 join 工作线程。
- 调整 `MicaTune.Engine.Core` 的类型边界：`TrackId`/`RootId` 改为数值强类型，`TrackData` 使用 `std::filesystem::path` 路径类型；播放状态机行为不变，原 270 项检查继续通过。
- 新建纯 C++20 静态库 `MicaTune.AppCore`，实现 `AppPreferences`、`AppPlaybackState`、`LibraryState`、`LibraryRoot`、`TrackEntry` 领域模型，以及 `autoexec.cfg v1`、`playback-states.cfg v1`、`library.cfg v2` 的 C++ 映射和规范序列化。
- AppCore 通过 `IConfigStore` 注入字节级事务读写，并由 `ConfigFacade` 执行缺失默认文件创建、解析/映射、序列化往返校验、原子写入委托与结构化 `SaveResult`；不包含 Windows `Storage.Native` 适配器。
- 新建 `MicaTune.Runtime.Tests` 与 `MicaTune.AppCore.Tests`，覆盖 `Error`/`Result`、取消、执行器、任务池、任务生命周期、默认 CFG、旧 JSON 保持原样且忽略、三套映射黄金样例、损坏/不支持版本不覆盖、`ulong` 边界、重复 ID、孤立 Track、连续 `position`、未知命令忽略、保存失败保留旧内容和规范往返。
- Debug/Release 完整解决方案无警告构建通过；八套自动化测试在两种配置下全部通过（151 / 65 / 39 / 147 / 262 / 270 / 48 / 146）。
- 该基础切片已固定为 source-only 附注标签 `v0.2.0-alpha.1`，不含便携包、安装器或二进制 Release 附件；后续 AppCore 曲库生命周期与扫描切片不包含在该标签内。
- 现有 C# `0.1.0` 应用仍为唯一运行链路；App/Engine/About/README/安装器版本保持不变，只有准备可运行的 0.2 alpha 产物时才统一同步版本。

### 18.50 AppCore 曲库生命周期与扫描切片

- 在 `MicaTune.AppCore` 中新增 `ILibraryFileSystem`、`ICoverCache`、`TryGetContainedRelativePath` 和 `LibraryService`，将现有 C# 曲库生命周期与扫描规则迁入纯 C++20 边界。
- `LibraryService` 已覆盖 `Restore`、`ScanFolder`、`AddFiles`、`AddScannedFolder`、`RemoveTrack`、`ClearTracks` 和 `Tracks` 数据构建；保留输入稳定排序、Root/Track 独立最小空闲 ID、连续 `position`、同 Root 相对路径去重、失联文件和目录清理、空 Root 清理以及五种音频扩展名白名单。
- `TryGetContainedRelativePath` 使用规范化绝对路径组件和注入路径比较器完成包含判断，覆盖盘符根、UNC 共享根、共享前缀目录、不同盘符、根目录自身、父级遍历和 `..Song.mp3` 合法文件名。
- `Restore` 会删除格式不再受支持或失联的 Track 及对应封面缓存，但绝不删除源文件；损坏或不支持版本的 `library.cfg` 仍回退默认状态且不在加载阶段覆盖。
- 所有修改操作通过 `LibraryOperationResult<T>` 返回可选结构化 `SaveResult`；保存失败时当前内存曲库保持本次操作结果，成功保存后 CFG 才更新。
- `MicaTune.AppCore.Tests` 已扩展至 265 项检查，覆盖上面全部曲库行为、扫描过滤/排序、系统与重解析目录跳过（注入测试文件系统）、恢复清理、旧 `.ogg/.opus` 清理、封面缓存删除和保存失败保留内存状态。
- Debug/Release 完整解决方案无警告构建通过；八套自动化测试在两种配置下全部通过（151 / 65 / 39 / 147 / 262 / 270 / 48 / 265）。
- 当前仍未实现正式 Windows `ILibraryFileSystem` 适配器、`Storage.Native` 的 `IConfigStore` 适配器或 App 接入，项目版本继续保持 `0.1.0`。
- 本切片位于 `v0.2.0-alpha.1` 标签之后，未改变该源码里程碑标签的范围。

### 18.51 C++/WinRT MediaPlayer/SMTC 契约探针

- 新增独立验证工程 `tests/MicaTune.MediaPlayer.Probe`，不接入 `MicaTune.App` 或产品运行链路，也不建立 C#↔C++ 业务桥；仅链接 `MicaTune.Engine.Core` 以验证 `IPlaybackBackend` 契约。工程使用 C++20、MSVC `v145`、`/utf-8`、`/W4 /WX`、Debug `/MTd`、Release `/MT`，目标最低平台版本 `10.0.19041.0`，直接使用系统 Windows Runtime API，仅引用 `Microsoft.Windows.CppWinRT 3.1.261203.4`，不引用 Windows App SDK、WinUI 或 WIL。
- 探针内实现仅在测试中使用的 `ProbeMediaPlayerBackend : IPlaybackBackend`，封装 `Windows.Media.Playback.MediaPlayer`、`MediaPlaybackSession`、`MediaPlaybackCommandManager`、`MediaSource`、`StorageFile` 和 `SystemMediaTransportControls`；每次运行在唯一临时目录生成 16-bit mono 44.1 kHz PCM WAV（短音频、多个不同时长、长会话音频）和损坏 WAV 夹具，退出时删除临时目录，不提交音频二进制文件。
- 线程与公寓亲和性验证：实测 `MediaPlayer`、`MediaPlaybackSession`、`MediaPlaybackCommandManager`、`SystemMediaTransportControls`、`StorageFile`、`MediaSource` 均返回 `IAgileObject`；MTA 创建后可在其他 MTA 线程配置、设置源并播放；STA 线程创建并泵消息时可从 MTA 跨公寓控制；事件回调在后台线程触发，不保证位于对象创建线程；`PlaybackEngine` 的串行执行器线程可成功驱动后端。
- 异步加载、取消与版本隔离验证：`LoadSource` 立即返回 `Accepted`，后端持有 `StorageFile.GetFileFromPathAsync` 异步操作，并在新版本、`ClearSource` 或 `Dispose` 时取消或作废旧请求；通过可控延迟制造多个乱序完成，只有最新 `source_version` 会应用 `MediaSource` 并触发 `MediaOpened`，缺失路径通过 `SourceLoadFailedEvent` 报告源版本与错误；`ClearSource`/`Dispose` 后不再交付事件，Dispose 后异步完成不会应用源。
- 媒体事件与源隔离验证：覆盖 `MediaOpened`（携带源版本与自然时长）、`NaturalDurationChanged`、`PlaybackStateChanged`（Playing/Paused）、`PositionChanged`、`TrySetPosition`、`MediaEnded` 与损坏文件的 `MediaFailed`；原始 `MediaPlayer` 快速将损坏源替换为有效源、近播完源替换为新源时，观测到 0 次旧源 `MediaFailed`、额外 `MediaOpened` 或旧源 `MediaEnded` 泄漏，探针适配器同时按源状态门控旧事件。
- SMTC 验证：实际启用 `MediaPlayer.CommandManager` 与 `SystemMediaTransportControls`，将上一首/下一首行为设为 `Always`，注册 `NextReceived`/`PreviousReceived` 回调并在回调中设置 `args.Handled(true)`，映射为 `NextRequestedEvent`/`PreviousRequestedEvent`；Dispose 移除全部事件订阅。正常交互桌面验证中，`GlobalSystemMediaTransportControlsSessionManager` 成功发现探针会话，`TrySkipNextAsync()`/`TrySkipPreviousAsync()` 触发真实系统回调并转换为对应后端事件；在无该 SMTC 服务的隔离验证环境中，管理器返回 `0x80070424`，探针将其记录为 1 项环境 `SKIP`，仅通过探针专用合成入口验证适配器回调翻译，不将其表述为系统触发。
- 契约结论：现有 `IPlaybackBackend` 无需修改。`MediaOpenedEvent`/`SourceLoadFailedEvent` 的单调 `source_version`、非阻塞 `LoadSource` 加异步事件、线程无关的事件回调、SMTC 上/下一首事件和 `Dispose` 已能表达实测 `MediaPlayer` 语义；实现 Windows 后端时必须由适配器负责源版本失效/取消、旧源事件门控、必要的线程封送和 Dispose 清理。
- 验证结果：Debug/Release 完整解决方案无警告构建通过；原有八套自动化测试在两种配置下继续全部通过（151 / 65 / 39 / 147 / 262 / 270 / 48 / 265）；正常交互桌面 Release 探针通过 92 项检查、无跳过项且 SMTC 使用真实系统命令路径，隔离验证环境的 Debug/Release 探针均通过 88 项检查并记录 1 项 SMTC 服务缺失跳过；Release 探针 EXE 仅依赖 Windows 系统 DLL（`SHELL32.dll`、`KERNEL32.dll`、`USER32.dll`、`OLEAUT32.dll` 以及 COM/WinRT API Set），无动态 VC++/UCRT 依赖。产品与包版本保持 `0.1.0`，C# 应用仍为唯一运行链路。

### 18.52 AppCore 偏好与播放协调切片

- 在 `MicaTune.AppCore` 中新增 `IClock`/`SteadyClock` 与 `PlaybackCoordinator`，包装现有 `ConfigFacade` 和 `Engine.Core` `PlaybackEngine`，可注入假 `IPlaybackBackend`、手动执行器、可控时钟与失败注入 `IConfigStore`。
- 构造阶段加载并规范化 `autoexec.cfg` 与 `playback-states.cfg`：音量限制在 `0..1`，滚轮步长限制在 `0..100`（非有限值回退默认 `2`），主题色规范化并保留主题/透明/循环/随机/静音偏好。
- `Restore` 设置恢复队列并选择保存的当前曲目和位置，保存曲目不存在时回退第一首且位置为 `0`，空库保持无当前曲目；恢复选择以 `autoplay=false` 提交并抑制初始状态覆盖，因此启动绝不自动播放，超过媒体时长的位置仍由引擎回退到结束前约 50ms。
- 偏好 setter 立即更新权威内存偏好、提交对应引擎命令并同步保存；位置更新按 5 秒节流保存，`SeekToFraction`/`SeekBy` 按 350ms 节流保存；暂停、切歌、移除替代、清空、显式 `SaveState` 与 `Dispose` 立即保存。
- 移除当前曲目时选择删除位置附近的替代曲目并保持暂停；移除最后一首或清空队列后保存空播放状态；移除普通曲目保持当前播放状态并触发保存。`Dispose` 幂等保存播放状态与偏好，随后排空任务、释放引擎并关闭后端，释放后的操作不再修改状态或后端。
- `SaveResult` 增加 `repeated_failure`、`IsRepeatedFailure()` 与 `ShouldNotify()`；`ConfigFacade` 按 `Preferences`/`PlaybackState`/`Library` 作用域独立跟踪连续失败段，连续失败仅在首项返回可提示结果，成功保存只重置对应作用域。保存失败不回滚内存状态或本次播放/队列操作，并由同步返回值及可选结果回调提供结构化结果；未新增 C# 持久化结果或通知框架。
- `MicaTune.AppCore.Tests` 扩展至 658 项检查（新增播放协调相关检查 393 项），确定性覆盖启动暂停恢复与位置钳制、偏好即时保存、异步切歌乱序/过期事件隔离、加载失败后播放重试保留位置、位置/定位节流精确边界、保存失败连续段与成功重置、失败后节流重试、移除/清空后的状态、失败保留内存状态，以及 `Dispose`/关停清理。
- Debug/Release 完整解决方案无警告构建通过；八套自动化测试在两种配置下全部通过（151 / 65 / 39 / 147 / 262 / 270 / 48 / 658）。产品与包版本保持 `0.1.0`，C# 应用仍为唯一运行链路，未建立 C#↔C++ 业务桥接。

---

## 19. 已知限制与技术债

### 19.1 功能限制

- 不解析歌手、专辑、年份、歌词、曲目编号。
- 标题来自文件名，不来自标签。
- 不读取同目录 `cover.jpg/folder.jpg`。
- 已启用应用级封面缓存，移除/清空/失联清理会删除对应缓存；尚未实现与当前曲库无关的全目录孤儿扫描或源文件修改时间失效。
- 封面缓存保存原始缩略图字节且文件名无扩展名，不保证所有系统缩略图提供程序返回相同图片格式。
- 不保证所有 FLAC/M4A 文件的内嵌封面都能被系统缩略图提供程序识别。
- 非当前且未打开过的曲目时长显示 `--:--`。
- 不支持无间隙播放、淡入淡出、交叉淡化、均衡器、播放速度。
- 当前硬性白名单之外不支持 CUE、APE、DSF、WMA、Ogg、Opus 等格式；不探测本机额外安装的编解码器，也不随设备能力动态放行。
- 不支持歌词页、专辑页、艺术家页。
- 不支持手动拖拽重排队列。
- 不支持托盘、关闭到托盘、全局快捷键。
- 安装器只注册 Open With 与 Capabilities，不强制覆盖 Windows 默认应用；用户需在 Windows“默认应用”设置中自行选择。
- 单实例激活当前只处理受支持音频文件路径，不处理一次传入多个文件或其他系统激活类型。
- 没有代码签名和自动更新。
- 水印当前为固定 `testing` 文本和固定参数，尚未提供配置入口或开关。
- “主题色”的 36 个预设色是 Windows build 26300 设置页的静态快照，不会随未来 Windows 版本新增预设自动扩展；手动覆盖只作用于 MicaTune，不修改 Windows 系统强调色。
- “透明效果”开关只控制 MicaTune 自身 Mica/纯色背景，不能绕过 Windows 系统“透明效果”关闭状态。
- Windows 10 上的 Mica 实际回退材质和外观页开关语义尚未正式记录；一般环境目前没有观察到运行问题，当前接受渐进增强行为，仅在出现具体 issue 时调整。
- 音量滚轮步长已持久化到 `autoexec.cfg` 的 `volume_wheel_step_percent` 并预留 ViewModel 接口，但当前尚无设置 UI，需要手动编辑配置或等待后续设置页。

### 19.2 播放边界

- 冷门或不完整文件可能触发 `MediaFailed`，当前不会自动跳到下一首。
- `MediaFailed` 后不会主动清空 Source。
- 系统媒体控制的播放/暂停由 `MediaPlayer` 默认处理，上一首/下一首由自定义命令管理器处理，尚未覆盖全部 SMTC 命令行为。
- 系统媒体封面未单独上传，只设置标题、艺术家和“专辑=格式”。

### 19.3 数据结构边界

- `library.cfg` 使用 `version 2`；`playback-states.cfg` 与 `autoexec.cfg` 使用 `version 1`。Beta 阶段进入稳定化，不再主动调整当前 schema 或数据职责；`0.1.0` 正式版发布后，正式版建立的约定成为后续兼容基线。
- 旧结构化 JSON 与 `library.cfg v1` 保持原样但不读取、不迁移；当前 CFG 缺失时创建默认当前版本文件。
- CFG 映射会拒绝不支持版本、错误参数数量、超范围或非十进制 `ulong`、重复 Root/Track ID、孤立 Track、非连续 position、空必填字段和非法标量；损坏 CFG 不被主动覆盖。
- 特殊添加顺序下可能因 Root 不同出现重复曲目。
- `LibraryService.SaveState()` 现通过 CFG 事务写入并捕获/记录异常；写入失败不留下半写入文件，但当前没有用户可见的保存失败 InfoBar。
- Root ID 与 Track ID 使用两个独立的 `ulong` 命名空间，新增时分配最小空闲值；删除或清空后 ID 可被后续新增复用。
- 不兼容旧版根目录布局；根目录残留的旧文件不会被读取、迁移或删除。
- 封面缓存文件与十进制 Track ID 绑定；移除、清空和失联清理会删除缓存，但在同一路径直接替换内嵌封面或替换源文件后，现有机制仍不会自动失效旧缓存。

### 19.4 封面边界

- 启动阶段不调用 Windows 音乐缩略图提供程序；新导入或用户主动选择时缓存未命中才依赖 Shell。
- 已持久化 `cache/covers/<TrackID>` 原始缩略图字节，跨重启复用。
- 启动时未缓存的曲目保持回退图标，直到用户主动选择/切歌或重新导入触发按需 Shell 提取。
- 以 384 像素宽解码并保存在内存。
- 大音乐库会同时长期持有全部成功读取的封面 `BitmapImage`，内存占用随曲库增长。
- 当前没有列表虚拟化感知的“仅可见项读取”策略。
- 移除、清空和失联清理会删除对应缓存；仍不做全目录孤儿扫描或源文件修改时间失效。

### 19.5 代码结构边界

- 所有页面、正在播放页、底部播放栏和水印已拆为独立控件；`MainWindow.xaml.cs` 仍集中承担选择器、拖放、响应式布局、主题/透明/强调色应用、页面导航和转场等窗口级编排。
- 当前运行链路仍由纯 C# `MicaTune.Engine` 承担播放队列与状态机，Windows `MediaPlayer` 仅通过 `IPlaybackBackend` 适配器接入；纯 C++20 `MicaTune.Engine.Core`、`MicaTune.Runtime` 与 `MicaTune.AppCore` 已完成独立静态库和自动化测试，其中 AppCore 已覆盖三套 CFG、按作用域去重的保存失败、曲库生命周期/扫描及偏好/播放协调，但尚未接入 App。`MicaTune.MediaPlayer.Probe` 仅作为独立验证工程，不进入运行链路。
- 当前仅 `MicaTune.Config.Core` 以 C++20 命名模块 `micatune.config` 导出；`MicaTune.Runtime`、`MicaTune.Engine.Core` 与 `MicaTune.AppCore` 仍为头文件/源文件静态库，已按 D-028 列入后续模块化收口。
- ViewModel 不使用 `INotifyPropertyChanged`，UI 通过集中事件手动同步。
- 当前有八套自动化测试：六套 C++20 原生测试、一套 `MicaTune.App.Config.Tests` 托管配置测试和一套 `MicaTune.Engine.Tests` 播放引擎假后端测试；另有 `MicaTune.WinUI.Validation` 与 `MicaTune.MediaPlayer.Probe` 两个独立 C++/WinRT 验证工程；UI、真实媒体播放链路和真实窗口交互仍主要依赖手动验证、UI Automation 与独立探针。
- 初始焦点曾出现落在 NavigationView 折叠按钮并显示焦点框的问题；当前保留 `InitialFocusSink` 及延迟聚焦逻辑，但该方案依赖 WinUI 内部焦点时序，换控件版本后应重新验证。
- `LibraryChanged` 和 `StateChanged` 可能在同一操作中触发多次 UI 更新；当前曲库规模下可接受。
- 当前 .NET 11 + Windows App SDK 2.7.2 的 unpackaged `Publish` 会遗漏项目生成的 `*.xbf` 与 `MicaTune.pri`；必须保留 `CopyWinUIResourcesToPublish` 目标按相对目录补齐，并在发布后重新验证页面/资源 XBF 与启动。
- `MicaTune.WinUI.Validation` 仅验证 C++/WinRT WinUI 3 工具链与最小运行链路，尚未承载正式页面、导航、Mica 或业务状态；`MicaTune.MediaPlayer.Probe` 仅验证 `MediaPlayer`/SMTC 与 `IPlaybackBackend` 契约，不承载产品业务；`PlayerViewModel` 已完成职责拆分，后续迁移范围和优先级由独立里程碑确定。

### 19.6 发布边界

- 只发布 x64。
- 非 MSIX 应用，不具备包身份。
- 普通框架依赖构建需要本机 .NET 11 Runtime；自包含便携包已内置 .NET 11 Runtime 和 Windows App SDK Runtime。虽然不使用 WebView，Windows App SDK 仍会携带传递产物 WebView2Loader.dll。
- 便携发布脚本已把 `MicaTune.Config.Native.dll` 与 `MicaTune.Storage.Native.dll` 加入必需路径，App 构建/发布目标会复制两个 DLL；最新已发布分发包为 `0.1.0` 正式版便携 ZIP 与 Inno Setup 安装器，历史 alpha.12 验证见 18.28。

---

## 20. 设计决策记录

### D-001：纯 WinUI 3，而不是 WebView 混合前端

结论：

- 当前版本完全移除 Web 前端和消息桥。
- 使用原生 WinUI 控件和 C#。

原因：

- 更符合 Windows 11 原生观感。
- 直接使用 Mica、主题、强调色、键盘和无障碍体系。
- 减少 WebView 状态同步、虚拟域名和浏览器生命周期复杂度。
- 可直接使用原生 `MediaPlayer` 和 SMTC。

### D-002：使用 MediaPlayer 作为唯一播放引擎

结论：

- 不使用 HTMLAudioElement。
- 不使用 NAudio 等第三方播放库。

原因：

- 与 Windows 11 系统媒体体验一致。
- 无需额外依赖。
- 支持常见本地格式和系统媒体控件。

### D-003：音乐库用目录引用，不复制文件

原因：

- 避免占用双倍磁盘。
- 文件移动后允许启动时自动清理。
- 用户能预期“移除/清空”不会删除原文件。

### D-004：封面使用应用级磁盘缓存

结论：

- `v0.1.0-alpha.2` 及更早版本曾采用“不缓存封面、只在会话内存保留”的规则。
- `v0.1.0-alpha.3` 起在 `cache/covers/` 持久化封面，文件名为曲目 TrackID，保存系统缩略图原始字节，不二次转码。
- 读取并发上限、`_coverLoads` 去重、触发时机和缓存未命中时的系统缩略图流程保持不变。
- 移除歌曲、清空音乐库和启动失联清理会删除对应缓存；全目录孤儿扫描和源文件修改时间失效暂缓到后续工作。

原因：

- `0.1.0-alpha.3` 的产品决策要求通过持久化封面减少重复系统缩略图请求并加快后续初始化。
- 以 TrackID 直接索引、保存原始字节可以避免引入额外图像编码依赖或改变现有封面读取流程。

### D-005：封面通过系统音乐缩略图读取

原因：

- 无需引入尚未采用的 TagLibSharp 包。
- 与 Windows Shell 的音乐封面解析保持一致。
- 用 `ThumbnailType.Image` 区分真实图片与通用图标。

### D-006：普通控制图标使用官方 SymbolIcon

结论：

- 上一首、下一首、随机、循环、播放全部和列表播放使用 `SymbolIcon`。
- 播放/暂停圆按钮使用 `FontIcon` 的实心内置字形。
- 四档音量/静音图标使用 `FontIcon` 的 Windows 内置矢量字形直接切换，详见 D-026。

原因：

- 与 Windows 11 原生 Fluent 字形一致。
- 字形尺寸和光学校准由系统处理。
- 手写路径图标被部分测试用户评价为简陋且存在裁切风险。

> 音量和播放/暂停是明确例外；其余普通控制图标继续遵循本决策。

### D-007：搜索框保持标准 AutoSuggestBox

结论：

- 当前搜索框是 WinUI 默认 `AutoSuggestBox`。

原因：

- 曾实现自定义胶囊、浅填充、自绘强调线和 Windows 设置式底边强调线。
- 多次视觉迭代后，最终选择回退到自定义之前的版本。
- 因此当前设计规范恢复为默认 `AutoSuggestBox`。

### D-008：外观设置迁入“设置 → 外观”并使用显式选项

原因：

- 原侧栏单按钮循环无法同时容纳透明效果和手动主题色。
- “选择模式”下拉框明确列出“跟随系统 / 深色 / 浅色”，并持久化跨启动一致。
- “设置”作为主层级选项卡，外观和关于作为其子页，层级结构更接近 Windows 设置。

### D-009：重启后暂停而不是自动续播

原因：

- 避免启动即发声。
- 对桌面应用更可预期。

### D-010：非打包、自包含 Windows App SDK

原因：

- 开发调试简单。
- 不受 MSIX 打包路径和文件访问能力限制。
- Windows App SDK 运行时可随目录部署。

### D-011：源代码的原创部分采用 Apache-2.0，第三方组件保持独立许可

结论：

- MicaTune 源代码的原创部分采用 `Apache-2.0`。
- Windows App SDK、WinUI、Windows ML Runtime、WebView2 等继续适用各自许可证。
- 发布包不能整体声称“仅受 Apache-2.0 约束”。

原因：

- Microsoft Windows App SDK NuGet 二进制带有微软自身的可分发代码条款。
- Apache-2.0 不要求把微软二进制重新许可为 Apache-2.0，兼容性明显优于 GPL-2.0-only。
- 项目需要清晰区分原创代码许可证与第三方组件许可证。

### D-012：设置作为主层级，外观与关于作为其子页

结论：

- 侧栏底部只保留“设置”入口。
- 模式、透明效果、主题色、关于、GitHub 外链和开放源代码许可统一从“设置”及其子页进入。
- 主选项卡使用纵向上滑；设置 → 外观/关于、关于 → 许可使用向左滑入；返回使用向右滑入。

原因：

- 原单按钮“外观”循环无法承载透明效果和手动主题色。
- 层级更接近 Windows 设置，退出路径也明确。
- 主页面与子页面使用不同滑动方向，能表达层级关系。

### D-013：外观设置显式化并允许手动接管强调色

结论：

- “选择模式”直接列出“跟随系统 / 深色 / 浅色”。
- “透明效果”由 Windows `AdvancedEffectsEnabled` 门控，控制 MicaTune 的 Mica 与纯色背景切换。
- “主题色”提供系统跟随和 36 个 Windows 11 预设颜色，选择后覆盖 MicaTune 进程内强调色画刷。
- 右下角 `StatusInfoBar` 固定使用不透明主题背景，不使用 WinUI 默认半透明 Informational 画刷。

原因：

- 要求与 Windows 原生应用外观体系保持一致。
- 手动主题色必须同时影响按钮、导航指示、开关和滑块，原地更新活跃主题画刷最直接。
- 提示框位于内容之上，半透明背景会与页面文字和颜色叠加，降低可读性。

### D-014：以 Windows 设置实测曲线作为强制动效基线（已由 D-024 取代）

> 本决策记录 `v0.1.0-alpha.2` 的自定义 Storyboard 方案，当前实现已改用 D-024 的 WinUI 内建过渡；下文仅作为历史依据保留。

结论：

- 纵向主页面：`140 DIP / 350ms`；横向子页：`160 DIP / 400ms`；许可右栏：`20 DIP / 350ms`。
- 统一使用 `ExponentialEase/EaseOut`、`Exponent=10`。
- 进入内容保持全不透明、无固定起始延迟，切出页面立即停止 Storyboard 并卸载。

原因：

- 2026-12-24 对本机 Windows 11 build 26300 设置页逐帧采样拟合得到该曲线。
- 旧 `40 DIP`、`280/220ms`、`180ms` 淡入、`CubicEase` 与 `100ms` 延迟会导致节奏偏慢或重复进入跳动。
- 详细规则见 7.13 页面与许可内容转场，任何调整必须重新采样验证。

### D-015：应用数据目录分离为 `cache` 与 `userdata`

结论：

- `cache/` 固定存放日志、播放状态缓存与封面缓存。
- `userdata/config/` 固定存放用户偏好 `autoexec.cfg`。
- `userdata/playlists/` 固定存放音乐库及未来歌单数据，当前为 `library.cfg`。
- 原 `playback-state.json` 先拆分为缓存播放状态与用户偏好；D-022 后当前持久化文件为 `cache/playback-states.cfg`、`userdata/config/autoexec.cfg` 与 `userdata/playlists/library.cfg`。Alpha 阶段旧 JSON 保持原样但不读取、不迁移。
- 首次启动自动创建目录和默认文件，缺失时静默重建；`0.1.0-alpha.4` 起不再兼容旧版根目录布局。

原因：

- 缓存可以被清理或重建，而用户偏好和音乐库属于需要保留的用户数据，两者生命周期不同。
- 每个文件职责固定，避免缓存与用户设置相互污染，也为后续 `config` 和 `playlists` 扩展留出边界。

### D-016：音量滚轮步长先落盘并预留接口，设置 UI 延后

结论：

- 用户偏好增加音量滚轮步长；当前在 `autoexec.cfg` 中对应 `volume_wheel_step_percent`，默认 `2`，表示每次滚轮档位调整的音量百分比。
- `PlayerViewModel` 提供 `VolumeWheelStepPercent` 属性和 `SetVolumeWheelStepPercent(double)` 门面；`PlaybackCoordinator` 负责规范化并立即持久化。
- 当前不新增设置 UI；后续设置页直接调用现有接口即可，不需要改动滚轮事件或配置文件结构。
- 技术范围暂定 `0`～`100`，其中 `0` 表示禁用滚轮调节；最终 UI 范围可在接入设置页时再收窄。

原因：

- 尚未确定设置 UI 的布局和输入形式，先固定数据契约和业务入口可避免后续返工。
- 配置属于用户偏好，应放入 `userdata/config/autoexec.cfg`，与缓存播放状态分离。

### D-017：启动阶段只读封面缓存，Shell 回退按需触发

结论：

- 音乐库启动恢复时，`QueueCoverLoads`、初始 `SelectTrackAsync` 和 `MediaOpened` 均以 `allowShellFallback=false` 执行，只读取 `cache/covers/`。
- 新导入曲目，以及用户主动选择/切歌/执行上一首下一首时，缓存未命中仍按原流程调用 Windows Shell 缩略图提供程序并写入缓存。
- 原有 3 路并发、`_coverLoads` 去重、384 像素解码和 `ThumbnailType.Image` 判断保持不变。

原因：

- 有曲库实测表明，主窗口出现后为无缓存曲目批量调用 `GetThumbnailAsync` 会使 Windows 桌面所有图标闪烁一次；只跳过 Shell 缩略图即可消除。
- 无缓存曲目多数没有可用封面，启动阶段无需每次重复请求 Shell；把 Shell 回退留在明确的导入或用户选择时机，可消除启动闪烁并保留封面功能。

### D-018：静音按钮仅切换图标，无按压视觉反馈

结论：

- `MuteButton` 使用专用 `VolumeIconButtonStyle`，模板只保留 `ContentPresenter`，不定义视觉状态、背景过渡、按压缩放或位移动画。
- 单击只切换 `VolumeSymbolIcon` 的 Windows 内置音量字形，不改变背景、边框、前景、高光、明暗、缩放或其他界面元素；四档映射见 D-026。
- 滚轮音量调节仍通过 `MuteButton.PointerWheelChanged` 和 `VolumeSlider.PointerWheelChanged` 工作。

原因：

- 静音点击只改变字形，可避免任何按钮按下缩放或背景/画面变化。
- 自定义无状态模板可确保按钮视觉只由字形切换决定，同时保留按钮的点击、滚轮和自动化行为。

> 按钮没有按下缩放或背景反馈；图标从两档扩展为四档时仍保持直接字形切换，不使用动画或缩放。

### D-019：0.1.0-alpha.4 移除旧版根目录迁移兼容

结论：

- 删除 `AppDataMigration` 服务及其在 `App.OnLaunched` 中的调用。
- 运行时只读写 `cache/` 与 `userdata/` 新结构，不读取、迁移或删除根目录残留的 `library.json`、`playback-state.json`、`micatune.log`。
- 新结构文件缺失时继续由对应服务创建默认内容。

原因：

- alpha.3 已建立并发布结构化数据布局，迁移层只用于 alpha.2 的一次性升级，继续保留会增加无效分支和长期维护成本。
- alpha.4 以当前结构为唯一运行时格式；后续 alpha 规则进一步明确不提供 alpha 版本间自动迁移，旧文件保持原样但不参与读取。

### D-020：统一代码风格并按单一类型拆分模型

结论：

- 根目录 `.editorconfig` 作为 C# 和通用文本的格式与命名基线。
- 模型目录按一个文件一个主要类型组织；纯曲目数据、持久化模型和共享枚举不再与无关类型混放。
- 私有静态字段统一使用 `_camelCase`，常量与公开成员继续使用 PascalCase。
- 该整理不改变运行时行为、JSON 字段和用户界面。

原因：

- 统一规则可以让新增代码、页面拆分和后续重构保持一致的格式与命名。
- 单类型文件能明确职责边界，降低大型模型文件的阅读和合并成本。
- 将曲目、枚举和持久化数据保持为独立类型，为后续独立播放引擎及底层后端替换保留清晰边界。

### D-021：独立纯 C# 播放引擎与已确认的后续 C++20 重写方向

结论：

- `MicaTune.Engine.csproj` 独立承载队列、循环/随机、加载竞态和播放状态机，目标框架为 `net11.0`。
- App 通过 `IPlaybackBackend` 接入 Windows 后端；`PlaybackService` 是当前 `MediaPlayer`/SMTC 适配器。
- `PlaybackEngine` 不引用 WinUI、WinRT、App 服务、持久化或窗口类型。
- `PlayerViewModel` 已拆分为库集合、封面调度、外观状态和播放/持久化协调组件，并保留薄门面向 UI 投影状态与事件。
- 0.x 长期路线仍计划将 `MicaTune.Engine` 以 C++20 重写，但该计划不规定 alpha.14 后的下一步；当前纯 C# 实现是 `0.1.0` 阶段的可运行实现和边界验证载体，不是最终跨语言实现。
- 正式版后的第一阶段已新增纯 C++20 `MicaTune.Engine.Core`：以线程安全邮箱、不可变快照、注入执行器和抽象后端实现播放状态机，并通过 270 项假后端/多线程测试；在 Windows 后端与桥接完成前尚未替换 C# 运行链路。
- 0.x 高优先级路线要求最终完成全 C++20 收口，WinUI 3 最终也迁移到 C++/WinRT；具体收口版本由工程进度和验收条件决定，不预先绑定 `0.15.0` 等固定版本号。
- 在真正切换实现前，应先建立平台无关行为测试和清晰职责边界；不承诺把当前 C# 内部类型或调用形状原样保留为最终 ABI。

原因：

- 纯 C# 引擎可以独立测试并减少 UI 与播放状态机的耦合。
- 统一后端契约与状态机行为边界使后续 C++20 重写能够复用同一套业务语义和测试基线，不把 WinUI、WinRT 或当前后端类型扩散到上层。
- 先建立稳定接口和状态机，再逐步拆出其他 ViewModel 职责，可以控制重构风险。

### D-022：配置与本地数据持久化模块迁移到 C++20 命令式 CFG

结论：

- 后续将三类本地文本数据的持久化实现迁移到 C++20 原生模块，并把文件格式固定为 `.cfg`：
  - `userdata/config/autoexec.cfg`
  - `cache/playback-states.cfg`
  - `userdata/playlists/library.cfg`
- 模块采用双向、无副作用的纯内存设计：
  - `Parser`：UTF-8 字节 → 中性的 `ConfigDocument` 与语法诊断。
  - `Serializer`：中性的 `ConfigDocument` → 规范 UTF-8 字节与语法诊断。
- `Parser` 和 `Serializer` 都不读取或写入任何文件，不创建目录，不访问环境、注册表、日志、网络或 UI，不调用回调、进程或操作系统命令，也不执行配置、解释业务字段、应用默认值、校验业务范围、持久化或迁移数据。
- 播放器内存中的 `AppPreferences`、`AppPlaybackState`、`LibraryState` 及后续歌单模型是唯一运行时数据源；解析得到的命令列表和 `ConfigDocument` 只是一次持久化转换使用的临时 DTO，不能作为播放器、UI 或播放引擎的直接数据存储。
- 第一版不支持 `exec`、`alias`、变量、表达式、条件、循环、include 或其他脚本能力；也不允许 `play`、删除曲库等副作用命令。
- `cfg` 不得直接执行任何系统命令、进程、脚本、URL 或动态代码；解析器、序列化器和 C# 命令映射层都不提供通用执行入口。
- C++ 模块负责 UTF-8 词法/语法解析、引号、注释、参数切片、行列定位、规范序列化和错误码；不引用 WinUI、WinRT、`MediaPlayer` 或 App 服务。
- C++ `MicaTune.Storage.Native` 负责实际文件读取、临时文件、刷盘和原子替换；C# 保留领域语义与事务提交：命令识别、schema 版本校验、参数数量、默认值、范围与格式校验、枚举解释、重复键策略、损坏文件回退、路径边界、候选状态构造与 UI/内存状态提交。
- 保持现有三个数据文件的职责与路径层级；当前活跃运行时格式为 CFG，旧结构化 JSON 不再读取、迁移或写入，若仍存在则保持原样。

优先级与冻结边界：

- C++20 原生核心、C ABI、事务 Storage、C# 映射/事务层、三个服务、App 原生 DLL 输出、C++20 播放引擎核心、Runtime/AppCore 基础切片和当前八套自动化测试均已落地。
- `0.1.0-alpha.*` 阶段不保证跨版本兼容性；历史 alpha 的 schema、命令语义、默认值和迁移约定可以被直接推翻。`0.1.0-beta.1` 起功能与数据契约进入稳定化，不再主动进行不兼容调整。当前没有旧 JSON 或 `library.cfg v1` 迁移层。
- `0.1.0` 正式版发布时，正式构建确立的 CFG 语法、schema 版本、数据职责、事务语义、领域模型边界和身份规则成为后续版本的兼容基线；此后不兼容变化必须提供版本提升与迁移。
- Parser/Serializer 的纯内存无副作用边界、Storage 事务语义、禁止系统命令执行、数据文件职责和路径层级继续作为当前实现约束。
- 不冻结内部实现细节：C++ 容器与算法、Token/Command 的内部布局、模块内部组织、无外部契约变化的 C++20/23 升级，以及带版本且保持旧语义的 ABI 扩展均可演进。

模块职责与双向数据流：

- 加载链路：C# 调用 C++ `Storage.Native` 取得完整字节快照 → C++ `Config.Core.Parser` 生成中性 `ConfigDocument` 与语法诊断 → C# 按文件类型、版本和命令表校验业务语义 → 构造完整候选领域对象 → 全部成功后提交为当前内存状态。
- 保存链路：C# 从当前领域对象获取一致快照 → 映射成中性 `ConfigDocument` → 通过对应领域映射器做语义往返校验 → C++ `Config.Core.Serializer` 生成规范 UTF-8 字节 → C++ `Config.Core.Parser` 语法往返校验 → C# 调用 C++ `Storage.Native` 完成临时文件、刷盘与原子替换。
- `ConfigDocument` 只包含文件版本、有序语句、命令名、参数和必要的参数表示信息；不包含播放器领域对象，也不提供执行方法。
- C# 映射层是领域模型与 `ConfigDocument` 之间的唯一适配层；替换持久化格式或升级版本时，不改变播放引擎、UI 和领域模型的数据所有权。

原生模块划分与实现顺序：

- C++20 原生侧由三个独立职责的项目组成：
  - `MicaTune.Config.Core`：纯 C++20 的 Lexer、Parser、Serializer、源码位置、Token/Command 与诊断类型；不依赖文件系统、Win32、WinRT 或 App 服务。
  - `MicaTune.Config.Native`：极薄的 C ABI DLL，链接 `MicaTune.Config.Core`，向 C# 提供解析结果访问、诊断、文档构造与序列化接口。
  - `MicaTune.Storage.Native`：Windows 平台文件读写与事务模块，只负责完整字节快照读取、临时文件、刷盘和原子替换；不理解 Command 或业务语义。
- `MicaTune.Config.Native` 与 `MicaTune.Storage.Native` 通过稳定 C ABI 向当前 C# `0.1.0` 应用暴露能力；`0.2.0` 的 C++ AppCore 直接使用 `MicaTune.Config.Core`，Windows 平台适配器可复用 `MicaTune.Storage.Native` 的事务实现，最终前端迁移到 C++/WinRT。
- 原生基础已按以下顺序落地：
  1. 定义共享的 `SourceSpan`、`SourceLocation`、`Diagnostic`、`Token`、`Command` 和结果类型。
  2. 实现 Lexer：识别命令名、裸参数、双引号参数、注释、换行和语法错误。
  3. 实现 Parser：将每行转换为 `Command`，返回版本、命令列表与带行列位置的诊断。
  4. 实现 Serializer：将 `ConfigDocument`/`Command` 转换为规范 UTF-8 字节。
  5. 实现 `MicaTune.Storage.Native`：完整快照读取与原子写入事务。
  6. 接入 C# 映射层、事务协调、运行时切换与便携包分发。
- Lexer 与 Parser 尽量采用零拷贝切片：Token 和参数保存输入缓冲区中的字节偏移与长度，不逐层构造字符串。
- Parser 可以收集多个语法诊断，但为事务安全，只要存在任意语法错误，整个文档即视为无效，不应用任何命令。
- CFG 的反斜杠不是转义符，Lexer 必须按字面字符处理并保留；`"` 只负责参数边界。若未来确实需要内嵌双引号，必须通过新的 schema 版本定义，例如使用 `""`，不得改用会破坏 Windows 路径可读性的反斜杠转义。

版本定义：

- 每个 cfg 必须包含 `version <n>` 文件头；当前 `autoexec.cfg` 与 `playback-states.cfg` 为 `1`，`library.cfg` 为 `2`。
- `version` 是该文件类型的持久化 schema 版本，不是解析器内部版本、语法库版本或应用版本。
- C++ `Parser` 只识别并返回版本号，不判断兼容性、不选择迁移逻辑；C++ `Serializer` 按调用方提供的当前支持版本写出文件头。
- C# 根据“文件类型 + schema 版本”选择当前校验器；Alpha 阶段不提供旧版本迁移，不支持的版本必须使本次加载事务失败并回退默认状态，不能部分应用。
- 各文件类型可以独立演进版本，不为无关文件强制同步升级。

事务性规则：

- 加载事务：完整读取字节快照 → 完整解析 → 完整业务校验 → 构造候选领域对象；全部成功后才一次性提交内存状态。任何 I/O、语法、版本或业务错误都不得产生半加载状态。
- 保存事务：获取一致快照 → 完整序列化 → `Parser` 往返校验 → `Storage.Native` 写入目标目录内临时文件 → 刷新到磁盘 → 原子替换目标文件；任一步失败都保留原文件并清理临时文件，不能留下半写入 cfg。
- 当前以单个 cfg 文件为事务边界；跨多个 cfg 的全局原子提交需要额外日志、备份与恢复协议，不在未明确需求前默认承诺。
- 普通设置操作应先完成候选状态校验和安全保存，再提交到 UI/内存状态；播放状态缓存写入失败不得反向破坏正在进行的播放，只记录错误并保留后续重试机会。
- 现有损坏文件回退规则、启动暂停策略和各服务负责的数据范围不变。

文件读写实现规则：

- `MicaTune.Storage.Native` 只暴露类似 `ReadAllBytes(path)` 与 `WriteBytesAtomic(path, bytes)` 的接口；文件读写模块不解析文本、不修改命令、不做业务校验。
- 读取使用二进制模式一次性取得完整文件快照，再交给 C# 与 Parser；禁止把逐行流式读取与解析耦合。
- 写入必须先在内存中生成完整 cfg 字节，经 Parser 往返校验后，再写入目标文件同目录的唯一临时文件；不得使用 `ios::app`，也不得把 `Serializer` 逐行写入目标文件。
- 临时文件使用 `CREATE_NEW` 或等价排他创建方式，完整写入后循环处理短写，调用 `FlushFileBuffers` 刷盘并检查关闭结果，再使用 `ReplaceFileW` 或 `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` 等 Windows 原子替换能力提交；失败时删除临时文件并保留原文件。
- 不得使用 `std::endl` 作为规范行结束；需要构造规范内存文本时可使用 `std::string::reserve`、`append`、`std::to_chars` 或等价的无 locale 格式化方式，并显式写入 LF。
- 原型或实现中如使用 `std::ifstream`/`std::ofstream`，必须使用 `std::ios::binary` 和 `std::filesystem::path` 重载，并检查打开、写入、刷新和关闭状态；生产事务的原子替换与刷盘仍由 `MicaTune.Storage.Native` 的 Windows 平台层负责。
- 第一版采用单线程处理即可；但同一路径必须通过非递归锁或单槽串行队列保证同一时刻只有一个保存事务，不同文件不需要全局串行。
- 命令名只允许 ASCII 标识符；中文和其他 Unicode 内容必须作为带双引号的参数值持久化，例如 `playlist_name "歌单示例"`。规范文件名保持 ASCII，例如 `library.cfg`、`playlists.cfg`，不依赖本地代码页解释中文路径。

未来歌单身份与顺序规则（不属于 0.1.0 实施范围）：

- 现有 `userdata/playlists/library.cfg` 是曲库文件而不是歌单，保留固定文件名；曲目定义仍归 `library.cfg`，歌单只通过 `track_id` 引用曲目。
- 后续所有歌单统一保存在单个 `userdata/playlists/playlists.cfg` 中，不使用每歌单一个文件、UUID 文件名、歌单目录扫描或文件名与内部 ID 一致性检查。
- `playlist_id` 是 `playlists.cfg` 内唯一的 0-based `ulong`；新增时分配当前最小空闲值，删除且引用清理完成后可复用。它只用于身份区分，不表示显示顺序。
- `playlist_name` 可以重复，不作为主键；重命名歌单不改变 `playlist_id`。
- 歌单条目使用 `entry <playlist_id> <entry_id> <track_id> <position>`：`entry_id` 在所属歌单内为 0-based `ulong`，新增时分配最小空闲值，解除引用后可复用；`position` 为 0-based 连续显示/播放顺序 `0..N-1`，重排只改变 `position`，不改变 `entry_id`。
- 歌词使用 `lyric <playlist_id> <track_id> "<path>"`，不增加 `lyric_id`；它在具体歌单中通过 `track_id` 绑定歌曲，同一 `(playlist_id, track_id)` 仅保留一条歌词关联。路径相对于该曲目所属 LibraryRoot，并沿用 track 的路径越界校验。
- 同一首歌在不同歌单中可以使用不同歌词；同一歌单中重复出现同一 `track_id`，或同一曲目出现在不同歌单时，都按 `(playlist_id, track_id)` 取对应歌词。
- 歌单、歌单条目和歌词管理明确不属于 `0.1.0` 阶段的实施范围；`playlists.cfg` 仅作为后续设计方向，不会由当前应用创建，开始实施时再按当时需求调整并冻结约定。
- 歌单文件仍遵守 D-022 的版本头、规范写出、事务读写、禁止执行系统和领域模型权威规则；`playlist`、`entry`、`lyric` 的完整命令校验在实现歌单功能时补齐。

CFG 语法规范：

#### 编码与基本行规则

- UTF-8、无 BOM；读取兼容 LF 与 CRLF，写入统一使用 LF。
- 不接受裸 CR、NUL 和非 Tab 的 C0 控制字符。
- 文件可以包含空行和注释，但首个非空、非注释语句必须是 `version <schema 版本>`；具体版本由各文件类型独立决定。
- 每条有效语句独占一行；不支持分号分隔多个语句，也不支持续行。
- 行尾可以没有换行符，规范写出时最后一行也带 LF。
- 引号外的 `//` 开始行尾注释，即使它紧跟在参数后面；`#` 没有特殊含义，可直接表示颜色值。
- 命令名保留原始切片；C# 按 ASCII 大小写不敏感匹配，规范输出统一为小写。
- 双引号只作为参数边界，不提供反斜杠转义；引号内反斜杠按字面保留，因此 `"D:\"` 与 `"D:\Music\Library"` 均合法。
- 引号必须包住完整参数，`"abc"def` 和 `abc"def"` 都是语法错误。
- 引号内空格、Tab、单引号、分号、等号、方括号、`#` 和单个 `/` 按原样保留。
- `""` 是合法空参数而不是缺少参数；第一版不定义值中的内嵌双引号转义语法。
- 每条语句至少有一个参数；具体参数数量由 C# 命令表决定。
- `version` 是文件头保留字，匹配时不区分大小写，只能出现在文件头；其数值表示该文件类型的持久化 schema 版本。

#### 形式语法

```ebnf
document        = trivia*, header, { trivia | statement }, EOF ;

header          = hws*, "version", hws+, uint, hws*, [ comment ], line-end ;

statement       = hws*, command, hws+, argument,
                  { hws+, argument }, hws*, [ comment ], line-end ;

trivia          = hws*, [ comment ], line-end ;

line-end        = LF | CRLF | EOF ;
hws             = SP | HTAB ;

comment         = "//", { any-scalar-except-CR-LF } ;

command         = ASCII-letter, { ASCII-letter | ASCII-digit | "_" } ;

argument        = quoted-argument | bare-argument ;

quoted-argument = DQUOTE, { quoted-char }, DQUOTE ;
quoted-char     = Unicode scalar except DQUOTE, CR, LF, NUL,
                  or non-Tab C0 control ;

bare-argument   = bare-char, { bare-char } ;
bare-char       = Unicode scalar except SP, HTAB, CR, LF, DQUOTE,
                  non-Tab C0 control and the start of "//" ;

uint            = "0" | non-zero-digit, { ASCII-digit } ;
```

- 裸参数不能包含 `//`，因为引号外遇到 `//` 会进入注释；需要包含时使用双引号。
- `line-end` 中的 `EOF` 仅允许出现在文件末尾，用于兼容最后一行没有换行符的文件。

#### 参数与值类型

解析器只返回原始参数切片，不判断以下值类型；类型解释和规范化由 C# 映射层负责。

| 类型 | 输入规则 | 规范输出 |
|---|---|---|
| `bool` | `true` / `false`，大小写不敏感 | `true` / `false` |
| `number` | 可选正负号、十进制小数、可选指数；必须为有限值；小数点固定为 `.` | Invariant 最短往返格式 |
| `enum` | 使用命令表指定的值，大小写不敏感 | 名称原定大小写，如 `All`、`System` |
| `color` | 空参数，或现有规则接受的 6 位十六进制颜色 | `#RRGGBB` 或 `""` |
| `ulong` | 无符号 64 位十进制整数，范围 `0..18446744073709551615` | Invariant 十进制裸参数 |
| `string` | 裸参数或双引号参数 | 始终输出双引号形式；空值输出 `""` |

当前枚举值：

```text
repeat_mode: All | One | Off
theme_mode:  System | Light | Dark
```

`""` 由 C# 按字段解释：`current_track_id ""` 表示没有当前曲目，`accent_color ""` 表示跟随系统强调色；曲库路径等必填字符串为空时按业务规则判定无效。

#### 文件命令表

`userdata/config/autoexec.cfg`：

```text
repeat_mode <All|One|Off>
shuffle <bool>
volume <number>
muted <bool>
volume_wheel_step_percent <number>
theme_mode <System|Light|Dark>
transparency <bool>
accent_color <#RRGGBB|"">
```

以上都是标量设置命令，重复出现时由 C# 按最后一次生效。

`cache/playback-states.cfg`：

```text
current_track_id <ulong|"">
position_seconds <number>
```

该文件仍是缓存状态；损坏时继续按默认播放状态回退。

`userdata/playlists/library.cfg`：

```text
root <root-id> <absolute-path>
track <track-id> <root-id> <position> <relative-path> <title>
```

- `root-id` 与 `track-id` 为无符号 64 位十进制整数，处于两个独立命名空间。
- `position` 为连续的 0-based `int` 顺序 `0..N-1`。
- `root` 的第二个参数是绝对目录路径；`track` 的第四、五个参数分别是相对路径和标题。
- 路径和标题在规范输出中始终加双引号。
- 行顺序不承担业务顺序；`track` 的显示与队列顺序由 `position` 决定。
- Root/Track ID 唯一性、Root 引用、连续 position、路径越界、去重和完整性由 C# 映射与服务层负责。

完整示例：

`userdata/config/autoexec.cfg`：

```cfg
// MicaTune preferences
version 1
repeat_mode All
shuffle false
volume 0.8
muted false
volume_wheel_step_percent 2
theme_mode System
transparency true
accent_color #0078D4
```

`cache/playback-states.cfg`：

```cfg
version 1
current_track_id 42
position_seconds 42.75
```

`userdata/playlists/library.cfg`：

```cfg
version 2
root 0 "D:\Music\Library"
root 1 "\\server\music"
track 2 0 0 "Artist\Album\first.flac" "夜曲"
track 0 1 1 "Artist\Album\second.flac" "第二首"
```

#### 解析、序列化与业务错误边界

C++ 解析器只报告语法层问题：

- UTF-8 无效、BOM、NUL 或非法控制字符。
- 缺少、重复或位置错误的 `version` 文件头。
- 命令名不符合标识符语法。
- 缺少参数、引号没有闭合、引号嵌入裸参数或引号后直接拼接字符。
- 裸参数中出现 `//` 导致提前进入注释。

C++ 序列化器只报告文档结构和规范编码问题：

- 命令名或参数无法表示成合法 cfg token。
- 字符串包含双引号、CR、LF、NUL 或其他不允许的控制字符。
- 缺少版本号、语句结构无效或参数表示不完整。
- 不检查命令是否属于播放器业务、不判断业务值、不访问文件。

C# 映射层负责语义层问题：

- 未知命令、不支持的版本号、参数数量不符合命令表。
- 非法布尔值、数字、枚举、颜色、`ulong` ID 或 position。
- 数值越界、非连续 position、路径越界、重复 Root/Track ID、指向不存在 Root 的 Track。
- 根据文件类型和 `version` 选择当前校验器与支持版本；Alpha 阶段不支持旧版本迁移。
- 重复设置命令按最后一次生效；损坏文件的回退策略沿用现有规则。
- 未知命令默认忽略，但不触发任何业务或系统副作用。
- `exec`、`shell`、系统命令、进程启动、URL 或动态代码形式均不进入任何执行分发；未知命令不能触发操作系统能力。

#### 规范写出

`Serializer` 生成的 cfg 必须满足：

- 第一条语句固定为该文件类型当前支持的 schema 版本；`autoexec.cfg` 与 `playback-states.cfg` 为 `version 1`，`library.cfg` 为 `version 2`，命令名统一小写。
- 枚举使用规范大小写，布尔值使用小写，数字使用 Invariant 格式，颜色输出大写 `#RRGGBB`。
- 所有 `string` 类型统一加双引号，空值输出 `""`。
- `autoexec.cfg` 按命令表固定顺序输出；`playback-states.cfg` 按两个字段的固定顺序输出。
- `library.cfg` 先输出全部 `root`，再按 `position` 升序输出全部 `track`；Root ID、Track ID 与 position 使用 Invariant 十进制裸参数。
- 不使用缩进、行尾空格或多语句行；使用 LF 结尾，不写 BOM。

`Serializer` 只返回内存字节，不写入文件；C# 事务协调层调用 `Storage.Native` 完成临时文件、刷盘与原子替换。当前功能不变，`autoexec.cfg` 仍由程序重写。语法支持用户手工写注释，但程序重新保存时不会保留用户注释或原始行顺序；如需长期保留注释，应另行设计用户脚本文件或注释保留重写，属于后续新功能。

实现边界与迁移：

- C++20 原生侧由 `MicaTune.Config.Core` 静态库、`MicaTune.Config.Native` C ABI DLL 和 `MicaTune.Storage.Native` C ABI DLL 组成；`Parser`/`Serializer` 在 `Config.Native` 内封装，`Storage.Native` 独立负责文件事务，C++ 异常不得跨越边界。
- `Parser` 只提供内存输入接口，例如“字节指针 + 长度 → 只读 `ConfigDocument`”，不提供 `parse_file`、写入、执行或回调接口。
- `Serializer` 只提供内存输入输出接口，例如“`ConfigDocument` → UTF-8 字节缓冲区”，不提供 `write_file`、执行或回调接口；结果由原生侧持有并由 C# 复制后显式释放。
- `Storage.Native` 只提供整体字节块接口，例如 `ReadAllBytes` 与 `WriteBytesAtomic`，不解析 cfg、不理解 `Command`、不执行业务语义或系统命令。
- 加载链路固定为：C# 调用 `Storage.Native` 读取 → C++ `Parser` → C# 命令映射与业务校验 → 候选领域对象 → 一次性提交当前状态。
- 保存链路固定为：C# 领域快照 → `ConfigDocument` → C++ `Serializer` → C++ `Parser` 往返校验 → C# 调用 `Storage.Native` 完成临时文件刷盘与原子替换。
- 当前加载规则：当前 CFG 存在时按事务读取；不存在时直接创建当前版本默认 CFG。旧结构化 JSON 与旧 `library.cfg` 保持原样且不参与读取。
- `0.1.0-alpha.*` 阶段允许直接升级文件 schema 并移除旧解析分支；`0.1.0-beta.*` 阶段不再主动升级现有 schema，必要的缺陷修复必须保留既有有效数据并补回归测试。
- `0.1.0` 正式版发布后，后续不兼容变化必须针对正式版建立版本提升与迁移验收。
- 回归覆盖语法错误、Unicode、引号、路径反斜杠、重复命令、版本不兼容、短写/刷盘/替换失败、事务回滚、往返一致性、`ulong` 边界、ID 复用、position 连续性、封面缓存清理和歌单重复名称。
- 便携发布必须显式携带或静态链接原生运行库依赖，打包脚本校验新原生 DLL，并确认解压后可以启动；不得要求用户另行安装未声明的 VC++ Runtime。

原因：

- 命令式 cfg 语法符合 MicaTune 对配置可读性和手工编辑的长期定位，同时不引入脚本执行面的复杂度与风险。
- 将 `Parser`/`Serializer` 与文件读写模块迁移到 C++20 可作为后续原生播放后端的工程铺垫，同时保持 WinUI 3/C# 前端与领域模型职责不变。
- 将 `Config.Core` 严格限制为纯内存、无副作用的双向转换组件，并把文件事务拆到独立的 `Storage.Native`，可以避免转换模块演变成隐藏的执行器、文件服务或业务依赖层，降低误用和后续替换成本。
- 领域模型保持权威，可避免 commands 列表或文件结构反向约束播放器状态、UI 与后续歌单模型。
- 每个文件类型独立 schema 版本、事务读写和可复用的 0-based `ulong` 身份规则，为格式演进、重复名称和可靠恢复提供明确边界。
- 先固定语法、命令边界、版本与事务边界，再在 Alpha 阶段按实际产品需求演进 schema；`0.1.0` 正式版发布后再冻结兼容基线。

### D-023：C++ 使用静态运行库并优先标准库

结论：

- 所有自编 C++ 项目统一使用 MSVC 静态 C/C++ 运行库：Debug 使用 `/MTd`（`MultiThreadedDebug`），Release 使用 `/MT`（`MultiThreaded`）。
- 领域模型、播放状态机、配置/存储逻辑和 AppCore 优先使用 C++20 标准库实现；只有 WinUI、媒体、文件系统或系统集成确实需要时，才使用 Win32、WinRT、C++/WinRT、Windows App SDK 等官方接口。
- 尽量不引入第三方库。确需引入时，优先选择允许以 `/MT` 构建的源码或静态库；若只能使用预编译二进制，必须将其隔离在明确适配层，记录运行库与许可证，并避免跨 ABI 传递由 CRT 管理的对象。
- Windows App SDK、WinUI、Windows 系统 DLL 是不可重编的平台依赖，按其默认方式分发；未来 FFmpeg 等可由项目构建的依赖尽可能以 `/MT` 编译。不可重编的平台组件不改变自编 C++ 代码必须使用 `/MT` 的要求。

原因：

- 消除用户另行安装 VC++ Runtime 的部署前提，降低便携分发缺失 DLL 的风险。
- 减少第三方依赖面、许可证与升级维护成本，保持 0.x 全 C++20 模块边界清晰。
- 统一 Debug/Release 运行库配置，避免测试程序与生产模块混用 `/MD` 和 `/MT`。

### D-024：页面与许可内容使用 WinUI 内建 `ContentThemeTransition`

结论：

- `MainWindow` 的 `PageHost` 使用 `ContentControl`，页面对象由代码创建并持有；不再通过 XAML 中六个同级页面和 `PageHost.Children` 手动切换。
- 页面切换使用 `ContentThemeTransition`，保留方向对应的起始偏移（主页面 `+140` 垂直、进入子页 `+160` 水平、返回 `-160` 水平）。
- 许可文档切换使用独立的 `ContentControl`、`LicenseDocumentView` 和 `ContentThemeTransition.VerticalOffset = +20`；初次进入许可页不播放该内容动画。
- 页面和许可文档切换都不再使用自定义 `Storyboard`、`DoubleAnimation`、`ExponentialEase` 或 `TranslateTransform`。
- 时长、缓动、透明度和速度由 WinUI 内部决定；当前公开 API 不提供这些参数的调节入口。应用只控制偏移方向与是否启用。
- 系统关闭动画时通过 `UISettings.AnimationsEnabled` 使用空 `TransitionCollection`，直接显示目标内容。
- `Frame + NavigationThemeTransition + SlideNavigationTransitionInfo/DrillInNavigationTransitionInfo` 作为未来可选的方案 B 保留，不在当前实现中。

原因：

- 使用平台内建过渡可以删除大量 Storyboard 生命周期、HoldEnd 清理和 Transform 复位代码，降低重复进入时残留状态的风险。
- 当前目标优先采用标准 WinUI 动效行为，不再要求逐帧复刻旧 Windows 设置采样曲线。
- 方案 A 不满足时再评估 Frame 导航，但不应为了未来方案 B 在当前代码中同时维护两套页面宿主逻辑。

### D-025：`0.1.0-beta.1` 起冻结功能与架构迁移

结论：

- `0.1.0-beta.1` 是 Beta 起始快照，功能集与 `0.1.0-alpha.15` 相同；Beta 阶段不再新增用户可见功能。
- 安装与系统集成能力（文件关联 `Open With`、命令行 `%1` 文件打开、单实例激活、`Capabilities` 注册和 Windows 默认应用设置入口）作为分发所需的受控补充，不改变 CFG schema、默认值、播放规则或数据职责。
- Beta 迭代只处理崩溃、数据损坏、持久化错误、播放/队列缺陷、交互异常、兼容性、稳定性和性能问题。
- `0.1.0` Beta 阶段冻结 C++20 播放引擎、C++ AppCore 与 C++/WinRT UI 迁移；这些长期工作推迟到 `0.1.0` 正式稳定之后再评估排期。
- 允许不改变外部行为的低风险代码优化和测试补充；不启动会引入第二套权威实现或改变数据契约的大型重构。
- CFG schema、默认值、数据职责和既有外部行为从 Beta 阶段起原则上保持稳定；仅限于阻塞性缺陷的受控修复，并需补充回归测试和文档说明。
- Beta 快照不提前宣称 `0.1.0` 正式版的最终兼容承诺；正式兼容基线仍由 `0.1.0` 稳定版确立。

原因：

- 先把 0.1.0 的功能集稳定下来，可以集中发现和修复真实缺陷，避免架构迁移与新功能同时扩大回归面。
- 当前 C# 过渡架构与 C++20 长期目标之间的边界已记录；Beta 阶段不再承担迁移风险。
- 先发布起始快照，再通过 `beta.2`、`beta.3` 等迭代收敛问题，比在 Alpha 中持续混合功能、动画和架构变化更容易验证。

### D-026：四档音量图标使用 Windows 内置矢量字形直接切换

结论：

- `MuteButton` 内容使用单个 `FontIcon`，字体来自 `SymbolThemeFontFamily`，即 Segoe Fluent Icons 与 Segoe MDL2 Assets 回退链。
- 四档字形固定为 `U+E74F` 静音、`U+E993` 一档、`U+E994` 二档、`U+E995` 三档；非静音档位以 `1/3`、`2/3` 为界。
- 音量变化只替换 `Glyph`，不播放动画，不增加高光、变暗、缩放、位移或透明度变化，也不使用自绘路径。
- 该图标仅反映 `MediaPlayer.Volume`，不调用 Core Audio，也不修改 Windows 系统主音量。

原因：

- `SymbolIcon` 只有静态 `Volume`/`Mute`，不能满足四档音量反馈；所选四个码位在 Windows 10 与 Windows 11 的 Segoe 图标字体中均存在。
- 多次自绘矢量和动画尝试未达到预期视觉效果，并在人工验收中仍不稳定；直接使用 Windows 内置矢量字形更稳定，也避免设备相关字形或动画状态问题。
- 直接切换不引入额外动效、颜色、缩放或布局状态，符合当前按钮无按压视觉反馈的约束。

### D-027：`0.2.0` 按 AppCore、前端、媒体后端、干净退出的顺序完成原生化

结论：

- `0.2.0` 的退出目标是交付纯 C++ 产品链路，不包含 C# 产品实现，不粘贴、不加载、不依赖 .NET Runtime。
- 实施顺序为：C++20 AppCore → C++/WinRT 前端 → Windows `MediaPlayer`/SMTC 媒体后端 → 一次性切换并删除 C#/.NET；FFmpeg 留到后续版本实现第二个媒体后端。
- `v0.2.0-alpha.1` 的范围固定为第一个 AppCore 基础纵切片：通用 Runtime、类型边界、三套 CFG 的领域映射与事务结果、对应测试和黄金兼容样例。该里程碑已作为 source-only 标签固定，不包含后续曲库生命周期、播放协调或前端切片。
- 过渡期不在 C# 前端与新 C++ AppCore 之间建立临时业务桥接；现有 C# `0.1.0` 应用继续作为可运行基线，新架构通过假播放后端和前端测试独立验证。
- 媒体后端最后实现，但在 AppCore 早期用最小 C++/WinRT 契约探针验证接口可表达真实媒体语义；探针不接入应用。该探针已落地为 `tests/MicaTune.MediaPlayer.Probe`，实测现有 `IPlaybackBackend` 无需修改，详见 18.51。
- source-only 工程里程碑不改变产品运行版本；只有准备可运行的 0.2 alpha 产物时才同步版本，当前 `MicaTune.App` 和现有运行代码仍报告 `0.1.0`。

原因：

- AppCore 先沉淀曲库、配置、偏好、状态、缓存、错误和线程边界，后续功能与 FFmpeg 接入都能建立在稳定模型上，减少对媒体实现的反向依赖。
- 前端先用假后端完成，可在不引入媒体线程复杂度的前提下验证页面、导航、主题和 UI Automation。
- 一次性干净切换避免临时 C ABI、反向托管回调和双状态源，符合“每个领域只有一套权威实现”的约束。
- 先完成无 .NET 的原生产品链路再引入 FFmpeg，可以把“移除运行时”和“替换解码/播放后端”两类风险分开验收。

### D-028：可复用 C++ 库边界统一采用 C++20 命名模块

结论：

- “模块优先”是长期基本路线，不是可选的代码风格偏好：凡构成可复用 C++ 库或领域接口且适合模块化的内容，一律采用 C++20 命名模块。
- 现有 `MicaTune.Config.Core` 已使用 `micatune.config` 模块。`MicaTune.Runtime`、`MicaTune.Engine.Core` 和 `MicaTune.AppCore` 的可复用公共边界按 `micatune.runtime`、`micatune.playback`、`micatune.appcore` 的命名模块迁移；后续封面调度、`ICoverProvider`、AppCore 总门面和其他新的可复用 C++ 业务切片直接以模块接口/分区实现，不再先建立并长期维护公开头文件。
- 使用模块分区按领域组织接口，避免单个巨型模块接口单元；只 `export` 公共 API，内部实现和 `detail` 不导出。模块编译进现有静态库，不拆成 C++ 模块 DLL。
- 模块化后公共接口以模块接口为唯一权威声明，不保留重复的公开头文件。普通头文件只保留给 C ABI、外部 SDK/WinRT/FFmpeg 适配器、可执行入口、测试驱动、生成代码和第三方头文件。
- `MicaTune.Config.Native.h`、`MicaTune.Storage.Native.h` 及原生 DLL 的 C ABI 导出保持普通头文件与 C ABI，不因 C++20 模块改变二进制契约。
- 初期继续使用标准库头文件，不引入 `import std;`；WinRT、WinUI、Windows SDK、FFmpeg 等外部头继续使用 `#include`，必要时置于 `module;` 全局模块片段中。自编适配器可 `import` 自编模块。
- 模块化沿用现有工程配置：MSVC `v145`、C++20、`/utf-8`、`/W4 /WX`、Debug `/MTd`、Release `/MT`。每次模块化变更都验证干净的 Debug/Release 构建、增量构建、八套自动化测试和直接消费者的 `import` 编译；后续 C++/WinRT 工程也纳入模块消费验证。

原因：

- 命名模块能明确表达公开依赖与所有权边界，减少文本包含造成的隐式耦合、宏泄漏和公开/内部接口混杂，适合长期维护 Runtime、Engine.Core 与 AppCore 这类平台无关领域库。
- `Config.Core` 已经验证 MSVC `v145` 与现有 MSBuild 静态库流程可以消费 C++20 模块；将同一规则扩展到其他可复用库边界，可避免每个子项目各自选择头文件或模块风格。
- 模块编译进静态库可以保持现有链接与 `/MT`/`/MTd` 分发方式，避免引入跨 DLL 的编译器模块 ABI、BMI 分发和额外运行时部署问题。
- 将 C ABI、外部 SDK 适配器和入口代码排除在模块化之外，可以稳定保留 P/Invoke 与 WinRT/FFmpeg 边界，避免把系统头文件的宏与工具链限制带入领域模块。
- 使用模块分区而不是单一巨型接口，可在明确边界的同时控制增量构建成本和工具链压力。

实施顺序：

- 先按行为不变原则完成 `MicaTune.Runtime`、`MicaTune.Engine.Core`、`MicaTune.AppCore` 的公共边界模块化，并让对应测试改为通过命名模块 `import` 消费。
- 随后的封面缓存调度、有界任务池接入、`ICoverProvider` 和 AppCore 总门面直接写成 AppCore 模块分区/接口，不建立头文件双接口。
- Windows 适配器与 C++/WinRT 前端通过 `import` 消费自编模块，对外部平台 API 保持头文件包含；模块化完成前不通过临时桥接或复制接口绕开模块边界。

---

## 21. 演进历史

### 阶段一：WebView2 + HTML 播放器

- 初版用 WinUI 3 壳承载 WebView2。
- Web 侧使用 `HTMLAudioElement`。
- 本地目录通过虚拟域名映射。
- 使用 JSON WebMessage 桥。
- 功能包括队列、搜索、播放模式、状态恢复。

### 阶段二：界面风格演进

依次尝试过：

1. 深色青蓝现代面板。
2. Groove Music 风格：
   - 左侧导航。
   - 渐变色头图。
   - 底部播放栏。
3. WinUI 3 / Windows 11 Fluent 风格：
   - 中性 Mica 表面。
   - 原生色板。
   - 更简洁的布局。
4. 纯 WinUI 3：
   - 删除 HTML/CSS/JS。
   - 删除 WebMessage 桥。
   - 删除虚拟域名映射。
   - 使用原生 XAML 和 `MediaPlayer`。

### 阶段三：纯 WinUI 核心化

完成：

- `NavigationView`。
- `ListView`。
- `MediaPlayer`。
- `StateService`。
- Mica。
- 自定义标题栏。
- SMTC。
- 拖放。
- 响应式布局。

### 阶段四：控制图标迭代

迭代顺序：

1. `FontIcon` 字符字形。
2. 手写 `PathIcon`，出现视口裁切。
3. `Viewbox + Canvas + Path`，仍被认为简陋。
4. 最终改为官方 `SymbolIcon`；后续播放/暂停改用同字体实心字形，四档音量图标按 D-026 使用内置音量字形直接切换。

最终规范见 7.7。

### 阶段五：封面

实现：

- Windows 音乐缩略图即时读取。
- 3 路并发。
- 只保留内存（`v0.1.0-alpha.3` 起改为 `cache/covers/<TrackID>` 持久化）。
- 列表、底部栏、正在播放页统一显示。

### 阶段六：搜索框试验与回退

依次发生：

1. 自定义胶囊搜索框。
2. 尝试复刻 Windows 设置“搜索设置”底部强调线。
3. 回退到胶囊内缩强调线。
4. 最终回退到标准 `AutoSuggestBox`。

### 阶段七：水印与 GitHub 外链

实现：

- 新增独立 `WatermarkOverlay` 控件，在完整界面上叠加 45° 排列的半透明 `testing` 水印。
- 水印样式、尺寸响应和重复排布均封装在 `Controls/`，`MainWindow` 仅挂载控件。
- 水印由 `Version` 的预发布后缀通过 `EnableWatermark` / `WATERMARK_ENABLED` 自动控制，并支持命令行覆盖；正式版本不编译也不包含水印控件。
- 关于页在“开放源代码许可”下新增“在 Github 上查看”入口。
- 点击入口后通过 `Launcher.LaunchUriAsync` 用默认浏览器打开项目 GitHub 仓库，URL 不显示在界面中。

### 阶段八：自包含便携分发与发布修复

实现：

- 添加 `scripts/Package-Portable.ps1`，生成自包含 win-x64 便携 ZIP、发布目录和 SHA-256 校验文件。
- 为自包含发布补充 .NET Runtime 11.0.1 MIT 许可证与第三方声明，许可页扩展为 17 项，第三方原始文本扩展为 14 份。
- 修复 unpackaged `Publish` 遗漏 `App.xbf`、`MainWindow.xbf`、`Controls\WatermarkOverlay.xbf` 和 `MicaTune.pri` 的问题；通过 `CopyWinUIResourcesToPublish` 统一补齐并在打包脚本中校验。
- 验证 ZIP 解压后能实际创建 `MicaTune` 主窗口、保持响应，且应用事件日志无新增崩溃。

### 阶段九：v0.1.0-alpha.2 界面与外观体系完善

实现：

- 播放/暂停圆按钮改用 `SymbolThemeFontFamily` 的实心白色字形 `F5B0/F8AE`，字号 16 并横向缩放 0.94，其余控制图标保持 `SymbolIcon`。
- 以本机 Windows 11 设置逐帧采样结果为基线重做页面转场：纵向 140 DIP/350ms、横向 160 DIP/400ms、许可右栏 20 DIP/350ms、`ExponentialEase EaseOut Exponent=10`、全不透明进入且无固定延迟。
- 页面切出立即停止 Storyboard、复位并只保留前台页面在 `PageHost.Children`；动画完成显式 `Stop()`，消除重复进入的 `HoldEnd` 跳动。
- 新增“设置”主选项卡及独立“外观”“关于”子页，移除侧栏“外观”循环按钮与“关于”按钮。
- 外观页新增模式选择、系统透明效果门控的 Mica/纯色切换，以及跟随系统 + 36 个 Windows 11 预设主题色。
- 手动主题色通过更新活跃主题强调色画刷实时作用于全界面，并持久化 `themeMode`、`transparencyEnabled`、`accentColorHex`。
- `StatusInfoBar` Informational 背景改为不透明主题底色，修复右下角弹窗透出页面内容的问题。
- 版本确立为 `0.1.0-alpha.2`，关于页与文档同步；完成 Debug/Release x64 构建、自包含便携包 SHA-256 校验及解压启动验证。
- 仓库文本统一为 UTF-8（无 BOM）+ LF，`.gitattributes` 强制 `eol=lf`，`MicaTune.sln` 移除 BOM，打包脚本生成的 `.sha256` 固定使用 LF，并重算 14 份第三方许可校验值。

### 阶段十：v0.1.0-alpha.3 应用数据与封面缓存

实现：

- 版本推进为 `0.1.0-alpha.3`，继续按预发布规则启用 `testing` 水印。
- 应用数据目录重构为 `cache/` 与 `userdata/`：日志、播放状态缓存、封面缓存位于 `cache/`；偏好配置与音乐库位于 `userdata/`。
- 原 `playback-state.json` 拆分为 `cache/playback-states.json` 与 `userdata/config/autoexec.json`；`library.json` 移至 `userdata/playlists/`，`micatune.log` 移至 `cache/`。
- 新增首次启动目录树与默认文件创建、缺失文件/目录静默重建，以及旧版根目录文件的一次性迁移。
- 新增 `cache/covers/<TrackID>` 封面缓存，保存系统缩略图原始字节并保留 3 路并发与原缩略图读取流程；正缓存由导入/主动选择流程写入，启动阶段只读已有缓存，重启后优先命中。
- 修复有曲库启动时桌面图标闪烁：启动阶段只读封面缓存，不调用 Shell `GetThumbnailAsync`；Shell 回退收敛到新导入或用户主动选择曲目。
- 封面缓存的移除/清空清理、孤儿扫描和源文件修改时间失效暂缓到后续版本。
- 音量滚轮步长接入 `autoexec.json` 的 `volumeWheelStepPercent` 与 `PlayerViewModel.SetVolumeWheelStepPercent(double)`，当前不提供设置 UI，后续直接接入设置页。
- 静音按钮使用无视觉状态模板，单击只切换 `Volume`/`Mute` 字形，不改变背景、边框、缩放或其他画面；滚轮音量调节保持不变。
- 同步更新 `HANDBOOK.md`、`README.md`、Debug/Release 构建、便携包与解压启动验证。

### 阶段十一：v0.1.0-alpha.4 移除旧版数据迁移兼容

实现：

- 版本推进为 `0.1.0-alpha.4`，继续按预发布规则启用 `testing` 水印。
- 删除 `src/MicaTune.App/Services/AppDataMigration.cs` 及 `App.OnLaunched` 中的旧数据迁移调用。
- 运行时只使用 `cache/` 与 `userdata/` 新布局；根目录残留的旧版 `library.json`、`playback-state.json`、`micatune.log` 不再被读取或迁移。
- 新结构文件缺失时继续静默创建默认内容。
- 同步更新 `README.md`、`HANDBOOK.md` 与本地文档。

### 阶段十二：v0.1.0-alpha.4 代码规范化与模型拆分

实现：

- 根目录新增 `.editorconfig`，统一 C# 命名、命名空间、括号、using 排序和文本格式。
- 原先混合多个类型的 `LibraryModels.cs`、`AppPlaybackState.cs` 和 `AccentColorOption.cs` 拆为单类型文件。
- 窗口、持久化、许可和日志等类中的私有静态字段统一为 `_camelCase`。
- 源码结构、模型职责与验证记录同步到本手册；不改变用户可见行为和数据格式。

### 阶段十三：v0.1.0-alpha.5 拆分关于与许可页面

实现：

- 新增 `Views/AboutPage.xaml(.cs)` 和 `Views/LicensesPage.xaml(.cs)`，将关于页和许可页从 `MainWindow` 拆为独立 `UserControl`。
- 关于页接管版本显示、GitHub 外链和导航事件；许可页接管 17 个文档的列表、加载、裁剪与内容转场。
- 将共享 `IconButtonStyle` 提取到 `Resources/ControlStyles.xaml`，由应用级资源统一加载。
- 扩展 unpackaged 发布 XBF 复制规则和打包校验，覆盖新增的 `Resources/`、`Views/` 产物，同时保持稳定版不携带水印 XBF。
- 完成 Debug/Release 构建、预发布/稳定版发布目录检查及关于/许可页 UI Automation 验证。

### 阶段十四：v0.1.0-alpha.6 拆分设置与外观页面

实现：

- 版本推进为 `0.1.0-alpha.6`，同步编译信息版本、关于页回退文本、README 与 HANDBOOK。
- 新增 `Views/SettingsPage.xaml(.cs)` 和 `Views/AppearancePage.xaml(.cs)`，将设置主页和外观页从 `MainWindow` 拆为独立 `UserControl`。
- 设置页接管外观/关于导航请求；外观页接管模式、透明状态、36 个主题色选项、选择环和系统色块展示。
- 实际主题、Mica、强调色资源和标题栏应用继续由 `MainWindow` 统一执行，通过页面事件和状态更新方法连接。
- 将 `ColorSwatchButtonStyle` 移入共享控件样式资源，并扩展打包校验覆盖新增页面 XBF。
- 完成 Debug/Release 构建、预发布/稳定版发布目录检查及设置/外观页 UI Automation 验证。

### 阶段十五：v0.1.0-alpha.7 拆分正在播放页与底部播放栏

实现：

- 版本推进为 `0.1.0-alpha.7`，同步项目版本、关于页回退文本、README 与 HANDBOOK。
- 新增 `Views/NowPlayingPage.xaml(.cs)` 和 `Controls/PlayerBar.xaml(.cs)`，将正在播放页和播放栏从 `MainWindow` 拆出。
- `PlayerBar` 接管播放控制、进度/音量滑块、静音按钮和鼠标滚轮音量计算，通过事件请求主窗口调用 ViewModel；`NowPlayingPage` 接管曲目详情和紧凑高度布局。
- `TrackItem` 增加首字母属性，移除 `MainWindow` 对播放栏和正在播放页控件的直接操作。
- 将 `VolumeIconButtonStyle`、`IconToggleButtonStyle`、`SmallIconButtonStyle` 移入共享控件样式，并扩展打包校验覆盖 `PlayerBar` 和 `NowPlayingPage` XBF。
- 完成 Debug/Release 构建、预发布/稳定版发布目录检查，以及带 4 秒 WAV 的播放/暂停、进度、音量、随机、循环、静音和页面卸载 UI Automation 验证。

### 阶段十六：v0.1.0-alpha.8 拆分音乐库页面

实现：

- 版本推进为 `0.1.0-alpha.8`，同步项目版本、关于页回退文本、README 与 HANDBOOK。
- 新增 `Views/LibraryPage.xaml(.cs)`，将搜索、概览、歌曲列表、空状态和清空确认从 `MainWindow` 拆为独立 `UserControl`。
- `MainWindow` 改为提供 `FilteredTracks` 数据源并协调搜索、播放、选择、移除、清空和文件/文件夹打开事件。
- 将 `TrackListItemStyle` 移入共享控件样式，并扩展打包校验覆盖 `Views\LibraryPage.xbf`。
- 完成 Debug/Release 构建、预发布/稳定版发布目录检查，以及双曲目搜索、播放、选择、移除、清空和页面卸载 UI Automation 验证。

### 阶段十七：v0.1.0-alpha.9 独立播放引擎项目

实现：

- 版本推进为 `0.1.0-alpha.9`，同步 App、Engine 项目版本、关于页、README 与 HANDBOOK。
- 新建纯 C# `MicaTune.Engine` 项目和 `IPlaybackBackend` 抽象，迁入 `TrackData`、`RepeatMode`、队列与播放状态机。
- `PlaybackService` 重构为 Windows 后端适配器，保留 `MediaPlayer`、SMTC 与日志，并将事件派发回 UI 线程。
- `PlayerViewModel` 的播放控制、队列、随机、循环、定位与播放进度改为委托 `PlaybackEngine`；保留音乐库、封面、外观和持久化。
- 完成 Debug/Release 构建、预发布/稳定版发布目录检查、自动续播轨迹和暂停持久化 UI Automation 验证。

### 阶段十八：v0.1.0-alpha.10 C++20 CFG 持久化

> 本阶段最初保留旧 JSON 一次性迁移并将 CFG v1 描述为冻结基线；这些兼容约定已在后续 Alpha 调整中中止，当前规则见 18.26 与 D-022。

实现：

- 新增 C++20 `MicaTune.Config.Core`、C ABI `MicaTune.Config.Native` 与事务 I/O `MicaTune.Storage.Native`，实现命令式 CFG v1 的纯内存 Lexer/Parser/Serializer、解析诊断、完整字节快照读取、临时文件刷盘和原子替换。
- 新增 C# 中性 CFG 模型、P/Invoke 封装、事务门面与偏好/播放状态/曲库映射器；三个持久化服务切换到 `autoexec.cfg`、`playback-states.cfg` 与 `library.cfg`。
- 旧结构化 JSON 改为 CFG 缺失时的只读一次性迁移来源，正常运行时不再写 JSON；损坏或不支持版本的 CFG 保持原文件并回退默认状态。
- 将两个原生 DLL 纳入 App 构建、Debug/Release 输出和便携发布校验；新增三套 C++ 测试与一套托管配置测试。
- 完成真实 66 首曲库迁移、UI Automation、便携 ZIP 解压启动与原生 DLL 模块加载验证，并冻结 D-022 CFG v1 持久化契约。
- 版本推进为 `0.1.0-alpha.10`，同步 App/Engine 项目、关于页、README 与 HANDBOOK；保持 `TargetPlatformMinVersion=10.0.19041.0`，预发布水印继续自动启用。

### 阶段十九：产品统一更名为 MicaTune

实现：

- 将应用、解决方案、原生模块、测试、打包脚本、应用数据路径和用户可见名称统一为 `MicaTune`。
- 将 C# 命名空间、C++20 module 与命名空间、C ABI 函数和类型前缀同步迁移到 `MicaTune` / `mt_*`。
- 保留 Alpha 无兼容规则：不读取或迁移旧产品名下的数据目录；旧历史归档文件不修改。
- 完成 Debug/Release 全量构建与四套测试验证。

### 阶段二十：v0.1.0-alpha.13 迁移前工程基线

实现：

- 将音频扩展名白名单收敛为 Windows 支持的 `.mp3`、`.flac`、`.wav`、`.m4a` 和 `.aac`，硬性排除 Ogg/Opus；新增导入拒绝这些格式，启动恢复清理既有条目和封面缓存但保留源文件。
- 新增 `MicaTune.Engine.Tests`，以假 `IPlaybackBackend` 和确定性随机源固化 234 项播放引擎行为检查。
- 要求全部自编 C++ 项目使用 `/MTd`（Debug）和 `/MT`（Release），修复 `MicaTune.Storage.Tests` 的运行库继承，并验证自编 C++ 产物不依赖动态 VC++/UCRT 运行库。
- 新增 `MicaTune.WinUI.Validation` 最小 C++/WinRT WinUI 3 验证工程，验证静态运行库、XAML/XBF/PRI、`x:Bind`、异步 UI 线程事件、自包含 Windows App SDK 部署和 UI Automation。
- 完成 Debug/Release 完整解决方案构建；五套自动化测试在两种配置下全部通过（151 / 65 / 39 / 96 / 234）。
- 应用版本保持 `0.1.0-alpha.12`；`v0.1.0-alpha.13` 作为非发布工程基线标签，不包含新的便携发布包。

### 阶段二十一：v0.1.0-alpha.14 ViewModel 拆分

重构：

- 将 `PlayerViewModel` 中的音乐库集合/搜索、封面调度、外观状态和播放/持久化职责拆为独立组件。
- `PlayerViewModel` 保留公开 API 与 UI 事件投影，作为页面和播放栏的薄门面。
- `PlaybackCoordinator` 集中持有 `PlaybackEngine`、`PlaybackStateService`、`PreferencesService` 和 `AppearanceState`，保持原有播放与保存行为。
- `CoverScheduler` 通过曲目活动谓词与完成事件保持原有封面缓存、Shell 回退、并发门控和取消语义。
- `MicaTune.App.Config.Tests` 新增库集合/搜索和外观状态检查，总计 122 项。
- 应用与 Engine 项目版本、关于页、README 和 HANDBOOK 同步到 `0.1.0-alpha.14`；Debug/Release 全量构建与五套测试通过。

### 阶段二十二：v0.1.0-alpha.15 WinUI 内建页面转场

实现：

- `PageHost` 从 `Grid` 改为 `ContentControl`，六个页面由 `MainWindow` 代码实例化并持有，通过 `PageHost.Content` 切换。
- 页面级切换使用 `ContentThemeTransition`，保留主页面纵向 `+140`、进入子页横向 `+160`、返回横向 `-160` 的方向偏移。
- 许可文档切换使用独立 `ContentControl`、`LicenseDocumentView` 和 `ContentThemeTransition.VerticalOffset = +20`，恢复向上滑入。
- 删除 `MainWindow.xaml.cs` 与 `LicensesPage.xaml.cs` 中的自定义 Storyboard、`DoubleAnimation`、`ExponentialEase`、`TranslateTransform`、HoldEnd 清理和手动 Children 管理代码。
- 明确 `ContentThemeTransition` 不公开时长、缓动或速度调参；系统动画关闭时使用空过渡。
- 方案 B（Frame 导航与 `SlideNavigationTransitionInfo`/`DrillInNavigationTransitionInfo`）不实现，仅作为未来可选方向保留在 `PageTransitionKind`/`CreatePageTransitions` 的独立性边界之后。
- 在隔离数据目录下验证真实窗口完整导航路径和许可内容向上动画；应用与 Engine 版本、关于页、README、HANDBOOK 同步到 `0.1.0-alpha.15`。

### 阶段二十三：v0.1.0-beta.1 Beta 起始快照

收束：

- 结束 `0.1.0-alpha.*` 阶段，进入 `0.1.0-beta.1`；功能集与 alpha.15 保持一致。
- 冻结用户功能、CFG schema 与外部行为，Beta 迭代只处理缺陷修复和低风险优化。
- 冻结 C++20 播放引擎、C++ AppCore 和 C++/WinRT UI 迁移，长期 0.x 路线推迟到 `0.1.0` 稳定后另行排期。
- 同步 App/Engine 项目版本、关于页、README 和 HANDBOOK；完成 Debug/Release 构建与五套测试验证。

---

## 22. 常见问题

### Q1：为什么 Release 目录里有 `WebView2Loader.dll`？

它来自 Windows App SDK / WinUI 的传递依赖。项目没有 WebView 源码、WebMessage 桥，也没有 WebView2 显式 PackageReference；当前应用运行不依赖 Web 页面。

### Q2：为什么重启后歌曲是暂停的？

这是有意设计。应用恢复当前曲目、进度和音量，但不会启动时自动发声。

### Q3：为什么列表里很多时长是 `--:--`？

当前不解析标签时长，也不预扫描全部音频时长；只有曲目被 `MediaPlayer` 打开后才获得 `NaturalDuration`。

### Q4：为什么有歌曲没有封面？

可能原因：

- 文件没有内嵌封面。
- 系统缩略图提供程序不支持该标签布局。
- 返回的是 `ThumbnailType.Icon`，被主动忽略。
- 文件损坏或不可读。

此时使用音乐图标或首字母回退，不影响播放。

### Q5：封面会在哪里缓存？

位于应用数据目录下的 `cache/covers/<TrackID>`。缓存保存系统缩略图返回的原始字节，不转码、不附加扩展名；移除歌曲、清空音乐库或启动清理失联曲目时会删除对应缓存。

### Q6：移除或清空会删除音乐吗？

不会删除音乐文件。只会修改 `userdata/playlists/library.cfg` 和内存集合，同时删除对应的 `cache/covers/` 封面缓存。

### Q7：为什么歌曲启动后自动消失？

`Restore()` 会检查根目录和文件是否存在；源文件被移动、重命名或删除时会从音乐库移除，删除对应封面缓存并重排剩余曲目的 `position`。

### Q8：为什么同一首歌可能出现两次？

去重基于 `RootId + RelativePath`。如果同一首文件分别通过不同层级的 Root 添加，例如先单文件添加、再更高层父目录递归添加，可能生成不同 Root 和不同 ID。

### Q9：还原时出现 NU1900 或无法访问 NuGet 漏洞源怎么办？

构建时使用：

```powershell
/p:NuGetAudit=false
```

项目 `.csproj` 已设置 `<NuGetAudit>false</NuGetAudit>`。

### Q10：为什么窗口背景在 Windows 10 上可能与 Windows 11 不同？

项目使用 `MicaBackdrop`。Windows 11 提供完整 Mica；当前代码没有显式执行平台能力检查。一般 Windows 10 环境目前未观察到异常，但实际背景材质与降级形态尚未正式记录；当前接受渐进增强路线，出现具体 issue 时再评估能力门控、Acrylic 或固定纯色。

### Q11：如何把应用状态重置为空库？

关闭应用后，删除实际数据目录中的：

```text
cache\playback-states.cfg
cache\covers\
userdata\config\autoexec.cfg
userdata\playlists\library.cfg
```

旧结构化 JSON 和 `library.cfg v1` 不会影响重置结果；它们可以一并删除，也可以保留但不读取。需要彻底重置时可直接删除整个应用数据根目录（含 `cache` 与 `userdata`）。如果处于受限环境，数据目录可能在可执行文件旁的 `MicaTuneData`，而不是 `%LocalAppData%\MicaTune`。

不要删除或移动源音乐文件来达到“重置应用”的目的。

### Q12：为什么在工具会话里有时数据写到了程序目录？

`AppPaths` 会先探测 `%LocalAppData%\MicaTune` 是否可写。受限会话或只读安装目录下，它会回退到可执行文件旁 `MicaTuneData`，再回退到临时目录；选定的数据根目录下再创建 `cache` 与 `userdata` 子目录树。

### Q13：现在在哪里切换浅色、深色或跟随系统？

不再使用侧栏循环按钮。进入“设置 → 外观”，在“选择模式”下拉框中选择“跟随系统”、“深色”或“浅色”。同一页面还提供透明效果开关与 36 个 Windows 预设主题色。

### Q14：为什么搜索不会改变上一首/下一首顺序？

搜索只重建 `FilteredTracks`。上一首、下一首和随机算法都使用完整 `_tracks` 队列。

### Q15：为什么拖动进度条时会频繁写状态？

`cache/playback-states.cfg` 的实际写入经过 350ms 节流，不是每个滑块值都立即落盘。

### Q16：外观模式、透明效果和主题色在哪里设置？

进入侧栏“设置 → 外观”。模式下拉框顺序是“跟随系统 / 深色 / 浅色”，透明效果为开关，“主题色”提供“跟随系统”和 36 个 Windows 11 预设色。

### Q17：为什么“透明效果”开关会变灰并强制关闭？

因为 Windows 系统“透明效果”当前未启用。MicaTune 不会绕过系统设置，会回退到不透明纯色背景；系统重新启用后开关恢复可用。

### Q18：手动主题色会修改 Windows 系统强调色吗？

不会。它只在 MicaTune 进程内覆盖当前主题的强调色画刷并持久化；选择“跟随系统”会恢复 Windows 当前强调色。

### Q19：为什么页面切换不再通过 `PageHost.Children` 手动挂载？

`PageHost` 当前是 `ContentControl`，通过设置 `Content` 切换页面；未选中的页面不再进入当前内容视觉树，页面对象仍由 `MainWindow` 的私有属性持有以便复用。切换由 WinUI `ContentThemeTransition` 管理，不再需要手动停止 Storyboard 或复位 `TranslateTransform`。

### Q20：为什么右下角信息提示框不再半透明？

WinUI `InfoBar` 默认 Informational 背景自带 alpha，和页面内容叠加后影响可读性。现在将 `InfoBarInformationalSeverityBackgroundBrush` 在控件局部覆盖为 `SolidBackgroundFillColorBase`，浅色/深色都使用不透明主题底色。

### Q21：为什么播放位置和外观设置放在两个文件？

播放位置和当前曲目属于可重建的会话缓存，放在 `cache/playback-states.cfg`；外观、主题色、音量、循环和随机等属于用户偏好，放在 `userdata/config/autoexec.cfg`。拆分后缓存可以被独立清理，而不会丢失用户配置或音乐库。

### Q22：移除歌曲会删除封面缓存吗？

会。移除单曲、清空音乐库或启动清理失联曲目都会删除对应封面缓存；ID 可复用后，新曲目不会继承旧曲目的缓存。

### Q23：现在如何修改音量滚轮每档调节的百分比？

当前尚未提供设置 UI。关闭应用后编辑 `userdata/config/autoexec.cfg`，将对应命令改为：

```cfg
volume_wheel_step_percent 5
```

重新启动后即按每档 5% 调整；默认值为 `2`，`0` 表示禁用滚轮调节，超出 `0`～`100` 的值会被归一化。后续设置页接入后将通过 `PlayerViewModel.SetVolumeWheelStepPercent(double)` 即时保存，无需手动编辑；程序重写 CFG 时不会保留手工注释。

---

## 23. 高优先级工程路线与后续建议

`0.1.0` 正式版的目标是把长期地基打稳：控制技术债，明确数据、状态、UI 与原生模块边界，并为后续增量更新保留清晰扩展点；功能数量不是这一版本的验收重点。

当前阶段为 `0.1.0` 正式版。`0.1.0-beta.1` 是 Beta 起始快照，功能、数据契约和架构边界自 Beta 阶段起冻结；RC.1 在 Beta.5 基础上并入应用图标、安装器许可确认等分发收尾改动，RC.2 再并入覆盖安装注册表条件写入优化，`0.1.0` 正式版沿用 RC.2 行为并建立后续版本的兼容基线。文件关联、命令行文件打开、单实例激活和安装器系统集成作为分发所需的受控能力补充，不改变 CFG schema、默认值、播放规则或音乐库数据职责。本正式版不包含 C++ AppCore、C++ 播放引擎或 C++/WinRT UI 迁移，后续迁移需另行排期。

### `0.2.0` 迁移目标与版本边界

`0.2.0` 的总体目标是交付不再包含 C# 产品实现、不再分发或依赖 .NET Runtime 的完整 C++ 原生 MicaTune。它包含四个顺序阶段：

1. C++20 AppCore：曲库、配置映射、偏好、播放状态、封面缓存、错误语义、执行器和 C++ 播放核心编排；可复用 C++ 库边界按 D-028 采用 C++20 命名模块。
2. C++/WinRT 前端：XAML 页面、控件、导航、主题、响应式布局、拖拽与前端交互；使用假播放后端完成自动化和 UI 验证。
3. Windows 媒体后端：C++/WinRT `MediaPlayer`/SMTC 适配器，实现 `MicaTune.Engine.Core` 的 `IPlaybackBackend`，完成真实应用集成。
4. 干净切换与退出 C#：验证功能等价后一次性切换运行链路，删除全部 C# 产品源码、项目、测试、.NET Runtime 分发文件和许可条目，并在未安装 .NET 的干净环境完成验收。

FFmpeg 不属于迁移本身；它是在上述退出条件满足、媒体后端契约稳定后，于后续 `1.0.0-alpha.1` 阶段新增的第二个 `IPlaybackBackend` 实现。

为避免在 AppCore 和前端之后才发现后端契约缺口，媒体后端正式实现虽排在第三阶段，仍需在 AppCore 早期执行最小契约验证：用 C++/WinRT 探针确认 `MediaPlayer` 的线程亲和性、异步打开、位置/时长、结束、失败和 SMTC 能由现有后端接口表达；探针不接入应用，也不形成第二套业务实现。该探针已落地为 `tests/MicaTune.MediaPlayer.Probe`，验证结果见 18.51；实测现有 `IPlaybackBackend` 无需修改。

过渡期不把 C++ AppCore 临时桥接回现有 C# 前端。C# `0.1.0` 应用继续承担可运行基线，C++ AppCore、前端和媒体后端分别开发并通过假实现验证，完成第三阶段后一次性切换。这样可以避免新增临时 C ABI、反向托管回调或双业务状态源。

已固定的 `v0.2.0-alpha.1` 范围只包括第一个可独立验收的 AppCore 基础纵切片：

- 抽出通用 `MicaTune.Runtime`：串行执行器、有界任务池基础、取消与任务生命周期、`Error`/`Result<T>`。
- 调整 `MicaTune.Engine.Core` 的领域边界：`TrackId`/`RootId` 使用数字强类型，文件路径使用路径类型，避免 AppCore 与引擎之间重复格式化。
- 新建纯 C++20 静态库 `MicaTune.AppCore` 与 `MicaTune.AppCore.Tests`。
- 实现三套 CFG 的领域模型、映射器和事务门面：
  - `autoexec.cfg v1`
  - `playback-states.cfg v1`
  - `library.cfg v2`
- 直接复用 `MicaTune.Config.Core` 的 `Parse`/`Serialize`，通过 `IConfigStore` 注入文件事务；第一阶段测试使用内存/临时存储，Windows 适配器再包装现有 `MicaTune.Storage.Native`。
- 保存失败从接口设计起返回结构化 `SaveResult`，采用保留内存状态策略，不返回 UI 文案，不把持久化错误简化为 `void`。
- 验证默认值、旧 JSON 保持原样且忽略、损坏/不支持版本不覆盖、`ulong` 边界、重复 ID、孤立 Track、连续 position、未知命令忽略和规范往返。
- 不在 `0.2.0-alpha.1` 迁移真实文件扫描、前端、真实媒体后端或启动桥接。

上述 alpha.1 基础切片已在独立 C++ 静态库与自动化测试中落地，并固定为 source-only 附注标签 `v0.2.0-alpha.1`；现有 C# 应用与产品版本仍为 `0.1.0`，尚未准备可运行的 0.2 alpha 产物。

`v0.2.0-alpha.1` 之后的 AppCore 曲库生命周期与扫描切片、偏好与播放协调切片以及早期 C++/WinRT `MediaPlayer`/SMTC 契约探针已完成。按 D-028，下一阶段先在保持行为与测试基线不变的前提下，将 `Runtime`、`Engine.Core`、`AppCore` 的可复用公共边界统一迁移为 C++20 命名模块；随后直接以模块接口/分区覆盖封面缓存调度、有界线程池接入与 AppCore 总门面，再进入 C++/WinRT 前端、媒体后端与完整集成，最后执行 C#/.NET 退出清理。具体 alpha 编号在每轮收尾时确认。

版本策略：当前运行代码和项目版本仍为 `0.1.0`；`v0.2.0-alpha.1` 是 source-only 源码里程碑，不附带便携包、安装器或二进制 Release。只有准备可运行的 0.2 alpha 产物时，才同步 App/Engine/About/README/HANDBOOK/安装器版本并创建对应发布标签；届时预发布版本构建会自动恢复 `testing` 水印。

### 后续稳定性路线：迁移优先的缺陷收口

以下问题不在 `v0.1.0` 中修改；后续按所属迁移边界收口，避免为即将删除的 C# 实现重复建设抽象：

- 盘符根目录与 UNC 共享根目录作为 Library Root 时曾在拼接目录前缀时产生重复分隔符。当前由共享 `PathContainment.TryGetRelativePath` 使用规范化路径与 `Path.GetRelativePath` 判断包含关系，拒绝跨盘符、根外路径和首个路径段为 `..` 的遍历，同时允许 `..Song.mp3` 这类合法文件名；`MicaTune.App.Config.Tests` 覆盖盘符根、UNC 共享根、共享前缀、跨盘符、根目录自身和双点文件名。
- 单曲随机播放、顺序模式下手动“下一首”重新播放当前曲目的问题已在 C++20 `MicaTune.Engine.Core` 中修复并测试：`Shuffle + RepeatMode.Off` 下手动下一首与自然播完都视为到达队列末尾；`RepeatMode.All/One` 的单曲行为保持不变。
- 删除当前曲目并选择替代曲目后的即时状态保存已在 C++20 播放核心中落实：新曲目一旦成为当前选择，就在等待媒体打开前发出 `StateSaveRequested`；C# `PlaybackEngine` 不重复修补该行为。
- CFG 保存失败的完整用户反馈进入 C++20 AppCore 与 C++/WinRT UI 迁移验收。采用“保留当前内存状态并提示”的策略，不回滚本次操作：AppCore 的 `SaveResult` 提供作用域、结构化错误、`ShouldNotify()` 和连续失败标记，`ConfigFacade` 已按曲库、设置、播放状态三个作用域去重并在各自成功保存后重置；后续 C++/WinRT UI 以错误 InfoBar 说明“本次更改仅在当前会话有效”，失败不得被随后显示的普通成功提示覆盖。C# 端不为此新增一套持久化结果和通知框架。

### 高优先级主路线：0.x 最终收口为 C++20 程序

这条路线优先于新增功能，是 0.x 阶段的主工程路线。0.x 最终形态的目标是：

- 程序保持清晰模块化；模块边界服务于独立测试、替换和增量扩展，而不是为了拆 DLL 而拆分。
- 移除全部 C# 代码、`.csproj`、.NET Runtime 分发和临时跨语言桥接。
- 前端为 WinUI 3 / C++/WinRT，只负责 XAML、视觉树、动画、导航、输入、对话框、可访问性与呈现状态。
- 后端为 C++20，独占音乐库、搜索、扫描、配置、偏好、播放缓存、播放队列、错误语义、封面调度与持久化。
- `MicaTune.Engine.Core` 保持平台独立和可测试；在 `1.0.0-alpha.1` 开始更换 FFmpeg 之前，完成从当前 C# 引擎到 C++20 引擎及其媒体后端契约的切换。
- 外部行为、数据格式和扩展边界在 `0.1.0` 正式版后保持兼容；内部 C# API 不属于需要保留的兼容接口。
- 无法消除的平台约束只允许存在于 WinUI/C++/WinRT、Windows App SDK、Win32/WinRT 和 FFmpeg 等适配层，不进入领域模型和播放状态机；不把“零技术债”理解为不存在的平台约束。

执行规则：

- 每个领域在任何时刻只有一个权威实现；某模块迁入 C++ 并验证后，立即删除对应 C# 实现，不长期维护双逻辑。
- 先固化行为测试，再替换实现；C++20 `MicaTune.Engine.Core.Tests` 已建立 270 项平台无关行为、多线程与邮箱测试基线，完成运行链路切换前继续与 C# 行为交叉核对。
- 迁移顺序固定为 AppCore 先迁、C++/WinRT 前端其次、Windows 媒体后端随后、最后干净切换并移除 C#/.NET；不使用 C#↔C++ 临时业务桥接，也不在过渡期运行两套产品状态源。
- 过渡期间不继续在 C# 中扩张新的业务能力；新增基础能力优先进入 C++ 引擎、AppCore 或原生持久化层。
- 所有新增或迁移的 C++ 项目统一使用 `/MT`/`/MTd`；实现优先 C++20 标准库，外部库必须遵循 D-023 的引入与运行库约束。
- 所有适合模块化的可复用 C++ 库与领域边界统一采用 C++20 命名模块并编译进静态库；模块接口是唯一公共声明，C ABI、外部 SDK 适配器和入口/测试驱动保持非模块边界，具体规则遵循 D-028。
- `0.2.0` 是约定的 C#/.NET 退出目标版本；其 `alpha.1` 从 AppCore 基础与 CFG 兼容纵切片开始，只有满足阶段验收条件时才进入下一 alpha。

最终收口所需能力与参考顺序：

以下条目只描述完成全 C++ 收口通常需要覆盖的能力，不构成下一版本或下一项工作的既定承诺；实际优先级与实施顺序由每个里程碑单独确认。

1. 已完成：`0.1.0` 地基、CFG 兼容策略、播放行为测试基线、C++/WinRT WinUI 3 最小构建/绑定/自包含发布验证、`PlayerViewModel` 职责拆分，以及 C++20 播放核心、多线程安全邮箱和假后端测试。
2. `v0.2.0-alpha.1` 基础、其后的 AppCore 曲库/偏好/播放协调切片及最小 C++/WinRT `MediaPlayer`/SMTC 契约探针已完成：`MicaTune.Runtime`、Engine.Core 强类型边界、三套 CFG 兼容纵切片、曲库生命周期/扫描/路径包含/注入式文件系统与封面缓存边界、偏好即时保存、播放状态节流/立即保存、按作用域去重的结构化保存失败与可控时钟协调均已落地，`IPlaybackBackend` 无需契约修改；下一步先按 D-028 完成 Runtime/Engine.Core/AppCore 的 C++20 命名模块边界迁移，再实现封面缓存调度、有界任务池与 AppCore 总门面。
3. 用假播放后端完成 C++/WinRT 前端页面、控件、导航、主题和 UI Automation；前端不直接读取 CFG、不扫描文件、不维护播放队列。
4. 最后实现 C++/WinRT `MediaPlayer`/SMTC 媒体后端并接入完整应用；在此之前保留 C# 0.1 应用作为可运行基线，不为新前端引入临时桥接。
5. 媒体后端和完整集成通过后一次性切换到唯一 C++ 运行链路，删除全部 C#/.NET 内容并完成 `0.2.0` 退出验收。
6. 全 C++ 收口完成后，在 `1.0.0-alpha.1` 通过已经稳定的媒体后端接口接入 FFmpeg，不改变上层队列、曲库、配置和 UI 语义。

全 C++ 收口版本必须同时满足：

- 仓库中不再存在 `.cs`、`.csproj` 或 C# 工程引用。
- 发布物不包含 .NET Runtime、`MicaTune.Engine.dll` 或 C# 过渡桥接。
- WinUI 页面和代码后置不读取 CFG、不扫描文件、不管理队列、不直接维护业务状态。
- C++20 引擎通过不依赖 WinUI 的完整行为测试；AppCore 与持久化测试在 C++ 下覆盖现有行为矩阵。
- Debug/Release 构建、便携打包、解压启动和 UI Automation 全部通过。
- 第三方许可、NOTICE、打包脚本和校验清单已移除不再分发的 .NET Runtime 内容。

### 当前地基：CFG 持久化与 Alpha 兼容策略

- 当前地基包括：C++20 `MicaTune.Config.Core`/`MicaTune.Config.Native`/`MicaTune.Storage.Native`、C# 中性模型与领域映射、事务协调、三个服务、禁止系统命令执行和标准化便携 DLL 分发。
- `0.1.0-alpha.*` 阶段不保证兼容性，可以直接调整格式与行为；旧 JSON 自动迁移已移除，`library.cfg` 已升级为 v2。
- `0.1.0` 正式版发布后，正式版所确立的 CFG 格式、语义和行为成为后续版本兼容基线，届时不兼容变化必须提供迁移。
- `library.cfg v2` 使用独立的 `ulong` Root/Track 自然数 ID、最小空闲值复用和显式连续 `position`。

### 长期路线内的候选工程任务

以下任务用于说明最终迁移仍需考虑哪些能力，不代表它们在 `0.1.0-beta.1` 之后立即实施；这些迁移工作在 `0.1.0` 正式版稳定后另行排期：

- C++/WinRT WinUI 3 最小验证工程已完成：确认 `/MT`、XAML/XBF/PRI、`x:Bind`、异步事件、自包含复制启动和 UI Automation 均可行；后续正式前端迁移沿用该工程配置与 `DispatcherQueue` 回 UI 线程约束。
- 播放核心预研阶段已完成：C++20 `MicaTune.Engine.Core` 具备线程安全命令邮箱、不可变快照、专用/手动执行器、抽象后端和 270 项假后端/多线程测试；`0.2.0` 按 AppCore、C++/WinRT 前端、媒体后端、干净退出的顺序推进，不建立临时 C#↔C++ 业务桥接。
- `PlayerViewModel` 已拆分为 `LibraryTrackCollection`、`CoverScheduler`、`AppearanceState` 和 `PlaybackCoordinator`，为迁入 C++ AppCore 划出明确边界。
- 保持 `MicaTune.Engine.Core` 的平台无关边界，避免把 WinUI、WinRT、`MediaPlayer` 或 App 服务类型泄漏到核心契约；最终 C++/WinRT UI 与 AppCore 直接链接静态核心，媒体后端作为末端适配器接入。
- 保持原生配置、存储模块的纯内存/事务边界，并为 C# 映射器和服务的 C++ 迁移建立等价测试。
- 在 C++ AppCore 中由单一 Track 生命周期入口统一处理曲库、播放状态、播放队列与封面缓存清理，避免依赖 WinUI 协调层维持 ID 复用安全。
- 将批量 ID 分配、稳定排序、写前领域校验和连续 `position` 不变量迁入原生测试基线，避免仅由调用顺序保证正确性。

### 其他质量改进

- 为 `volumeWheelStepPercent` 接入设置 UI；当前配置字段和 `SetVolumeWheelStepPercent(double)` 接口已就绪。
- 为封面缓存补充全目录孤儿扫描和源文件修改时间失效策略；移除、清空和失联清理已经完成。
- 为 `AccentColorPalette` 解析、状态持久化、透明效果门控及页面转场方向补充自动化测试/帧采样回归。
- 增加首次启动、空库、长标题、损坏文件、缺失文件测试矩阵。

### 后续方向：元数据与封面

- 解析标题、艺术家、专辑、曲目编号和时长。
- 若需要更可靠的跨格式内嵌封面，再评估 TagLibSharp。
- 评估直接解析内嵌封面，替换按需 Shell 缩略图回退，避免导入或主动选择未缓存曲目时仍触发 Shell 刷新。
- 决定是否读取目录封面或 Windows Shell 缩略图回退。
- 大曲库场景改为仅加载可见项封面。
- 定期复核 Windows 设置主题色板，必要时更新 36 色静态快照。

### 后续方向：桌面体验

- 托盘与关闭到托盘。
- 正式安装包、代码签名和自动更新。
- 更完整的系统媒体控制。

### 长期方向：播放器能力

- 播放队列重排。
- 最近播放、专辑、艺术家视图。
- 歌单、歌单条目与歌词管理。
- 播放速度。
- 无间隙播放或其他高级音频能力。

---

## 24. 许可证与第三方声明

### 24.1 许可证范围

MicaTune 使用两层许可范围：

```text
MicaTune 源代码的原创部分                   → Apache-2.0
Microsoft Windows App SDK / WinUI 等组件   → 各自原始许可证
```

根目录 `LICENSE` 是 Apache License 2.0 完整文本。仓库中的 C# 源码文件使用以下双行头：

```text
// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0
```

XAML、项目和 manifest 文件使用 XML 注释包裹相同两行文本，`packaging/MicaTune.iss` 使用对应的分号注释文件头；版权方统一为 `MRG0721`。Inno Setup 编译器本身仍适用其独立许可证，不因 MicaTune 安装脚本采用 Apache-2.0 而改变。

`NOTICE` 声明：

- MicaTune 源代码的原创部分适用 Apache-2.0 许可。
- 第三方组件不被重新许可为 Apache-2.0。
- 自包含便携版额外分发 .NET Runtime，其 MIT 许可证与第三方声明保存在 `THIRD-PARTY-NOTICES/`。
- 第三方清单所在位置。
- Microsoft 商标和不隶属/不背书声明。

### 24.2 第三方声明目录

```text
THIRD-PARTY-NOTICES/
├─ README.md
├─ SHA256SUMS.txt
├─ Microsoft.NETCore.App.Runtime.win-x64-11.0.1-LICENSE.txt
├─ Microsoft.NETCore.App.Runtime.win-x64-11.0.1-THIRD-PARTY-NOTICES.txt
├─ Microsoft.WindowsAppSDK-2.7.2-license.txt
├─ Microsoft.WindowsAppSDK-2.7.2-NOTICE.txt
├─ Microsoft.WindowsAppSDK.WinUI-2.7.2-NOTICE.txt
├─ Microsoft.WindowsAppSDK.ML-2.7.2-license.txt
├─ Microsoft.Windows.AI.MachineLearning-2.5.103-license.txt
├─ Microsoft.Windows.AI.MachineLearning-2.5.103-ThirdPartyNotices.txt
├─ Microsoft.Web.WebView2-1.0.3719.77-LICENSE.txt
├─ Microsoft.Web.WebView2-1.0.3719.77-NOTICE.txt
├─ Microsoft.Windows.SDK.BuildTools.MSIX-1.7.251221100-sdk_license.txt
├─ Microsoft.Windows.SDK.BuildTools.MSIX-1.7.251221100-NOTICE.txt
├─ System.Numerics.Tensors-9.0.0-LICENSE.txt
└─ System.Numerics.Tensors-9.0.0-THIRD-PARTY-NOTICES.txt
```

这些文件保留构建所用 NuGet 包缓存和自包含运行时包中的许可证与声明正文，并统一规范为 UTF-8 LF 换行，以保持跨平台贡献流程一致；与供应商原始副本相比仅可能换行符不同。当前目录包含 14 份许可/声明文本，`SHA256SUMS.txt` 记录仓库及发布包内 LF 副本的精确 SHA-256。

同样的文件同时作为 `EmbeddedResource` 编译进 `MicaTune.dll`，由 `LicenseRegistry` 加载。应用内“关于 → 开放源代码许可”页硬编码展示项目许可和全部第三方许可证/声明，因此不依赖 `THIRD-PARTY-NOTICES/` 外部目录是否被用户保留。

许可清单由 `LicenseRegistry.Documents` 数据驱动。新增一个内嵌文档的步骤：

1. 将原始许可证或声明文件加入 `THIRD-PARTY-NOTICES/`。
2. 更新 `SHA256SUMS.txt`。
3. 在 `LicenseRegistry.Documents` 中增加 `LicenseDocument`。
4. 确保 csproj 的 `EmbeddedResource` 包含该 `.txt` 文件。
5. 重新构建并确认资源名出现在 `MicaTune.dll` 清单中。

`Microsoft.Windows.SDK.BuildTools` 和 `Microsoft.Windows.SDK.NET.Ref` 包本身没有本地许可证文件，NuGet 元数据指向：

```text
https://aka.ms/WinSDKLicenseURL
```

该项已在 `THIRD-PARTY-NOTICES/README.md` 中说明。

### 24.3 构建输出自动携带

`MicaTune.App.csproj` 将以下内容复制到 Debug/Release 输出根目录：

```text
LICENSE
NOTICE
MicaTune.ico
THIRD-PARTY-NOTICES/
```

因此分发整个输出目录时，会同时携带应用图标、项目许可和第三方原始声明。`res/MicaTune.ico` 还作为 `ApplicationIcon` 嵌入 `MicaTune.exe`，供资源管理器、快捷方式和文件关联使用。

与此同时，`MicaTune.App.csproj` 将以下文件嵌入程序集：

```text
LICENSE
NOTICE
THIRD-PARTY-NOTICES/*.txt（不含 SHA256SUMS.txt）
```

所以即使只分发 `MicaTune.exe` 与 `MicaTune.dll`，应用内许可页仍能显示完整文本。

### 24.4 合规边界

- Apache-2.0 兼容性不等同于可以忽略微软许可证。
- 分发者仍需遵守 Microsoft Windows App SDK 第 3 条中关于可分发代码、最终用户条款、通知保留和赔偿等要求。
- 发布目录中的微软二进制不应被修改或删除版权与通知。
- 自包含便携发布同时分发 .NET Runtime，必须保留其 MIT 许可证与第三方声明。
- 不能使用 Microsoft 商标暗示官方认可。
- 不应再把当前 WinUI/Windows App SDK 组合声明为 `GPL-2.0-only`。
- 安装器已在“选择安装位置”页内嵌 Windows App SDK 许可原文并强制确认；仍需按实际发行地区、渠道和主体身份复核微软许可及最终用户条款。
- 如果未来移除 Windows App SDK 并迁移到兼容技术栈，应重新审计许可证并更新本目录。

---

## 附录 A：当前有效入口与文件

核心修改入口：

| 需求 | 首选文件 |
|---|---|
| 改全局代码风格 | `.editorconfig` |
| 改 App 模型类型定义 | `src/MicaTune.App/Models/*.cs` |
| 改播放数据/循环模式 | `src/MicaTune.Engine/TrackData.cs`、`RepeatMode.cs` |
| 改主窗口壳层、导航、拖放或 InfoBar | `src/MicaTune.App/MainWindow.xaml(.cs)` |
| 改独立音乐库页、搜索、列表或空状态 | `src/MicaTune.App/Views/LibraryPage.xaml(.cs)` |
| 改独立正在播放页 | `src/MicaTune.App/Views/NowPlayingPage.xaml(.cs)` |
| 改底部播放栏、播放控件或滚轮事件 | `src/MicaTune.App/Controls/PlayerBar.xaml(.cs)` |
| 改独立设置页 | `src/MicaTune.App/Views/SettingsPage.xaml(.cs)` |
| 改独立外观页与选项状态 | `src/MicaTune.App/Views/AppearancePage.xaml(.cs)` |
| 改独立关于页与 GitHub 外链 | `src/MicaTune.App/Views/AboutPage.xaml(.cs)` |
| 改独立许可页与许可内容加载 | `src/MicaTune.App/Views/LicensesPage.xaml(.cs)` |
| 改共享控件样式 | `src/MicaTune.App/Resources/ControlStyles.xaml` |
| 改页面级转场 | `src/MicaTune.App/MainWindow.xaml.cs` 另见 7.13 页面与许可内容转场 |
| 改许可内容转场 | `src/MicaTune.App/Views/LicensesPage.xaml(.cs)` + `Models/LicenseDocumentView.cs` 另见 7.13 页面与许可内容转场 |
| 改主题色预设/颜色解析 | `src/MicaTune.App/Models/AccentColorPalette.cs` |
| 改外观模式/透明效果/强调色的应用 | `MainWindow.xaml(.cs)` + `Views/AppearancePage.xaml(.cs)` + `ViewModels/AppearanceState.cs` + `ViewModels/PlaybackCoordinator.cs` + `ViewModels/PlayerViewModel.cs` + `AppPreferences.cs` + `PreferencesService.cs` |
| 改右下角 InfoBar 样式 | `src/MicaTune.App/MainWindow.xaml` |
| 改水印叠加层 | `src/MicaTune.App/Controls/WatermarkOverlay.xaml(.cs)` |
| 改队列/播放状态机 | `src/MicaTune.Engine/PlaybackEngine.cs` + `tests/MicaTune.Engine.Tests/` |
| 改 C++ 播放引擎迁移核心 | `src/MicaTune.Engine.Core/` + `tests/MicaTune.Engine.Core.Tests/` |
| 改 C++ 通用运行时基础 | `src/MicaTune.Runtime/` + `tests/MicaTune.Runtime.Tests/` |
| 改 C++ AppCore 配置、曲库与播放协调 | `src/MicaTune.AppCore/` + `tests/MicaTune.AppCore.Tests/` |
| 改 C++20 模块边界与命名模块 | `src/MicaTune.Config.Core/`、`src/MicaTune.Runtime/`、`src/MicaTune.Engine.Core/`、`src/MicaTune.AppCore/` 及其测试项目；规则见 17.9 与 D-028 |
| 改播放后端契约 | `src/MicaTune.Engine/IPlaybackBackend.cs` |
| 改 Windows MediaPlayer 封装 | `src/MicaTune.App/Services/PlaybackService.cs` |
| 改文件扫描/去重 | `src/MicaTune.App/Services/LibraryService.cs` |
| 改封面缓存 | `CoverCacheService.cs` + `ViewModels/CoverScheduler.cs` + `ViewModels/PlayerViewModel.cs` + `AppPaths.cs` |
| 改播放状态字段 | `AppPlaybackState.cs` + `ViewModels/PlaybackCoordinator.cs` + `PlaybackStateService.cs` |
| 改用户偏好字段 | `AppPreferences.cs` + `ViewModels/AppearanceState.cs` + `ViewModels/PlaybackCoordinator.cs` + `PreferencesService.cs` |
| 改音量滚轮步长/接口 | `AppPreferences.cs` + `PreferencesService.cs` + `ViewModels/PlaybackCoordinator.cs` + `ViewModels/PlayerViewModel.cs` + `Controls/PlayerBar.xaml.cs` |
| 改列表项 | `TrackItem.cs` |
| 改数据目录策略 | `AppPaths.cs` |
| 改构建选项 | `MicaTune.sln`、`MicaTune.App.csproj`、`MicaTune.Engine.csproj`、`MicaTune.Engine.Core.vcxproj`、`MicaTune.Runtime.vcxproj`、`MicaTune.AppCore.vcxproj` |
| 验证 C++/WinRT WinUI 3 最小构建、XAML、绑定、异步事件、自包含发布与 UI Automation | `tests/MicaTune.WinUI.Validation/` |
| 验证 C++/WinRT MediaPlayer/SMTC 后端契约与 `IPlaybackBackend` 表达力 | `tests/MicaTune.MediaPlayer.Probe/` |
| 制作自包含便携 ZIP | `scripts/Package-Portable.ps1` |
| 制作或更新 Inno Setup 安装器 | `packaging/MicaTune.iss` + `res/MicaTune.ico` + `THIRD-PARTY-NOTICES/Microsoft.WindowsAppSDK-2.7.2-license.txt` |

## 附录 B：维护检查清单

每次发布前建议确认：

- [ ] Debug x64 构建通过。
- [ ] Release x64 构建通过。
- [ ] Release 输出目录没有测试用 `MicaTuneData`、`cache` 或 `userdata`。
- [ ] 首次启动自动创建 `cache/`、`cache/covers/`、`userdata/config/`、`userdata/playlists/` 以及默认日志和三个 CFG 文件。
- [ ] 删除任一目录或文件后重启可静默重建。
- [ ] 旧版根目录文件、结构化 `playback-states.json`/`autoexec.json`/`library.json` 与 `library.cfg v1` 均保持原样，不会被读取、迁移或删除。
- [ ] `cache/playback-states.cfg` 仅保存曲目与位置；`userdata/config/autoexec.cfg` 仅保存用户设置；`userdata/playlists/library.cfg v2` 仅保存曲库引用、`ulong` ID 与连续 `position`。
- [ ] Root/Track ID 使用独立命名空间与最小空闲 `ulong`，删除、清空和重启后可在引用清理完成后复用。
- [ ] 损坏或不支持版本的 CFG 回退默认状态且原文件不被覆盖；Native Storage 事务失败不留下半写入文件或临时文件。
- [ ] 空音乐库首启正常。
- [ ] 添加文件/文件夹/拖放正常。
- [ ] 白名单中的 WAV、FLAC、MP3、M4A、AAC 播放正常；Ogg、Opus 不进入新增曲库，并会从旧曲库条目与封面缓存中清理。
- [ ] 自动切歌、上一首、下一首正常。
- [ ] 搜索、清空、移除正常。
- [ ] 重启恢复当前曲目、位置、音量、模式和主题。
- [ ] `MicaTune.Engine.Tests` 在 Debug/Release 通过；修改播放行为时同步补充假后端用例。
- [ ] `MicaTune.Engine.Core.Tests` 在 Debug/Release 通过；修改 C++ 播放核心时同步校验并发投递、事件合并、关停和假后端行为。
- [ ] `MicaTune.Runtime.Tests` 在 Debug/Release 通过；修改执行器、取消或任务生命周期时同步校验关停和任务排空。
- [ ] `MicaTune.AppCore.Tests` 在 Debug/Release 通过；修改三套 CFG、保存失败去重、曲库生命周期、路径包含、扫描、偏好/播放协调、节流或关停逻辑时同步校验黄金输出、ID/位置不变量、恢复清理、失败保留、成功重置和确定性时序。
- [ ] `MicaTune.WinUI.Validation` 在 Debug/Release 下以 `/MTd`/`/MT` 构建并完成真实窗口 UI Automation：`Binding ready` → 按钮异步更新为 `Async event completed`。
- [ ] `MicaTune.MediaPlayer.Probe` 在 Debug/Release 下以 `/MTd`/`/MT` 构建并运行；确认线程亲和性、异步源加载/取消/版本隔离、媒体事件、旧源事件隔离与 Dispose 清理通过。若 SMTC 全局服务可用，必须确认真实系统上/下一首回调；若系统返回 `0x80070424`，保留明确环境 `SKIP`，不得把探针合成回退表述为真实系统触发。
- [ ] 所有自编 C++ 项目在 Debug/Release 中分别使用 `/MTd`/`/MT`；新增第三方库已按 D-023 审核运行库和许可证。
- [ ] 可复用 C++ 库/领域边界按 D-028 使用 C++20 命名模块并编译进静态库；公共接口没有重复头文件；C ABI、外部 SDK/WinRT/FFmpeg 适配器、入口和测试驱动保持非模块边界；干净的 Debug/Release、增量构建、八套测试和直接消费者 `import` 编译均通过。
- [ ] `userdata/config/autoexec.cfg` 包含 `volume_wheel_step_percent`（默认 `2`，`0` 禁用）；修改后按该值生效，越界值归一化为 `0`～`100`。
- [ ] 鼠标悬停在静音按钮或音量滑块控件范围内滚动滚轮时，按配置步长增加/降低音量，并在 0%/100% 正确截断；外部空白不响应。
- [ ] 单击静音按钮时只切换 Windows 内置四档音量字形，不出现动画、高光、明暗、缩放、背景或边框变化；滚轮调节不受影响。
- [ ] 带封面文件能显示封面。
- [ ] 无封面文件显示回退。
- [ ] 启动阶段只读取已有封面缓存，不调用 Shell 缩略图；未缓存曲目保持回退且不写缓存。
- [ ] 新导入或用户主动选择时，缓存未命中可按原流程调用 Shell 并写入缓存。
- [ ] 有封面文件在导入或首次选择后生成 `cache/covers/<TrackID>`，重启后直接命中；无封面文件不生成缓存。
- [ ] 移除歌曲、清空音乐库和启动清理失联曲目会删除对应封面缓存；全目录孤儿扫描和源文件修改时间失效仍明确记录为后续工作。
- [ ] 浅色、深色、跟随系统及标题栏正常。
- [ ] 窄宽度和矮高度布局正常。
- [ ] 播放/暂停圆按钮仍为实心 `FontIcon`（`F5B0/F8AE`），四档音量图标使用 Windows 内置 `FontIcon` 字形直接切换，其余控制按钮保持官方 `SymbolIcon`。
- [ ] 搜索框保持当前标准 `AutoSuggestBox`。
- [ ] “设置”为主选项卡，“设置 → 外观/关于”层级与方向正确；设置层级侧栏无残留选中条。
- [ ] “设置 → 外观”的模式三项、系统透明效果门控、跟随系统与 36 个预设主题色均正常，并能跨重启恢复。
- [ ] 页面转场符合 7.13：`PageHost` 使用 `ContentControl` 和 `ContentThemeTransition`，偏移为 140/160/20 DIP；未重新引入 Storyboard 或 `TranslateTransform`；系统关闭动画时不播放；方案 B 未实现。
- [ ] 修改或调整后的右下角 Informational 提示框保持不透明主题背景。
- [ ] 当前预发布版本（alpha/beta/rc）在 Debug 与 Release 构建中均包含并显示水印，且不拦截界面操作。
- [ ] 稳定版本在 Debug 与 Release 构建中均不包含 `WatermarkOverlay` 类型与 XAML 编译产物，启动后不显示水印。
- [ ] `/p:EnableWatermark=true|false` 能够覆盖基于版本的自动判断。
- [ ] 关于页“在 Github 上查看”能打开默认浏览器访问项目仓库，且界面不显示 URL。
- [ ] `res/MicaTune.ico` 同时应用于可执行文件、窗口/任务栏、自定义标题栏、关于页、快捷方式和安装器。
- [ ] 便携 ZIP 包含完整自包含 .NET 运行时、README、项目许可和全部第三方声明。
- [ ] 便携 ZIP 包含 `MicaTune.ico`。
- [ ] 便携 ZIP 包含并可从解压目录加载 `MicaTune.Config.Native.dll` 与 `MicaTune.Storage.Native.dll`。
- [ ] 便携 ZIP 不含 PDB、`MicaTuneData`、`cache`、`userdata` 或封面缓存，且 SHA-256 校验文件匹配。
- [ ] 安装器从 `packaging/MicaTune.iss` 复制后编译，图标、注册项和版本元数据与当前源码一致。
- [ ] 安装器“选择安装位置”页显示默认未勾选的 Windows App SDK 许可确认；许可链接可打开完整文本，未勾选时不能继续，且安装器不写入扩展名默认值或 `UserChoice`。

---

_本手册应与源码同步维护。任何改变用户可见行为、持久化格式、依赖或设计取舍的改动，都应同时更新对应章节。_
