# ROCKNIX ARM64 首阶段暂缓依赖

本文记录 KrKr2 Next 移植到 ROCKNIX ARM64（SDL2 + Wayland + OpenGL ES）时，暂缓、替换和已恢复的第三方库。

## 已处理依赖

| 依赖 | 当前状态 |
| --- | --- |
| ANGLE | ROCKNIX 使用 SDL2 创建原生 EGL/GLES context，不再依赖 ANGLE |
| OpenCV | 通过 ROCKNIX vcpkg triplet 构建并保留，后续再评估轻量替代 |
| JXR / jxrlib | 已通过 ROCKNIX vcpkg triplet 构建并启用 |
| FFmpeg | 已适配 ROCKNIX sysroot 的 FFmpeg 7，恢复电影和通用音频解码；Linux 默认启用 `ENABLE_MOVIE` |

## 暂缓依赖

| 依赖 | 关联模块 | 暂缓原因 | 预期影响 | 后续处理 |
| --- | --- | --- | --- | --- |
| libgdiplus | `layerExDraw` 插件 | 当前 CMake 依赖 vcpkg 路径，Linux port 默认启用 X11，不适合首阶段纯 Wayland 目标 | 使用 `layerExDraw` 的游戏功能缺失；普通脚本、图像、音频和视频不受影响 | 将 `layerExDraw` 设为可选；后续改造为无 X11 构建或替换绘图实现 |
| Live2D Cubism Core | `krkrlive2d` 插件 | Linux ARM64 Core 为官方 experimental 二进制，需要接受专有许可证并手动放入，不能由普通 vcpkg 流程自动获取 | Live2D 模型无法显示；不使用 Live2D 的游戏不受影响 | 从官方 Cubism SDK for Native 获取 `experimental/linux/ARM64` 库并在真机验证后启用 |
| libbpg | BPG 图片加载 | 属于非主流图片格式，首阶段优先减少解码器和 FFmpeg 额外耦合 | 无法加载 BPG 图片；其他常用图片格式不受影响 | 将 BPG loader 设为可选，按游戏资源需求恢复 |

## 不应禁用的基础依赖

以下依赖属于首阶段基本运行能力，应优先使用 ROCKNIX sysroot 中的版本：

- SDL2
- EGL / OpenGL ES 2
- FFmpeg
- FreeType
- libjpeg-turbo、libpng、WebP
- zlib、lz4、zstd
- Ogg、Vorbis、Opus、OpusFile、OpenAL
- libarchive、libxml2
- fmt、oniguruma、tinyxml2

以下依赖虽然 ROCKNIX sysroot 当前未确认提供，但属于核心兼容能力，计划通过 ROCKNIX vcpkg triplet 补齐，而不是禁用：

- Boost（locale、iostreams、phoenix、spirit）
- spdlog
- Highway
- 7zip
- unrar
- uchardet
- minizip

## 首阶段目标

首阶段以运行不依赖特殊插件的普通 KiriKiri2 游戏为目标，至少覆盖：

- TJS/KAG 脚本执行
- XP3 和常见压缩资源读取
- PNG、JPEG、WebP、TLG 图片
- SDL2 音频输出
- FFmpeg 视频播放
- SDL2 Wayland 窗口、键盘、鼠标和手柄输入
- 原生 OpenGL ES 2 渲染

待基础版本稳定后，再根据实际游戏兼容性逐项恢复暂缓依赖。
