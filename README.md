# KrKr2-Next_fork2
[WIP] My second fork of KrKr2-Next, based on AveyondFly/KrKr2-Next  

## Based on branch  
* https://github.com/AveyondFly/KrKr2-Next/tree/c8c8766df5c64614fdd95c4846e44423f7536374  

## How to build for Ubuntu 25.04 in VMware
* sudo apt install git lftp gcc g++ make cmake gedit bison pkg-config 
* sudo apt install libsdl2-dev libboost-dev libboost-locale-dev libfmt-dev libspdlog-dev libonig-dev libuchardet-dev libunrar-dev libarchive-dev libminizip-dev libfreetype-dev libtinyxml2-dev libavutil-dev libavfilter-dev libavformat-dev libavcodec-dev libswscale-dev libswresample-dev libvorbis-dev libopus-dev libopusfile-dev libopenal-dev libwebp-dev libjxr-dev libopencv-dev libhwy-dev libboost-iostreams-dev libargparse-dev
* sudo apt install libturbojpeg0-dev 
* (x) sudo apt install libjpeg-dev 
* mkdir build
* cd build
* cmake ..
* make -j8
* make VERBOSE=1
```
./krkr2 `realpath ../data.xp3`
gdb --args ./krkr2 `realpath ../data.xp3`
```

## Cmake failed for Xubuntu 20.04  
* cmake failed, KrKr2-Next_fork2_v11_failed_xubuntu20.tar.gz  

## weibo record
```
AveyondFly/KrKr2-Next研究。我还在研究中，好像是kk大佬的修改版代码，我感觉好像不需要vcpkg就能编译，
用ubuntu 25.04尝试编译它，不过暂时看来需要改很多代码才行，因为里面涉及到很多depend库ubuntu
是没有的或者不兼容（例如ffmpeg），我尽量试试，实在不行可能要大幅度改动甚至移除一些depend
（虽然最后我也会这样做的，即便能编译）

AveyondFly/KrKr2-Next研究。大概可以编译出来了linux版（只是linux版，我是在ubuntu 25.04下编译），
不过因为我改了一些地方（ffmpeg以外），所以暂时还不能运行，如果我把libjpeg的链接问题解决了，
应该就可以跑起来了。表面上这个代码来源于reAAAq/KrKr2-Next，但改动很大，很有可能是接近于
xiaocongyu66/krkr2-tools，当然这个项目本身也是比较特别，可以单个拿出来研究，
有些功能和其他的区别还是比较大的，例如它可以输出crash的调用栈，即便没有gdb

AveyondFly/KrKr2-Next研究。最终话，如果libjpeg和libturbojpeg有链接错误（出现在LoadJPEG.cpp），
则链接so文件完整路径名即可（我写在CMakeList.txt里面，用完整路径，可以去掉后面的版本号，
直接libjpeg.so和libturbojpeg.so的完整路径即可），我有时间放到gh上，
因为我可能以后会改成makefile编译和去掉一些depend库，但现在还没做，
所以不在fork修改，而是另外建一个仓库，但目前没有对代码做很大的修改
```

======

## Original README

<p align="center">
  <h1 align="center">KrKr2 Next</h1>
  <p align="center">基于 Flutter 重构的下一代 KiriKiri2 跨平台模拟器</p>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-In%20Development-orange" alt="Status">
  <img src="https://img.shields.io/badge/engine-KiriKiri2-blue" alt="Engine">
  <img src="https://img.shields.io/badge/framework-Flutter-02569B" alt="Flutter">
  <img src="https://img.shields.io/badge/graphics-ANGLE-red" alt="ANGLE">
  <img src="https://img.shields.io/badge/license-GPL--3.0-blue" alt="License">
</p>

---

**语言 / Language**: 中文 | [English](README_EN.md)

> 🙏 本项目基于 [krkr2](https://github.com/2468785842/krkr2) 重构，感谢原作者的贡献。

## 简介

**KrKr2 Next** 是 [KiriKiri2 (吉里吉里2)](https://zh.wikipedia.org/wiki/%E5%90%89%E9%87%8C%E5%90%89%E9%87%8C2) 视觉小说引擎的现代化跨平台运行环境。它完全兼容原版游戏脚本，使用现代图形接口进行硬件加速渲染，并在渲染性能和脚本执行效率上做了大量优化。基于 Flutter 构建统一的跨平台界面，支持 macOS · iOS · Windows · Linux · Android 五大平台。

下图为当前在 macOS 上通过 Metal 后端运行的实际效果：

<p align="center">
  <img src="doc/1.png" alt="macOS Metal 后端运行截图" width="800">
</p>

## 架构

<p align="center">
  <img src="doc/architecture.png" alt="技术架构图" width="700">
</p>

**渲染管线**：引擎通过 ANGLE 的 EGL Pbuffer Surface 进行离屏渲染（OpenGL ES 2.0），渲染结果通过平台原生纹理共享机制（macOS → IOSurface、Windows → D3D11 Texture、Linux → DMA-BUF）零拷贝传递给 Flutter Texture Widget 显示。


## 开发进度

> ⚠️ 本项目处于活跃开发阶段，尚未发布稳定版本。macOS 平台进度领先。

| 模块 | 状态 | 说明 |
|------|------|------|
| C++ 引擎核心编译 | ✅ 完成 | KiriKiri2 核心引擎全平台可编译 |
| ANGLE 渲染层迁移 | ✅ 基本完成 | 替代原 Cocos2d-x + GLFW 渲染管线，使用 EGL/GLES 离屏渲染 |
| engine_api 桥接层 | ✅ 完成 | 导出 `engine_create` / `engine_tick` / `engine_destroy` 等 C API |
| Flutter Plugin | ✅ 基本完成 | Platform Channel 通信、Texture 纹理桥接 |
| Texture 零拷贝渲染 | ✅ 基本完成 | 通过平台原生纹理共享机制零拷贝传递引擎渲染帧到 Flutter |
| Flutter 调试 UI | ✅ 基本完成 | FPS 控制、引擎生命周期管理、渲染状态监控 |
| 输入事件转发 | ✅ 基本完成 | 鼠标 / 触控事件坐标映射转发到引擎 |
| 引擎性能优化 | 🔨 进行中 | SIMD 像素混合、GPU 合成管线、VM 解释器优化等 |
| 游戏兼容性优化 | 🔨 进行中 | 补全解析引擎、添加插件，阶段目标与 Z 大闭源版兼容性持平 |
| 原有 krkr2 模拟器功能移植 | 📋 规划中 | 将原有 krkr2 模拟器功能逐步移植到新架构 |

## 平台支持状态

| 平台 | 状态 | 图形后端 | 纹理共享机制 |
|------|------|----------|-------------|
| macOS | ✅ 基本完成 | Metal | IOSurface |
| iOS | 🔨 流程打通，正在优化和修复 OpenGL 渲染 | Metal | IOSurface |
| Windows | 📋 计划中 | Direct3D 11 | D3D11 Texture |
| Linux | 📋 计划中 | Vulkan / Desktop GL | DMA-BUF |
| Android | 🔨 流程跑通，优化中 | OpenGL ES / Vulkan | HardwareBuffer |

## 引擎性能优化

| 优先级 | 任务 | 状态 |
|--------|------|------|
| P0 | 像素混合 SIMD 化 ([Highway](https://github.com/google/highway)) | ✅ 完成 |
| P0 | 全 GPU 合成渲染管线 | 🔨 进行中 |
| P0 | TJS2 VM 解释器优化 (computed goto) | 📋 计划中 |
## 许可证

本项目基于 GNU General Public License v3.0 (GPL-3.0) 开源，详见 [LICENSE](./LICENSE)。
