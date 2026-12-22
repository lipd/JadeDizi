# 竹影 · Linux 命令行渲染器

从源码运行 `Tools/linux.py` 可构建静态链接的 C++17 引擎和 MIDI 转 WAV 工具。Linux 暂无独立图形界面或插件。解压生成的 Linux 包后，在包内运行下列命令。输出文件应使用新名称。

```sh
uname -m
./$(uname -m)/jade-render --list
./$(uname -m)/jade-render input.mid output.wav --stage hall
```

支持 aarch64 和 x86_64。输出默认为 48 kHz、24 位立体声。省略 `--stage hall` 可保留音源内部混响。可用 `--preset 7` 指定音色，用 `--pipe C5` 指定笛调。每次演奏一个声部。文件名按 UTF-8 处理。

从源码构建需要 GNU Make 和 C++17 编译器。在源码根目录运行 `make -j2 render tone`，再运行 `Build/jade-render Build/Tones/tone-00.mid Build/hall.wav --stage hall`。无需安装系统插件。

To render an isolated note, run the build commands above in the source tree. The optional archive built by `Tools/linux.py` has two architectures. Run the executable matching `uname -m`. Use a new output filename. Omit the stage option to keep internal reverb. The CLI has no audio or MIDI device dependency.
