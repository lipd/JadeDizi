# 竹影 · Jade Dizi

## 1.1.0

### 简体中文

- 新增 Windows 10 / 11 x64 独立版和 VST3。独立版可选择音频输出和 MIDI 输入，录制或导入 MIDI，导出 24 位立体声 WAV。
- Mac 独立版新增「演奏 → 输出」。macOS 12 及以上版本可选 PKG 安装或 DMG 手动复制。两者均为已签名、经 Apple 公证的双架构版本。
- 沿用 1.0.0 的音源参数、预设和插件标识。升级时每种格式只保留一份，再用工程副本检查音色和自动化。
- 新增 Linux x86_64 和 aarch64 静态命令行渲染器构建脚本。

### English

- Added a standalone app and VST3 for Windows 10 / 11 x64. Select an audio output and MIDI input, record or import MIDI, and export 24-bit stereo WAV files.
- Added Play → Output on Mac. Choose the PKG installer or the manual DMG for macOS 12 or later. Both universal packages carry Developer ID signatures and Apple notarization.
- Kept the parameters, presets and plug-in IDs from 1.0.0. Keep one copy per format and check sounds and automation in a copy of your project.
- Added a build script for static Linux command-line renderers on x86_64 and aarch64.

### 日本語

Windows x64 向けの単体アプリと VST3 を追加しました。Mac では出力機器を選べます。PKG と DMG は署名・公証済みです。1.0.0 と同じプラグイン ID を使うため、各形式を 1 つだけ残してください。

### 한국어

Windows x64용 독립 실행 앱과 VST3를 추가했습니다. Mac에서는 출력 장치를 선택할 수 있습니다. PKG와 DMG는 서명과 공증을 받았습니다. 1.0.0과 플러그인 ID가 같으므로 형식마다 하나만 남기세요.

## 1.0.0

### 简体中文

首个公开版本。竹影通过气流、笛膜和笛管的实时物理建模合成竹笛声。

- 支持 macOS 独立版、AUv2 和 VST3。C++17 引擎及命令行渲染器也支持 Linux。
- 提供 25 个笛调、12 组音色和 24 种奏法。可用电脑键盘或 MIDI 控制器演奏。
- 独立版可导入和录制 MIDI，导出立体声 WAV。可选小厅或音乐厅声场。
- 界面支持简体中文、英语、日语和韩语。内置试听仅包含单音和奏法测试。

### English

First public release. Jade Dizi synthesizes a bamboo flute by modeling the air jet, membrane and bore in real time.

- The standalone app, AUv2 and VST3 run on macOS. The C++17 engine and command-line renderer also run on Linux.
- Play 25 flute keys, 12 sounds and 24 techniques with a computer keyboard or MIDI controller.
- Import or record MIDI in the app and export stereo WAV with optional chamber or concert hall acoustics.
- Choose Simplified Chinese, English, Japanese or Korean. Built-in previews cover single notes and playing techniques.

### 日本語

初の公開版です。気流、笛膜、管内の振動をリアルタイムで計算し、中国の竹笛の音を合成します。

- macOS 向けの単体アプリ、AUv2、VST3 を収録。C++17 エンジンとコマンドライン版は Linux にも対応しています。
- 25 種類の調子、12 音色、24 奏法から選び、パソコンのキーボードや MIDI コントローラーで演奏できます。
- 単体アプリでは MIDI の読み込みと録音、ステレオ WAV の書き出しが可能です。小ホールやコンサートホールの響きも選べます。
- 簡体字中国語、英語、日本語、韓国語に対応。内蔵の試奏は単音と奏法の確認用です。

### 한국어

첫 공개 버전입니다. 공기 흐름과 청막, 관의 진동을 실시간으로 계산해 중국 대나무 피리 소리를 만듭니다.

- macOS용 독립 실행 앱과 AUv2, VST3 플러그인을 제공합니다. C++17 엔진과 명령줄 렌더러는 Linux에서도 작동합니다.
- 25가지 조성, 12가지 음색, 24가지 주법을 선택해 컴퓨터 키보드나 MIDI 컨트롤러로 연주할 수 있습니다.
- 앱에서 MIDI를 불러오거나 녹음하고 스테레오 WAV로 내보낼 수 있습니다. 소규모 홀과 콘서트홀의 울림도 선택할 수 있습니다.
- 중국어 간체, 영어, 일본어, 한국어를 지원합니다. 내장 미리 듣기는 단음과 주법 확인용입니다.

[MIT](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
