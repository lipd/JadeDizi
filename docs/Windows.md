# 竹影 · Jade Dizi 1.1.0 | Windows x64

适用于 Windows 10 / 11 x64。独立版和 VST3 均未签名。请保留系统安全检查。在下载目录打开 PowerShell，运行以下命令，将结果与 [SHA256SUMS](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/SHA256SUMS) 中的 ZIP 条目比较。若不一致，请勿运行。

```powershell
Get-FileHash -Algorithm SHA256 '.\JadeDizi-1.1.0-Windows-x64.zip'
```

将 `JadeDizi-1.1.0-Windows-x64.zip` 全部解压到新的可写目录。进入 `JadeDizi-1.1.0-Windows-x64` 文件夹。请勿在压缩包内直接运行程序。虚拟音频测试无法验证实体设备的延迟或连续播放效果。

## 在宿主中使用 VST3

1. 保存工程并退出宿主。旧版使用相同插件 ID。先把旧插件移至扫描目录之外，改名或移入子文件夹仍可能造成冲突。
2. 将整个 `Jade Dizi.vst3` 文件夹复制到 `C:\Program Files\Common Files\VST3`。写入此处可能需要管理员权限。保留内部目录和许可文件。不要只复制同名二进制文件。
3. 重启宿主并重新扫描。在乐器轨加载 Jade Dizi，按需导入 `Presets\VST3` 里的预设。宿主管理音频和 MIDI 路由。每种格式只保留一份，先用工程副本验证音色和自动化。

## 试用独立版

1. 双击 `Jade Dizi.exe`。在面板下方选择音频输出和 MIDI 输入。默认使用系统输出，MIDI 输入初始关闭。切换输出会停止回放。
2. 按空格试听当前奏法，或在左下角选择曲笛 C5、梆笛 G5，再按播放。可点六个指孔、拖动琴键，或用 A W S E D F T G Y H U J K O L P 和分号演奏。Z / X 换八度，Shift 加强，Alt 减弱。Esc 释放按键并静音。
3. 点击顶部音色名选 12 组预设。按住 Alt 切换可保留笛调。按 / 打开 25 个笛调，逗号和句点逐半音切换。点参考音域对齐键盘。换笛不会移调输入音符。
4. 点 24 个奏法按钮，或用数字行 1 到 0、减号和等号选第一排。按住 Alt 点指颤可给长音加花，Alt 点自然回到直音。Alt 拖动琴键可弯音。拖旋钮调节，Shift 细调，双击恢复。演奏细节页提供 12 个 MIDI 控制器和三组设置。按住并拖动风门或叠花，松手复位。
5. Ctrl+O 导入本地标准 MIDI 0 / 1，按 Ctrl+P 开始或停止。Windows 合并所有通道，每实例同时演奏一个声部。建议输入单声部文件。左下角可切换导入项目和录音。Windows 本版从头回放，段落跳转与音高时间轴仅在 Mac 提供。
6. Ctrl+R 开始或结束 MIDI 录制。Ctrl+E 导出含音色的 MIDI。Ctrl+S 导出 48 kHz、24 位立体声 WAV，可选当前混响、小厅或音乐厅。导出覆盖整个所选项目。关闭前逐条保存带圆点的录音，导出 WAV 后仍需保留 MIDI 才可再编辑。
7. 顶部语言按钮可跟随系统，或选中文、英语、日语、韩语。独立版记住选择，插件仅当前编辑器生效。字体由系统提供。若出现方框，请检查系统对应语言的字体支持。

独立版使用 WinMM waveOut，共享输出为 48 kHz、双声道、16 位。每块 240 帧（5 ms）。演奏、录制和奏法试听的目标为 8 块（40 ms）。播放曲目时可用 14 块（70 ms），给批量回填多留 30 ms 余量。边播边奏、调整混响时可能较晚听到变化。手动停止时清除播放余量，自然结束时保留尾音。以上数值是队列覆盖时长，实际延迟还取决于系统、驱动和设备。无 ASIO 直连。无声时先检查输出、系统混音器和设备格式。导出使用独立的 24 位路径。

## 检查独立版播放

选择要检查的输出。用曲目菜单选「曲笛 · 单音 C5」，按 Ctrl+P 播放。连同尾音约 4 秒。若有断续，请检查输出设备、系统混音器和驱动。可用 Ctrl+S 导出 WAV，比较离线文件与实时回放。

## 可选的输出时序记录

若要记录断续发生时的输出状态，请在解压后的 EXE 目录打开 PowerShell，运行以下命令。播放后正常关窗。

```powershell
& '.\Jade Dizi.exe' '--audio-trace' | Out-Null
```

程序会在当前目录生成 `JadeDizi-Audio-*.csv`，记录回填时间、队列和播放状态。默认关闭记录。文件不含音频、音符、设备名或工程路径。

## English

For Windows 10 / 11 x64. The app and plug-in are unsigned. Keep system security checks enabled. In the download folder, run the following PowerShell command. Compare the result with [SHA256SUMS](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/SHA256SUMS). Stop if it differs.

```powershell
Get-FileHash -Algorithm SHA256 '.\JadeDizi-1.1.0-Windows-x64.zip'
```

1. Extract all of `JadeDizi-1.1.0-Windows-x64.zip` to a new writable location. Open the `JadeDizi-1.1.0-Windows-x64` folder and run `Jade Dizi.exe`. Select audio output and MIDI input below the keyboard.
2. Press Space to preview, Ctrl+O to open MIDI, Ctrl+P to play or stop, Ctrl+R to record or finish, Ctrl+E to save MIDI and Ctrl+S to export WAV. Save each take as MIDI before quitting. Esc silences notes.
3. For VST3, save your work and quit the host. Move any older copy outside all scan paths. The plug-in ID stays the same even if you rename the folder. Copy the entire `Jade Dizi.vst3` folder to `C:\Program Files\Common Files\VST3`. This may require administrator access. Keep all licenses. Rescan, load the plug-in on an instrument track and check a project copy.

The app uses WinMM. At 48 kHz the queue holds 40 ms for live playing and recording, and up to 70 ms during track playback. These are queue durations. Latency and playback continuity depend on the driver and physical device. Virtual audio tests cannot establish either for your hardware.

## 日本語

ZIP を展開し、`Jade Dizi.exe` を開きます。下部で音声出力と MIDI 入力を選びます。スペースキーで試奏、Ctrl+O で MIDI 読み込み、Ctrl+P で再生・停止、Ctrl+R で録音・終了、Ctrl+E で MIDI 保存、Ctrl+S で WAV 書き出しができます。終了前に各録音を MIDI で保存してください。Esc で消音します。旧版の VST3 を検索対象外に移し、新版のフォルダー全体をコピーして再スキャンしてください。このバージョンは未署名です。

## 한국어

압축을 풀고 `Jade Dizi.exe`를 실행합니다. 아래에서 오디오 출력과 MIDI 입력을 선택합니다. 스페이스바로 미리 듣고 Ctrl+O로 MIDI를 엽니다. Ctrl+P는 재생과 정지, Ctrl+R은 녹음 시작과 종료, Ctrl+E는 MIDI 저장, Ctrl+S는 WAV 내보내기입니다. 종료 전에 녹음을 각각 MIDI로 저장하세요. Esc로 음을 끕니다. 이전 VST3를 검색 경로 밖으로 옮기고 새 버전의 폴더 전체를 복사한 뒤 다시 검색하세요. 이 버전은 서명되지 않았습니다.

---

MIT · `LICENSE` · `THIRD_PARTY_NOTICES.md` · `VST3-MIT.txt`
