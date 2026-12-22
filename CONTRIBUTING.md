# 开发与复核

从项目根目录运行命令。输出在 `Build/` 中。`make clean` 会移除该目录及其全部内容。

| 改动 | 测试 | 检查内容 |
|---|---|---|
| 引擎、奏法、MIDI、声场 | `make -j2 test` | 采样率、分块、音高、控制器复位、音符时序、文件往返 |
| 命令行、事件上限 | `make test-cli test-limits` | 参数错误、长序列和文件保护 |
| 内存与边界 | `make -j2 sanitize` | 在地址与未定义行为检测下运行引擎测试 |
| macOS 宿主 | `make -j2 test-mac` | 为 24 种奏法和 25 个笛调分别生成测试音，对比独立版实时引擎、AU、VST3 与命令行的 24 位输出 |
| 语言和说明 | `make test-l10n` | 用 Python 3.9 以上版本核对四种语言、格式参数、控制器编号、错误提示、音色与奏法表、文档链接 |
| 界面 | `make test-ui` | 在有图形会话和默认音频设备的 Mac 上测试选笛、键盘定位、菜单分栏和勾选、音色恢复、MIDI 导入、时间轴和预览 |
| 真实音频设备 | `make test-device` | 启动单独的测试窗口，播放单音。确认默认设备的回调、帧数和峰值后，向设备输出静音并退出 |

## 从干净源码构建 1.1.0

源码包解压后进入含 `Makefile` 的目录。编译、打包二进制和运行测试不依赖 Git 历史。Python 脚本要求 3.9 或更新版本，不要使用 `-O` 跳过检查。输出在 `Build/Packages/`。所有测试只使用单音或独立奏法。发布源码另需 Git 仓库。

### Windows x64

使用 Windows 10 或 11、64 位 Python 和 Zig 0.14.1。在 PowerShell 中运行以下命令。已有该版本 Zig 时可直接设置 `ZIG`。依赖安装在本地目录。脚本使用系统 API 和仓库内已有的 VST3 接口。架构目标为 `x86_64-windows-gnu`。

```powershell
$env:PYTHONUTF8 = "1"
py -3 -m pip install --target .venv/tools --only-binary=:all: --no-deps ziglang==0.14.1
$env:ZIG = (Resolve-Path .venv/tools/ziglang/zig.exe).Path
py -3 -B Tools/windows.py --package --test
```

`--package` 生成 `Build/Packages/JadeDizi-1.1.0-Windows-x64.zip`。复建时请从干净源码开始，保留文件的原始换行符。ZIP 使用固定时间和文件权限。不同压缩库的输出可能有差异，可解压后逐文件核对。

`--package` 核对 PE 架构、导入、导出、图标、DPI、插件标识、预设、声明和 ZIP 内容。`--test` 在 Windows 运行队列、宿主和独立版自测，需要图形会话。测试生成 49 组音频和 MIDI，比较 float 与 double，检查保存、重开、停止、HWND 编辑器、键盘、录制和文件往返。截图位于 `Build/windows/*.bmp`。

[队列测试](Tests/WinMMTests.cpp) 使用实际供音线程和合成引擎，在内存中模拟设备。先每 30 ms 归还 6 个 240 帧块，再混合 40、45、50、55、60 ms 等回填间隔。逐样本比较预填静音和曲笛 C5 的 192,576 帧，检查是否缺块、重复或错位。另测漏通知、启动和回填失败、停播、重播、立即录制、设备重开、空闲静音及混合批次中的 MIDI 顺序和帧位。[调度测试](Tests/WinPriorityTests.cpp) 模拟系统接口缺失、任务注册失败、优先级回退和同线程释放。可直接重跑 `Build/windows/WinMMTests.exe` 和 `Build/windows/WinPriorityTests.exe`，不需要声卡。

在 48 kHz 下，演奏、录制和奏法试听用 8 × 240 帧（40 ms）。播放曲目时预先渲染到 14 块（70 ms）。服务间隔为 60 ms 时，满队列尚余 2 块。这些数值表示名义覆盖时长，不能保证任意延迟下都不缺块。显示的时钟按已渲染帧推进，可能早于实际听到的声音。手动停止时清空曲目余量并补入静音，自然结束时让尾音排完。

[启动参数测试](Tests/WinArguments.cpp) 通过 `CreateProcessW` 传递原始命令行，在含空格和中文的路径运行独立版。`--test` 默认检查 21 个不需要声卡的用例。多参数、拼接和错误引号须返回 14，不能打开普通界面。若要从源码根目录单独复测，可在 Windows PowerShell 5.1 中运行下列命令。

```powershell
$exe = (Resolve-Path -LiteralPath '.\Build\windows\JadeDizi-1.1.0-Windows-x64\Jade Dizi.exe').Path
& '.\Build\windows\WinArguments.exe' $exe
$LASTEXITCODE
```

有正常的默认音频输出时，在上述测试命令的 `$exe` 后加 `--with-audio`，另测普通启动、静音自测自动退出和时序记录关窗后新建 CSV。若环境本身无可用输出，可改用 `--no-audio` 核对静音自测返回 9。无需更改系统设置。

单独运行静音自测时，推荐用下列命令。只传一个参数，使用系统默认输出。

```powershell
$p = Start-Process -FilePath $exe -ArgumentList '--device-test' -WorkingDirectory (Get-Location).Path -Wait -PassThru
$p.ExitCode
```

也可以直接调用。保留管道，等待图形程序自行退出。

```powershell
& $exe '--device-test' | Out-Null
$LASTEXITCODE
```

打开设备及初始静音排队不计时。用 QPC 计时，先在 1 秒内归还至少 4,800 帧，再启动内置单音。设备保持活动、再归还至少 48,000 帧用时 0.75 至 1.5 秒且静音前峰值大于 0.05 时返回 0。只计归还的块，额外预渲染不能提前通过。无法启动输出返回 9，预热、活动状态、时限或峰值不合格返回 10。设备端收到静音。短时断续仍可能通过，须用[播放检查](docs/Windows.md#检查独立版播放)及回录确认连续性。实际驱动、外接 MIDI、DAW 扫描及工程重开仍需在目标系统复核。

按 [可选时序记录](docs/Windows.md#可选的输出时序记录) 启动普通界面，退出时保存 CSV。供音线程没有文件写入。按 `stream` 分组，`wake_us` 相对于本次诊断启动，`first_us` 和 `total_us` 从该次唤醒计算。仅记录有归还或清队列的批次。`timeout=1` 表示等待超时后复查标志，`reset=1` 表示主动清队列。`before`、`done`、`written` 分别为处理前在途、归还和新渲染的块数。清队列补入的静音不计入 `written`。`playing` 是处理后的引擎状态。调度 `mode` 为 3 表示 MMCSS 高优先级请求成功，2 表示仅注册成功，1 表示回退到普通线程的最高优先级，0 表示未提权。应结合回录检查缺口、重复块和时间偏移。

### macOS

需要 macOS 12 或更新版本、支持 arm64 和 x86_64 的 Xcode 命令行工具、GNU Make 和 Python。前两行构建双架构产品、执行核心对照并打包。最后一行需要桌面会话和可用的音频设备。

```sh
make -j4 test test-cli test-limits test-mac
make test-l10n package-mac
make test-ui test-device test-surface
```

`test-surface` 用 Cocoa 测试画布检查可移植布局、四语文字和交互。Windows 窗口由 Windows 宿主和独立版另测。若有官方 1.0.0 软件包，解压到单独位置后运行 `make test-migration OLD_PACK="../JadeDizi-1.0.0-macOS"`。将路径替换为含两个插件包的文件夹。测试用不同进程写入旧状态并在新版本读回。无需安装插件。

### Linux 和交叉编译

原生编译只需 GNU Make 和 C++17 编译器。运行 `make -j2 render tone`，按 [Linux 说明](docs/Linux.md) 渲染单音。可用 `make -j2 test test-cli test-limits` 运行回归测试。可在 macOS 或 Linux 选择 Zig 0.14.1 交叉生成 Windows 软件包和 Linux 双架构静态命令行包。

```sh
python3 -m pip install --target .venv/tools --only-binary=:all: --no-deps ziglang==0.14.1
export ZIG="$PWD/.venv/tools/ziglang/zig"
export ZIG_GLOBAL_CACHE_DIR="$PWD/Build/zig-cache"
python3 -B Tools/windows.py --package
python3 -B Tools/linux.py
```

### 维护边界

`Source/Engine` 负责发声。`Source/Standalone/LiveCore.h` 负责带时间戳的 MIDI、录制和回放，平台适配层只提供设备和时钟。`Source/VST3/VstInstrument.h` 统一处理参数、状态和渲染。`Source/UI/PanelModel.h` 与 `PanelHost.h` 共用面板数据和控件接口。Cocoa 和 Win32 分别处理宿主窗口与绘制。四份语言表直接生成 Windows 编译资源，无需维护另一套翻译。

## 改动界面文字

首页使用根目录的 `README.md`。英语、日语和韩语译文位于 `docs/i18n/`。语言切换、截图和许可链接相对于当前文件。

同时编辑 `Resources/{zh-Hans,en,ja,ko}.lproj/Localizable.strings` 中对应的条目。保留格式参数的类型、数量和顺序。修改音色或奏法名称时同步四份 README。`make test-ui` 会在 `Build/` 保存四语面板与演奏细节截图。核对长词、音色菜单和按钮，再更新文档中的截图。

独立版测试入口在 [StandaloneTests.mm](Tests/StandaloneTests.mm)。`make test-ui` 和 `make test-device` 均使用 `Build/mac/StudioTests.app`，不会安装或替换系统插件。测试程序使用单独的应用标识。正式应用的入口是 [Main.mm](Source/Standalone/Main.mm)。

## 源码发布

在含完整 Git 历史的仓库中使用 Git 和 Python 3.9 或更高版本。macOS 和 Linux 原生 C++ 编译与演奏无需 Python。

- `make check-source` 检查已暂存的文件和所有本地引用可达的提交，包括后续删掉的文件。它也检查标签说明，拒绝直接指向文件或目录的引用。提交前仍需检查 `git diff --cached`，确认改动内容、署名和许可。自动检查无法判断旋律或代码的权利归属。
- `make test-source` 在隔离的临时仓库中测试发布检查。
- `make source` 在检查通过后从当前提交生成 `Build/Packages/` 下的 ZIP 和 tar.gz，逐项比对文件内容和执行权限，并输出 SHA-256。打包前请先提交或搁置已跟踪文件的改动。未跟踪的文件和 Git 历史不会打包。macOS 命令行优先使用 `tar -xzf` 解开 tar.gz，以保留预设文件名。
- 在 Mac 上运行 `make package-mac` 会在同一目录生成软件 ZIP。脚本重新解压，核对签名、架构、版本、四语资源、许可和预设。本地生成的 ZIP 使用临时签名，未做 Apple 公证。发行页提供的 PKG 和 DMG 已独立签名并公证。见[四语安装说明](docs/Mac.md)。

仓库只收录音源代码、已核对的资源、文档和测试。请将曲谱、录音、采样、数据集和本机配置留在仓库外。不要把演奏序列写进代码或提交生成的音频。新增发布资源时，请先检查来源、许可和元数据，再更新 [发布脚本](Tools/source_archive.py) 中对应的路径或摘要。保留历史上已审核的摘要。

## 兼容性

- 保持已发布的参数编号、量程、默认值、VST3 类 ID、AU 类型及预设顺序稳定。追加控制器时同时检查 MIDI 输入、录制、段落追溯、宿主映射和文档。
- 处理实时音频时避免分配内存、读写文件、等待锁或操作界面。改变起音或连奏时用多个分块长度验证同一条事件序列。
- 修改音色后用单音或独立的奏法测试说明音域和可听变化。如果没有音色变化，在相同架构和编译器下逐样本对比导出结果。
- 修改音频或 MIDI 导出时，用独立的临时目录测试已有文件保护。
