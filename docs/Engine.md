# C++ 接入与实现

[返回首页](../README.md) · [MIDI 对照表](MIDI.md)

## 嵌入合成器

引擎使用 C++17 标准库。把 `Source/Engine` 加入头文件路径，编译 `Source/Engine/Dizi.cpp`。每条独立声部使用一个 `jade::Dizi` 实例。下面的例子用 48 kHz 生成一个指颤长音，并让尾音自然衰减。

```cpp
#include "Dizi.h"
#include <array>

int main() {
    jade::Dizi flute;
    flute.prepare(48000);
    flute.setParameter(jade::Body, 3);     // C 调曲笛
    flute.midi(0xb0, jade::kExcitationCC, 47);  // 保留笛管与笛膜激励
    flute.setParameter(jade::Air, 0.f);          // 关闭风门气声
    flute.midi(0x90, 28, 96);              // 指颤
    flute.midi(0x80, 28, 0);
    flute.midi(0x90, 76, 88);              // E5

    std::array<float, 480> left{}, right{};
    for (int block = 0; block < 350; ++block) {
        if (block == 100)
            flute.midi(0x80, 76, 0);       // 1 秒后松键
        flute.render(left.data(), right.data(), 480);
        // 将两个非交错的浮点缓冲区交给宿主。
    }
}
```

- 在开始处理音频前调用 `prepare`。更换采样率前先停用该实例。支持 22,050 至 192,000 Hz。
- 让一个音频线程拥有运行中的实例。将界面和 MIDI 输入排队，在音频线程上调用 `midi`、`setParameter` 与 `render`。跨线程显示使用独立快照。
- `render` 填写两个浮点缓冲区。块中有事件时，先渲染到事件所在的采样点，按顺序发送同一时刻的消息，再继续渲染余下的帧。不要把所有事件提前到块首。
- `getParameter` 返回基础旋钮值。`controller` 返回当前 MIDI 覆盖值，负数表示沿用基础值。`reset` 清除发声和控制器状态，保留基础参数。
- 需要文件读写时，再编译 `Source/IO/Sequence.cpp` 和 `Source/IO/Wav.cpp`。在后台线程使用 [Sequence.h](../Source/IO/Sequence.h) 中的 `loadMidi`、`saveMidi`、`renderWav`。

## 选择管调

`pipeForBase` 接收筒音 MIDI 编号，范围为 55 至 79。函数把超出范围的编号限制在两端。下面选用 F 调梆笛，筒音为 C5。请在同一个采样点设置两个参数，然后再发送音符。

```cpp
const auto pipe = jade::pipeForBase(72);
flute.setParameter(jade::Body, pipe.body);
flute.setParameter(jade::PipeShift, pipe.shift);
```

四个原始笛身提供参照。模型根据筒音计算基频、指孔相对位置和音区，在大笛、曲笛和梆笛之间平滑插值。两端保留最近参照的明暗系数，继续按管长计算开孔响应和超吹。小厅与音乐厅使用相同的管调缩放声源间距。新增调门由模型推算，未逐支实测。

## 发声路径

```mermaid
flowchart LR
    A["MIDI、键盘与宿主自动化"] --> B["按键与控制器状态"]
    B --> C["奏法、指法与气压"]
    C --> D["气流、笛管与笛膜"]
    C --> E["换气"]
    D --> F["辐射与干声"]
    E --> F
    F --> G["实时混响"]
    F --> H["离线小厅或音乐厅"]
    G --> I["立体声输出"]
    H --> I
```

[Dizi.cpp](../Source/Engine/Dizi.cpp) 负责音符切换、控制周期和音频分块。[PerformanceState.h](../Source/Engine/PerformanceState.h) 保存按键顺序和控制器状态。[Dsp.h](../Source/Engine/Dsp.h) 提供滤波器、振动模式和确定性的随机源。

1. [Articulation.h](../Source/Engine/Articulation.h) 把奏法转换为随时间变化的开孔、气压、吐音和音高。保持按键的顺序决定连奏与回到前一音的方式。
2. [Pipe.h](../Source/Engine/Pipe.h) 在笛管振动、非线性气流与笛膜之间交换压力和速度。膜片使用含三次刚度项的振子。非线性部分提高内部采样率，随后低通滤波并降采样。
3. [Voicing.h](../Source/Engine/Voicing.h) 用谐波阶数的幂律衰减、高频损耗和两组宽共振峰描述频谱包络。音区和笛膜振动强度连续改变包络。[Radiation.h](../Source/Engine/Radiation.h) 跟踪各阶的实际能量，在基音和最多 21 个上方分音上调节增益与相位。声源来自实时振动。
4. [Jet.h](../Source/Engine/Jet.h) 计算快速吐音的压力变化。[Port.h](../Source/Engine/Port.h) 模拟手指开合造成的侧孔负载。[Rebound.h](../Source/Engine/Rebound.h) 计算花舌的压力脉冲和口腔反射。[Inbreath.h](../Source/Engine/Inbreath.h) 管理换气包络和噪声，借助 [Intake.h](../Source/Engine/Intake.h) 中的等效腔长确定共振峰。
5. [Studio.h](../Source/Engine/Studio.h) 使用八路延迟网络处理实时混响。离线小厅和音乐厅模式将干声送入 [Stage.h](../Source/IO/Stage.h)，分别计算吹口、膜孔和指孔到左右话筒的路径、反射和尾响。

启用 CC115 后，气声旋钮只调节直接辐射的气流声，包括起音、花舌和收音处的风噪。笛管振动和笛膜摩擦仍使用原来的气流激励与随机序列。两路增益在控制周期内平滑变化。切换单音时，独立版重置 MIDI 状态，并加载对应的曲笛或梆笛音色。

模型用有限数量的振动模式近似真实竹笛。改变包络时，先检查长音音准、换音区时的亮度和滑音连续性，再用 `make tones` 比较不同笛身和奏法的动态。

[Recital.h](../Source/Engine/Recital.h) 提供可选的分音响应修正。两组静态增益表按音高插值，分别对应长管和短管。CC107 控制混合量。CC108 到 113 可以连续调整响应。各路先做时间平滑，避免阶跃。所有分音都来自引擎的实时振动。初始化或发送 CC121 后，这组控制返回默认值。

## 宿主接入

独立版、AUv2 和 VST® 3 插件使用同一引擎。

| 入口 | 职责 |
|---|---|
| [Live.h](../Source/Standalone/Live.h) | 处理 CoreMIDI 时间戳、独立版录音和演奏队列 |
| [AUPlugin.cpp](../Source/AU/AUPlugin.cpp) | AUv2 音频、MIDI、自动化和 JD01 / JD02 预设 |
| [VST3.mm](../Source/VST3/VST3.mm) | VST3 事件、参数队列、程序与编辑器 |
| [AUQueue.h](../Source/AU/AUQueue.h) | 多个生产者写入 MIDI 和自动化，音频线程按顺序取出事件 |
| [AUState.h](../Source/AU/AUState.h)、[VstState.h](../Source/VST3/VstState.h) | 读取并校验宿主预设，校验通过后再更新音源 |
| [Panel.mm](../Source/UI/Panel.mm) | 三种界面共用的 AppKit 面板 |
| [PanelLayout.h](../Source/UI/PanelLayout.h)、[Artwork.h](../Source/UI/Artwork.h) | 控件位置、点击范围和面板绘制 |
| [App.mm](../Source/Standalone/App.mm)、[Transport.mm](../Source/Standalone/Transport.mm)、[PhraseView.mm](../Source/Standalone/PhraseView.mm) | 独立版窗口、播放栏和 MIDI 音高时间轴 |
| [Render.cpp](../Source/CLI/Render.cpp) | 命令行参数、通道选择和离线输出 |

AU 写入含 19 个参数的 JD02，兼容旧的 15 参数和 18 参数 JD01。VST3 写入 184 字节的 JDV2 版本 2，同时读取旧版 176 字节记录。加载旧状态时，新增的 `PipeShift` 取中性值 7，原有预设和旁通状态保持不变。请用新版打开含新管调的项目。

[Controls.h](../Source/Engine/Controls.h) 定义参数、预设和奏法编号。[VstBindings.h](../Source/VST3/VstBindings.h) 保存宿主可见的 ID。变更前请阅读[兼容性检查](../CONTRIBUTING.md)。

## 界面语言

[Localization.h](../Source/UI/Localization.h) 从当前应用或插件自己的资源目录读取 `Localizable.strings`。在系统语言偏好中，选择第一种支持的语言。中文使用简体字。没有匹配项时显示英文。独立版将选择保存在本应用的偏好设置中。插件把选择保存在当前编辑器内，关闭编辑器后不写入 DAW 或工程文件。切换语言不发送 MIDI、参数或自动化事件。

面板的名称按音色槽、MIDI 奏法键和控制器编号查找。独立版的两个试听菜单项用编号选择单音。导入文件的名称和原始段落标记保持不变。宿主参数和程序名称保持英文。命令行帮助和引擎开发文档使用中文。

VST 是 Steinberg Media Technologies GmbH 的注册商标。
