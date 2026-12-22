# 竹影 · Jade Dizi

**简体中文** · [English](docs/i18n/README.en.md) · [日本語](docs/i18n/README.ja.md) · [한국어](docs/i18n/README.ko.md)

竹影是一款单声部竹笛物理建模音源，提供 **25 个笛调、12 组音色和 24 种奏法**。

## 下载 1.1.0

| 系统 | 下载 | 内容与签名 |
|---|---|---|
| macOS 12 及以上，Apple 芯片与 Intel | [PKG（推荐）](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.pkg) · [DMG（手动）](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.dmg) | 独立版、AUv2、VST® 3，已签名并经 Apple 公证 |
| Windows 10 / 11 x64 | [ZIP 便携版](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-Windows-x64.zip) | 独立版、VST3，未签名。Windows 11 已测，Windows 10 未测 |

[Mac 安装与升级](docs/Mac.md) · [Windows 安装指南](docs/Windows.md) · [最新发行版](https://github.com/lipd/JadeDizi/releases/latest)

运行前请核对 [SHA-256 校验值](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/SHA256SUMS)，保留系统安全检查。

## 开始演奏

打开**独立版**，选好音频输出，按**空格**试听。退出前请把录音逐条存为 MIDI。

- **连奏**　选「自然」，按住 `A` 再按 `S`。
- **加花**　长音中按住 ⌥（macOS）或 Alt（Windows）点「指颤」。按住同一个键点「自然」可回到直音。
- **双吐**　点顶部音色名，选「05 快速双吐」，按住一个音听连续双吐。

**插件**　在乐器轨上加载 Jade Dizi。音频和 MIDI 设置、播放、录制、导出都在宿主中完成。

![竹影音源面板](Resources/Panel.png)

<details>
<summary>独立版操作与快捷键（macOS / Windows）</summary>

| 操作 | macOS | Windows |
|---|---|---|
| 选择音频输出 | 菜单栏「演奏 → 输出」 | 键盘下方的「输出」菜单 |
| 选择 MIDI 输入 | 底部「导入 MIDI」左侧的菜单 | 底部「输出」右侧的菜单 |
| 试听曲笛 C5、梆笛 G5 | ⌘1、⌘2 | 在左下角选单音，再点「播放」 |
| 打开 MIDI | ⌘O，可选单个通道或合并 | Ctrl+O，合并所有通道 |
| 播放或停止 | ⌘P | Ctrl+P |
| 立即静音 | ⌘. | Esc |
| 开始或结束 MIDI 录制 | ⌘R | Ctrl+R |
| 保存 MIDI | ⌘E | Ctrl+E |
| 导出 WAV | ⌘S | Ctrl+S |

**回放**　Windows 只能从头播放。macOS 导入或录制 MIDI 后，点音高时间轴可从附近的音头播放，选回内置单音即可收起。至少有两个有效段落标记时，可用段落菜单或 ⌘[、⌘] 跳转。

- 点击琴键或笛身上的指孔，也可以用电脑键盘 `A W S E D F T G Y H U J K O L P ;` 演奏。按 `Z` 降低一个八度，按 `X` 升高一个八度。按住 Shift 强奏，按住 ⌥（macOS）或 Alt（Windows）弱奏。
- 点击奏法按钮切换奏法。键盘数字行 `1` 到 `9` 依次选择自然、指颤、叠音、气震、打音、剁音、花舌、单吐、连滑。`0`、`-`、`=` 分别选择赠音、双吐、三吐。
- 按 `/` 打开笛调菜单，按 `,` 降低半音，按 `.` 升高半音。在 macOS 上，休止时按 ⌥ 空格可吸气，按 ⌘D 可开关混响。
- 上下拖动旋钮调节，按住 Shift 微调，双击复位。点「演奏细节」调整指法、舌头、气流和拾音角度。

**语言**　macOS 点左上角的地球图标，Windows 点顶部的语言按钮。可跟随系统或选择简体中文、英语、日语、韩语。独立版记住选择，插件仅在当前编辑器生效。宿主自动化参数名保持英文。

</details>

<details>
<summary>12 组音色与笛调选择</summary>

点顶部音色名或两侧箭头切换预设。要保留笛调，切换时按住 ⌥（macOS）或 Alt（Windows）。修改后，macOS 显示金色圆点，Windows 在没有匹配的预设时显示「自定义音色」。

| 音色 | 默认笛调 | 听感 |
|---|---|---|
| 01 自然均衡 | D 调曲笛 | 气声和笛膜声比较均衡，适合先听整体效果 |
| 02 清脆明亮 | G 调梆笛 | 笛膜绷得较紧，高频明亮 |
| 03 低沉浑厚 | 低音 G 调大笛 | 声音厚实，气震较慢 |
| 04 干声 | D 调曲笛 | 关闭混响，便于在宿主里单独加效果 |
| 05 快速双吐 | G 调梆笛 | 按住一个音即可听到连续双吐 |
| 06 轻吹带气声 | D 调曲笛 | 吹气较轻，气流声更明显 |
| 07 圆润饱满 | C 调曲笛 | 起音柔和，长音饱满 |
| 08 起音干脆 | G 调梆笛 | 吐音力度较大，音头清晰 |
| 09 清透柔和 | G 调梆笛 | 笛膜声较轻，音色更柔和 |
| 10 笛膜声突出 | C 调曲笛 | 笛膜振动较强，长音中也能听见膜鸣 |
| 11 温暖悠扬 | C 调曲笛 | 气震舒缓，余音较长 |
| 12 穿透力强 | G 调梆笛 | 高频突出，混响较少 |

独立版的两个内置单音使用音色 07 和 08，并关闭风门气声。改动后，macOS 可在音色菜单底部选「恢复单音试听设置」。Windows 可在左下角的曲目菜单重选该单音。

点击笛身下方的调名，按第三孔音从 C4 到 C6 逐半音选笛。换笛会改变笛管响应、指法和膜鸣。相同的 MIDI 音符仍按原来的音高发声。点击「参考音域」将键盘定位到当前笛子的音区。琴键上的圆点标记筒音。

</details>

<details>
<summary>24 种 MIDI 奏法与控制器</summary>

实音范围为 **MIDI 48 至 108**（C3 至 C8，C4 = 60）。先发送力度大于 0 的奏法键，再发送实音。奏法键本身无声，松开后选择仍然生效。发送 24 恢复自然吹奏。要在一个长音中间加入指颤，发送 `CC28 = 28`，再发送 `CC28 = 0` 恢复直音。

| MIDI | 奏法 | MIDI | 奏法 | MIDI | 奏法 |
|---:|---|---:|---|---:|---|
| 24 | 自然 | 32 | 下滑 | 40 | 剁音 |
| 25 | 单吐 | 33 | 超吹 | 41 | 气震 |
| 26 | 双吐 | 34 | 三吐 | 42 | 指震 |
| 27 | 花舌 | 35 | 半音颤 | 43 | 半叠 |
| 28 | 指颤 | 36 | 叠音 | 44 | 后花舌 |
| 29 | 打音 | 37 | 上历 | 45 | 连滑 |
| 30 | 倚音 | 38 | 下历 | 46 | 宽颤 |
| 31 | 上滑 | 39 | 赠音 | 47 | 回滑 |

每个旋律声部用一个插件实例。在宿主中选音色或加载[预设](Presets)，保留奏法键、弯音与控制器的时序。独立版和命令行可读取 MIDI 内的音色设置。详见 [MIDI 控制器表](docs/MIDI.md)。

</details>

## 开发

[macOS 源码构建](CONTRIBUTING.md#macos) · [Windows x64 源码构建](CONTRIBUTING.md#windows-x64) · [Linux 渲染器](docs/Linux.md) · [C++ 与声学模型](docs/Engine.md) · [测试与兼容性](CONTRIBUTING.md) · [版本记录](CHANGELOG.md)

<details>
<summary>在命令行渲染单音（macOS / Linux）</summary>

在 macOS 或 Linux 上，安装支持 C++17 的编译器和 GNU Make。在项目根目录运行以下命令。

```sh
make -j2 tone render
Build/jade-render Build/Tones/tone-00.mid Build/tone-hall.wav --stage hall
```

第一条命令在 `Build/Tones/` 生成单音 MIDI 和干声 WAV。第二条把同一音符渲染到音乐厅。两份 WAV 都是 48 kHz、24 位立体声。

- `make tones` 生成 24 组奏法测试，编号 00–23 对应 MIDI 奏法键 24–47。
- `make pipes` 用音色 04 生成 25 支笛子的第三孔音。`--pipe D5` 选择 D 调曲笛，`Build/jade-render --list` 列出所有笛调。
- 单音测试默认关闭风门气声。用 `--param 5=1` 恢复完整气声。在宿主中保留 CC12 和 CC115。

</details>

## 许可

自有代码、预设、测试和文档采用 [MIT](LICENSE) 许可。再分发时请保留版权和许可声明。VST3 接口和运行库见[第三方声明](THIRD_PARTY_NOTICES.md)。导入的 MIDI 及乐曲由各自的权利人决定使用条件。

VST 是 Steinberg Media Technologies GmbH 的注册商标。
