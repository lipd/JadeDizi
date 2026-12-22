# 竹影 · Jade Dizi 1.1.0 for macOS

macOS 12+ · Apple silicon / Intel · Standalone · AUv2 · VST® 3

| Format | Bundle | PKG · System | DMG · Manual |
|---|---|---|---|
| App | `Jade Dizi.app` | `/Applications/` | `/Applications/` or `~/Applications/` |
| VST3 | `Jade Dizi.vst3` | `/Library/Audio/Plug-Ins/VST3/` | `~/Library/Audio/Plug-Ins/VST3/` |
| AU | `Jade Dizi.component` | `/Library/Audio/Plug-Ins/Components/` | `~/Library/Audio/Plug-Ins/Components/` |

## 简体中文

### 安装与升级

[发行页](https://github.com/lipd/JadeDizi/releases/tag/v1.1.0) 的 PKG 和 DMG 都已签名并经 Apple 公证。选一种方式即可。先保存工程并退出宿主。1.1.0 与 1.0.0 的 AU 和 VST3 标识相同。备份旧版时，请将备份放在所有扫描目录之外。每种格式只保留一个可用副本，改名不能避免冲突。

- **PKG（推荐）**　选取需要的组件，以管理员权限安装到系统目录。可原位升级标准路径下的旧版。如果安装器检测到当前用户目录下的插件，会停用对应选项并保留用户文件。要改用系统版，请把用户副本移出扫描路径，重开安装包。检查是否有改名、嵌套或其他用户目录内的副本。若提示已有更新版本、同名其他文件或符号链接，请先核对目标位置。
- **DMG**　先手动移出旧版。打开磁盘映像，把应用拖到「Applications」。在访达中按 ⇧⌘G，将完整插件包复制到表中 DMG 列的个人插件目录。若需供所有用户使用，也可改用系统目录。勿重复安装同一格式。
- **预设**　出厂预设为可选组件。PKG 管理系统出厂预设目录 `/Library/Application Support/Jade Dizi/Factory Presets/`。如果直接修改过其中的同名预设，升级或重装前请先另存到个人预设目录 `~/Library/Audio/Presets/Jade/Jade Dizi/`，以免被覆盖。DMG 的 `Presets` 目录提供同样的 8 份预设。在宿主中按格式导入即可。
- **检查与回退**　重启宿主并重扫插件，先用工程副本确认音色与自动化。若需回退，退出宿主，将新版移出扫描路径并恢复备份，然后重扫。保留自建预设与工程。

### 开始演奏

在「演奏 → 输出」选择音频设备。

1. 打开独立版，点击左上角的地球图标选语言。按空格试听奏法，⌘1 和 ⌘2 分别试听曲笛和梆笛单音。单音关闭风门气声，保留笛膜声。
2. 点击音色名切换音色。按住 ⌥ 切换可保留当前笛调。按 `/` 选笛。重叠按键可连奏。⌘O 打开本地 MIDI。⌘R 开始或结束录制，⌘E 保存 MIDI，⌘S 导出 WAV。退出前请保存录音。
3. 插件由宿主管理音频输出。在乐器轨加载 Jade Dizi。

从源码构建的本地 ZIP 使用临时签名，未经 Apple 公证。

## English

### Installation and upgrades

The PKG and DMG on the [release page](https://github.com/lipd/JadeDizi/releases/tag/v1.1.0) carry Developer ID signatures and Apple notarization. Choose one. Save your project and quit the host. Versions 1.0.0 and 1.1.0 share the same AU and VST3 IDs. Back up the old version outside all scan paths. Keep one copy per format. Renaming a bundle does not change its ID.

- **PKG (recommended)**  Choose components and install with administrator access. The installer upgrades older versions in standard system locations. If it detects a plug-in in your user folder, it disables that option and leaves your files in place. To switch to a system install, move the user copy outside scan paths and reopen the installer. Check renamed copies, subfolders and other users’ folders separately. Check the destination if the installer reports a newer version, an unrelated item or a symbolic link.
- **DMG**  Move old copies out first. Open the disk image and drag the app to Applications. In Finder, press ⇧⌘G and copy whole plug-in bundles to the user folders in the DMG column. To share them with all users, choose the system locations instead.
- **Presets**  Factory presets are optional. The PKG manages the system folder `/Library/Application Support/Jade Dizi/Factory Presets/`. If you edited factory presets there, save your versions in `~/Library/Audio/Presets/Jade/Jade Dizi/` before upgrading or reinstalling. The installer can replace files with the same names. The DMG has the same eight presets in `Presets`. Import them in your host.
- **Verify or roll back**  Restart the host and rescan. Check sounds and automation in a project copy. To roll back, quit the host, move the new bundles outside scan paths, restore the backups and rescan. Keep your own presets and projects.

### Play

Choose Play → Output to select an audio device.

1. Open the app. Use the globe at the top left to choose a language. Space previews the technique. ⌘1 and ⌘2 play a Qudi or Bangdi note. These tones mute jet noise and retain membrane sound.
2. Click the sound name to change sounds. Hold ⌥ to keep the flute key. Press `/` to choose a flute. Overlap notes for legato. ⌘O opens MIDI. ⌘R starts or ends a take. ⌘E saves MIDI and ⌘S exports WAV. Save your takes before quitting.
3. Load Jade Dizi on an instrument track. The host controls the audio output.

ZIP files built from source use local ad hoc signatures and have no Apple notarization.

## 日本語

PKG と DMG は署名・公証済みです。PKG はシステムにインストールします。ユーザーフォルダに同じプラグインがあると、その項目は選択できません。DMG は手動でコピーします。PKG はシステムの `Factory Presets` を管理します。同名ファイルが置き換わる場合があります。編集したプリセットは更新前に個人用フォルダーにコピーしてください。1.0.0 とプラグイン ID が共通です。各形式を 1 つだけ残してください。「演奏 → 出力」で機器を選びます。

1. 単体アプリを開き、左上の地球儀で言語を選びます。スペースで奏法を試します。⌘1 と ⌘2 で曲笛と梆笛の単音を鳴らせます。単音は吹き口の息の音を切り、笛膜の響きを残しています。
2. 音色名をクリックして切り替えます。⌥ を押して選ぶと調子を維持します。`/` で笛を選び、鍵を重ねてレガートで演奏します。⌘O で MIDI を開き、⌘R で録音を開始または終了します。終了前に ⌘E で MIDI を保存するか、⌘S で WAV を書き出してください。
3. DMG からプラグインを使う場合は、作業を保存して DAW を終了し、旧版を検索対象外の場所にバックアップします。Finder で ⇧⌘G を押し、表の DMG フォルダにバンドル全体をコピーします。DAW を再起動して再スキャンし、音源トラックに Jade Dizi を読み込みます。`Presets` に音色 11 と 12 の通常版と残響なしの版があります。

ソースから生成した ZIP はアドホック署名のみです。Apple の公証を受けていないため、別の Mac では開発元を確認できない場合があります。

## 한국어

PKG와 DMG는 서명과 공증을 받았습니다. PKG는 시스템에 설치합니다. 사용자 폴더에서 같은 플러그인을 찾으면 해당 항목을 비활성화합니다. DMG는 수동 복사용입니다. PKG는 시스템의 `Factory Presets` 폴더를 관리합니다. 이름이 같은 파일은 교체될 수 있으므로 수정한 프리셋은 업데이트 전에 개인 폴더에 복사하세요. 1.0.0과 플러그인 ID가 같으므로 형식마다 하나만 남기세요. 연주 → 출력에서 장치를 선택하세요.

1. 앱을 여세요. 왼쪽 위 지구본으로 언어를 선택합니다. 스페이스로 주법을 미리 듣고 ⌘1과 ⌘2로 곡적과 방적 단음을 듣습니다. 단음은 입김 소리를 끄고 막 울림은 유지합니다.
2. 음색 이름으로 음색을 바꿉니다. ⌥를 누르고 선택하면 조성이 유지됩니다. `/`로 악기를 고르고 건반을 겹쳐 눌러 레가토로 연주합니다. ⌘O로 MIDI를 열고 ⌘R로 녹음을 시작하거나 끝냅니다. 종료하기 전에 ⌘E로 MIDI를 저장하거나 ⌘S로 WAV를 내보내세요.
3. DMG에서 플러그인을 사용하려면 작업을 저장하고 DAW를 종료하세요. 이전 버전을 검색 폴더 밖에 백업합니다. Finder에서 ⇧⌘G로 표의 DMG 폴더를 열고 플러그인 번들 전체를 복사합니다. DAW를 다시 시작하고 플러그인을 검색한 뒤 악기 트랙에서 Jade Dizi를 불러옵니다. `Presets`에 11번과 12번 음색의 기본 버전과 잔향 없는 버전이 있습니다.

소스에서 만든 ZIP은 임시 서명을 사용하며 Apple 공증을 받지 않았습니다. 다른 Mac에서는 개발자를 확인할 수 없다는 메시지가 나타날 수 있습니다.

---

MIT · `LICENSE` · `THIRD_PARTY_NOTICES.md`

VST is a registered trademark of Steinberg Media Technologies GmbH.
