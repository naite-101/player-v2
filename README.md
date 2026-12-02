# 简易音视频播放器 🎵

一个基于 Qt 5（C++）和 FFmpeg 的简易音视频播放器，支持本地视频播放、播放/暂停、音量调节和全屏切换，是边做边学 Qt 与音视频基础的项目。

## ✨ 项目简介

本项目从零开始搭建：Qt 负责界面和声音输出，FFmpeg 负责音视频解码。界面用 Qt Designer 拖拽设计，代码按 core / ui / demos 分层——core 放解码器，ui 放主窗口逻辑，demos 放学习用的演示代码。播放时以音频时钟为基准做音视频同步，画面会随窗口大小自适应缩放。项目仍在持续完善中，欢迎交流。

## 🔧 技术栈

- 开发语言：C++（C++11）
- 界面框架：Qt 5（Widgets、Multimedia）
- 解码库：FFmpeg 4.x（libavformat、libavcodec、libavutil、libswscale、libswresample）
- 构建工具：CMake 3.5+（配合 Qt Creator 使用）
- 开发环境：Linux 虚拟机

## 🎯 当前功能

- 打开本地视频文件（mp4 / mkv / avi 等）
- 播放 / 暂停、停止
- 音量滑条调节
- 双击视频区域进入全屏，按 Esc 退出全屏
- 基于音频时钟的音视频同步
- 窗口缩放时画面自适应显示

## 📋 后续计划

- 进度条显示与拖动跳转
- 倍速播放
- 播放列表
- 更多格式及字幕支持

## 🚀 编译与运行

环境依赖（请先安装以下软件）：

- Qt 5（Widgets、Multimedia 模块）
- FFmpeg 4.x 开发库
- CMake 3.5+ 与 pkg-config

克隆仓库：

```bash
git clone https://github.com/naite-101/player-v2.git
```

编译运行：

```bash
cd player-v2/player
cmake .
make
./player
```

也可以直接用 Qt Creator 打开 `player/CMakeLists.txt`，点击构建并运行。

## 📁 项目结构

```
player-v2/
├── player/
│   ├── core/     # 音视频解码器（VideoDecoder / AudioDecoder）
│   ├── ui/       # 主窗口界面与逻辑（mainwindow）
│   ├── demos/    # 学习用的流处理演示代码
│   └── CMakeLists.txt
└── README.md
```
