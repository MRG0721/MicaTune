# MicaTune

一个使用 WinUI 3 / C# 前端与 C++20 配置/存储原生模块实现的 Windows 本地音频播放器，目的是尽可能融入到 Fluent Design 2 里，就像系统组件一样自然。

当前版本：`0.1.0-beta.5`（Beta 测试阶段）。

## 当前功能

目前功能尚不完善，现已冻结功能更新，该状态将维持至 0.1.0 正式版本发布，包括但不限于歌单、歌词等高级功能将在后续版本陆续加入。
0.1.0-beta.5 延续 Beta 起始快照的功能集，在 Beta.4 基础上补充文件关联、命令行文件打开、单实例激活和 Inno Setup 分发所需注册。当前 Beta 迭代聚焦缺陷修复、稳定性、低风险优化和内部整理，不改变 CFG schema、默认值或播放规则，也不在 `0.1.0` 的 Beta 阶段启动 C++ AppCore 或播放引擎迁移。当前运行数据采用带 `version` 头的 CFG；旧版根目录布局、旧 JSON 和旧 schema 文件均不会被读取。

使用的是 MediaPlayer，实际解码仍由本机 Windows 媒体组件决定。当前只按 [Microsoft Learn《Supported codecs》](https://learn.microsoft.com/en-us/windows/apps/develop/media-authoring-processing/supported-codecs) 中 Windows 随附音频格式表硬性放行 `.mp3`、`.flac`、`.wav`、`.m4a` 和 `.aac`，不探测设备额外安装的编解码器，也不按设备能力动态放行其他格式。

`.ogg` 和 `.opus` 不在该支持表中，当前会被新增导入与文件夹扫描拒绝；旧曲库中已有的对应条目会在启动恢复时移除，同时删除对应封面缓存，但不会删除源音频文件。

应用以单实例运行。通过命令行、文件关联或安装器注册的“打开方式”传入受支持的音频文件路径时，MicaTune 会将文件加入音乐库并立即播放。安装器只注册 Open With 与 Capabilities，不强制覆盖 Windows 默认应用；用户可以在 Windows“默认应用”设置中选择 MicaTune。

## 应用数据与缓存

应用首次启动后会自动创建结构化的数据目录，默认位于 `%LocalAppData%\MicaTune`；如果该位置不可写，会回退到可执行文件旁的 `MicaTuneData`，再回退到 `%TEMP%\MicaTune`。

```text
MicaTune/
├─ cache/
│  ├─ micatune.log
│  ├─ playback-states.cfg
│  └─ covers/
└─ userdata/
   ├─ config/
   │  └─ autoexec.cfg
   └─ playlists/
      └─ library.cfg
```

`cache` 保存日志、播放状态缓存与按十进制 Track ID 命名的封面缓存；`userdata` 保存用户偏好设置与音乐库。配置文件使用带 `version` 头的 UTF-8/LF CFG 格式，由 C++20 原生 Parser/Serializer 和事务存储模块持久化；曲库文件当前为 `library.cfg v2`。

旧版结构化 JSON 与 `library.cfg v1` 会被保留但不会读取或迁移；对应 CFG 不存在时会直接创建当前版本的默认文件。移除歌曲或清空音乐库会删除对应的封面缓存，但不会删除源音乐文件。

## 便携版分发

自包含便携 ZIP 解压后请保留全部文件并运行 `MicaTune.exe`，不要只复制单独的 EXE。

## 可支持运行的最低环境要求

- **操作系统**：Windows 10 版本 2004（OS Build 19041）或更高版本
- **处理器架构**：x64；当前版本不支持 x86 或 ARM64
- **运行时**：自包含便携 ZIP 已内置 .NET 11 Runtime（x64），无需单独安装；直接运行框架依赖构建时需安装 Microsoft .NET 11 Runtime（x64）
- **Windows App SDK Runtime**：无需单独安装，已随应用自包含分发
- **图形外观**：Windows 11 提供完整的 Fluent / Mica 效果；Windows 10 上继续保留“透明效果”开关与纯色回退，实际背景材质由系统与 Windows App SDK 决定

## 许可证

MicaTune 源代码的原创部分采用 [Apache License 2.0](LICENSE)，项目归属与第三方组件范围见 [NOTICE](NOTICE)。

随应用分发的第三方组件（包括自包含发布中的 .NET Runtime）继续适用各自的许可证，不因本项目采用 Apache-2.0 而重新许可。组件清单和原始许可证文本位于 [THIRD-PARTY-NOTICES/README.md](THIRD-PARTY-NOTICES/README.md) 与 `THIRD-PARTY-NOTICES/` 目录。

Release 构建会将 `LICENSE`、`NOTICE` 和 `THIRD-PARTY-NOTICES/` 一并复制到可执行文件目录。Microsoft、Windows、WinUI 和 Windows App SDK 是 Microsoft Corporation 的商标或产品名称；本项目与 Microsoft 不存在隶属、赞助或官方背书关系。

应用内的“关于 → 开放源代码许可”页也内嵌了完整许可与声明文本，可离线逐项查看，不依赖发布目录中的外部文件或网络连接。
