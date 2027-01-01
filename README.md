# 解密平台音乐

**Zero Open Music（简称 zero）** 是一款界面简洁的 **Windows / Android** 音乐解密与格式转换工具：把 QQ 音乐、酷狗音乐、网易云音乐、酷我音乐、喜马拉雅/虾米等平台的加密音频，一键转换成通用的 FLAC / MP3 / OGG 等格式。

> **现已支持 Android（安卓）**：v1.6.0 起同时提供 Windows 安装版、Windows 便携版、Android APK 和完整源码，Android 端支持横竖屏自适应与界面动画。

- GitHub：https://github.com/doubao30/ZeroOpenMusic
- Gitee：https://gitee.com/zeroapp/ZeroOpenMusic
- 作者 GitHub：https://github.com/doubao30

## 软件截图

### 主界面

![Zero Open Music 主界面](screenshots/main-v1.6.0.png)

### 启动自动更新提示

![Zero Open Music 自动更新提示](screenshots/update-v1.6.0.png)

### 设置 · 帮助与检查更新

![Zero Open Music 帮助页](screenshots/help-v1.6.0.png)

### 软件 Logo

![Zero Open Music Logo](screenshots/logo-v1.6.0.png)

## 支持格式

| 平台 | 加密后缀 | 输出格式 | Windows 解密方式 | Android 支持 |
| --- | --- | --- | --- | --- |
| QQ 音乐 | `.mflac` / `.mflac0` | `.flac` | 本地离线解密 或 客户端协同解密（二选一） | 暂不支持（需 Windows 版 QQ 音乐组件） |
| QQ 音乐 | `.mgg` / `.mgg1` | `.ogg` | 同上 | 暂不支持（需 Windows 版 QQ 音乐组件） |
| 酷狗音乐 | `.kgm` / `.kgma` / `.vpr` | `.flac` / `.mp3` / `.ogg` 等（按文件实际内容） | 内置离线解密 | 支持（内置离线解密） |
| 网易云音乐 | `.ncm` | `.flac` / `.mp3` 等（按文件实际内容） | 内置离线解密 | 支持（内置离线解密） |
| 酷我音乐 | `.kwm` | `.flac` / `.mp3` 等（按文件实际内容） | 内置离线解密 | 支持（内置离线解密） |
| 喜马拉雅 / 虾米 | `.xm` | `.flac` / `.mp3` / `.wav` / `.m4a` | 内置离线解密 | 支持（内置离线解密） |

酷狗、网易云、酷我、喜马拉雅/虾米格式全部由程序内置算法离线解密，**不需要安装或打开对应音乐客户端**；只选这些格式时程序也不会检查或启动 QQ 音乐。Android 版同样内置这些离线解密算法；QQ 音乐加密格式依赖 Windows 版 QQ 音乐组件，安卓端请在 Windows 版中转换。

## 功能

- 「选择文件」（可多选）、「选择文件夹」（自动收集文件夹里全部受支持的加密音频）、也支持把文件 / 文件夹直接拖进窗口（拖到文件框时边框会高亮并提示「松开鼠标即可添加文件」）
- 输出目录可选，**默认是系统的「音乐」文件夹**（如 `C:\Users\用户名\Music`）；旧版本默认的 `<程序目录>\output` 会自动迁移，用户自己选过的目录保持不变，不会移动或修改任何平台原有文件夹
- 「设置」→ **文件名格式**（三选一，默认「歌名+歌手」，与解密方式各自独立选择，互不影响）：
  - `歌词+歌曲`：按「歌手 - 歌名」排列（歌词功能已经去掉，这个名字按「歌手+歌曲」的意思实现）
  - `歌手+歌名`：例如 `方大同 - 爱爱爱.flac`
  - `歌名+歌手`：例如 `爱爱爱 - 方大同.flac`（默认）
  - QQ 音乐下载文件名默认是「歌名 - 歌手」；酷狗 / 网易云 / 酷我 / 喜马拉雅常见为「歌手 - 歌名」，程序会按对应平台的文件名习惯解析后再按所选格式输出
  - 设置里会实时显示「命名示例」预览
- 「跳过已存在的文件」（默认勾选，避免重复转换）
- 音质提示（主界面「清空」按钮后面与底部输出栏顶部固定显示，设置对话框里也有）：
  如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。
- 「设置」→ **解密方式**（只影响 QQ 音乐文件，从下一次转换起生效）：
  - `本地离线解密（Local Offline，默认）`：独立调用本机 QQ 音乐的解码组件完成转换，**无需启动 QQ 音乐客户端**，多进程并行，速度快、资源占用低，适用于绝大多数加密音频
  - `客户端协同解密（Client-Assisted，需运行 QQ 音乐）`：把 32 位桥接模块 `omc_client.dll` 加载进运行中的 QQ 音乐客户端进程，在客户端内部完成转换，可复用客户端会话中的密钥，适合离线模式提示缺少密钥的文件；未运行时程序会自动启动 QQ 音乐并等待就绪（请保持客户端已登录）。该模式单会话顺序转换，不依赖 Python / Frida
- 界面纯黑白，自动跟随系统的浅色 / 深色模式（出错时状态提示行会变红并加粗）
- 「设置」里新增「帮助」选项页，有问题可联系邮箱：z18126222832@icloud.com
- 转换过程有进度条和日志（QQ 音乐两种模式的进度都会逐文件更新；其他平台文件在后台线程逐个转换，同样实时显示进度）
- **Windows 便携版自动更新**：便携版每次打开自动检查新版本；发现新版本后弹窗显示当前版本、最新版本号和本次更新内容，点击「立即更新」会优先从 Gitee 下载便携版更新包，Gitee 不可用时自动改用 GitHub；更新包保存在**当前软件所在的文件夹**（放在桌面就下载到桌面，放在下载文件夹就下载到下载文件夹），文件名为 `Zero Open Music_版本号.zip`，下载完成后可点「打开文件夹」查看
- **Windows 安装版自动更新**：继续自动下载安装包到临时目录并启动安装程序，弹窗同步显示版本号与更新内容
- **Android 版**：横竖屏自适应（竖屏单列，横屏自动切换左右双栏），带标题/Logo 入场、文件列表项、按钮按压缩放和进度条平滑动画；默认输出到应用专属的 `Music/Zero Open Music` 文件夹，也可以选择自定义文件夹；启动时自动检查 GitHub 最新版本，弹窗显示版本号与更新内容，点击「立即更新」优先打开 Gitee 下载地址，Gitee 不可用时自动回退 GitHub

## 使用

### 安装版

1. 双击 `ZeroOpenMusic_v1.6.1_Setup.exe`
2. 安装程序会自动安装到当前用户的 `%LOCALAPPDATA%\Programs\Zero Open Music`，并创建桌面快捷方式和开始菜单快捷方式
3. 安装完成后勾选「立即运行 Zero Open Music」即可打开

### 便携版

1. 解压 `ZeroOpenMusic_v1.6.1-portable-win64.zip` 到任意文件夹（请整文件夹使用，不要只复制 exe）
2. 双击文件夹里的 `Zero Open Music.exe`，无需安装

### Android（安卓）版

1. 下载并安装 `ZeroOpenMusic_v1.6.1-android.apk`（支持 Android 6.0 及以上）
2. 打开后点「选择文件」（可多选）或「选择文件夹」导入加密音频；默认输出到应用专属的 `Music/Zero Open Music`，也可以点「选择…」切换到自定义文件夹
3. 点「开始转换」；竖屏、横屏都可正常使用，横屏会自动变为左右双栏布局
4. 安卓版启动时会自动检查更新；发现新版本会弹出版本号与更新内容，点「立即更新」优先前往 Gitee 下载最新 APK，Gitee 不可用时自动改用 GitHub
5. 安卓版内置离线解密支持酷狗 `.kgm` / `.kgma` / `.vpr`、网易云 `.ncm`、酷我 `.kwm`、喜马拉雅/虾米 `.xm`；QQ 音乐 `.mflac` / `.mgg` 需要 Windows 版 QQ 音乐组件，请在 Windows 版中转换

### Windows 便携版更新说明

便携版每次启动都会自动检查新版本。发现新版本后弹窗会写明新版本号和更新内容；点击「立即更新」后，更新包会自动保存到**当前便携版所在的文件夹**，命名为 `Zero Open Music_版本号.zip`（例如便携版放在桌面，就保存到桌面；放在「下载」文件夹，就保存到「下载」文件夹）。下载源同时挂载 Gitee 与 GitHub，优先使用 Gitee，Gitee 无法使用时自动回退 GitHub。

### 操作步骤

1. 点「选择文件」或「选择文件夹」→ 确认输出目录（默认「音乐」文件夹）→ 点「开始转换」
2. 如需切换 QQ 音乐解密方式：点右上角「设置」→「解密方式」（默认「本地离线解密」，无需打开 QQ 音乐）

`OpenQQmusic` 文件夹里有两个 32 位组件（仅 QQ 音乐文件需要）：

- `OpenQQmusic.exe`：本地离线宿主（默认模式使用）
- `omc_client.dll`：客户端协同桥接模块（客户端协同模式使用，由 `OpenQQmusic.exe --client` 加载到 QQ 音乐进程）

它们还需要 `QQMusicCommon.dll`、`CommonFunction.dll`、`VMProtectSDK32.dll`（这三份 DLL 来自本机安装的 QQ 音乐，运行包已附带）。如果 DLL 缺失，程序会自动从本机 QQ 音乐安装目录（读取注册表 `InstallLocation`）复制过来；如果还是找不到，请先安装一次 QQ 音乐。

> 客户端协同模式要求本机 QQ 音乐为 **32 位官方客户端**（当前 QQ 音乐 PC 版即为 32 位）。如果 QQ 音乐以管理员身份运行而本程序不是，会提示权限不足，此时以管理员身份运行本程序或改为普通权限启动 QQ 音乐即可。

## 命令行（可选）

除了图形界面，也支持命令行批处理（方便做测试或写脚本）：

```
"Zero Open Music.exe" --src "C:\歌\a.mflac" --src "C:\歌\b.kgm" ^
    --output "D:\输出" --format 1 --auto --quit-when-done --log-file D:\log.txt
```

| 参数 | 说明 |
| --- | --- |
| `-s`, `--src <路径>` | 要转换的文件或文件夹，可以写多次 |
| `-o`, `--output <目录>` | 输出目录（不指定时使用设置里的目录，默认「音乐」文件夹） |
| `-f`, `--format <0\|1\|2>` | 文件名格式：0=歌词+歌曲，1=歌手+歌名，2=歌名+歌手 |
| `-m`, `--mode <0\|1>` | QQ 音乐解密方式：0=本地离线解密（默认，无需 QQ 音乐），1=客户端协同解密（需运行 QQ 音乐，未运行会自动启动）；其他平台使用内置离线解密 |
| `-a`, `--auto` | 选好文件后立即开始转换 |
| `--quit-when-done` | 转换结束后退出（退出码 0 成功 / 1 失败） |
| `--log-file <文件>` | 把日志追加写入该文件 |
| `--version` | 打印版本号 |

## 版本号规则（重要）

- 版本号唯一来源是项目根目录的 `VERSION.txt`
- **以后每次修改都要先把 `VERSION.txt` 里的版本号加一点**，例如：
  - 修 bug / 小改动：`1.0.0` → `1.0.1`
  - 加功能：`1.0.0` → `1.1.0`
- 构建时 `build.ps1` / CMake 会把版本号写进 exe 的版本资源：右键 exe →「属性」→「详细信息」里能看到 `文件版本`、`产品版本`
- 窗口标题、日志第一行、`--version` 读的都是同一个版本号

## 从源码构建

### Android APK

```bash
# 需要 JDK 17、Android SDK platform 34 与 build-tools 34.0.0
ANDROID_SDK_ROOT=/path/to/android-sdk bash android/build_apk.sh
# 输出：android/build/ZeroOpenMusic_v1.6.1-android.apk
```

### Windows

环境要求（本机已装好）：

- Qt 6.12.0（`mingw_64`）+ Qt Tools：`mingw1310_64`、`CMake_64`、`Ninja`、`llvm-mingw2217_64`
- 本机已安装 QQ 音乐（构建后会从它的安装目录复制上面三个 DLL 到 `build\OpenQQmusic`）
- Windows 10/11 x64

```powershell
cd ZeroOpenMusic
.\build.ps1            # Release 构建 + 复制 DLL + windeployqt 部署运行库
.\build.ps1 -Clean     # 清掉 build 目录重新全量构建
.\build.ps1 -Run       # 构建后启动
```

产物：`build\Zero Open Music.exe`（以及同目录的 Qt DLL / plugins / qml、`build\OpenQQmusic\`）。

构建脚本会自动找 `C:\Qt`、`D:\Qt`、`E:\Qt`、`F:\Qt`、`G:\lang\Qt` 里的 Qt；找不到时改 `build.ps1` 顶部的 `$qtRoot`。

## 目录结构

```
ZeroOpenMusic/
├─ CMakeLists.txt           # 主程序 + 32 位宿主 OpenQQmusic 的构建脚本
├─ VERSION.txt              # 版本号（唯一来源）
├─ build.ps1                # 一键构建脚本
├─ LICENSE                  # GPL-3.0
├─ README.md
├─ CHANGELOG.md
├─ android/
│  ├─ AndroidManifest.xml   # Android 清单（minSdk 23 / targetSdk 34）
│  ├─ build_apk.sh          # 手工构建 APK 脚本（aapt2 + javac + d8 + apksigner）
│  ├─ java/com/zeroapp/zeroopenmusic/
│  │  ├─ MainActivity.java  # 安卓主界面、横竖屏适配、动画、SAF 文件选择
│  │  ├─ Decryptor.java     # KGM/VPR/NCM/KWM/XM 离线解密移植
│  │  ├─ FileNaming.java    # 与桌面版一致的文件名重排规则
│  │  ├─ UpdateChecker.java # 安卓启动更新检查（Gitee 优先 / GitHub 回退）
│  │  └─ BuildConfig.java   # 版本信息（1.6.0 / 160）
│  └─ res/                  # layout（竖屏）、layout-land（横屏）、图标、动画
├─ assets/
│  ├─ app.ico               # Zero Open Music 多尺寸图标
│  ├─ zero_logo.svg/.png    # 品牌 Logo 矢量稿与 PNG
│  └─ app.rc.in             # Windows 版本信息资源模板
├─ installer/
│  ├─ ZeroOpenMusic.nsi     # NSIS Windows 安装包脚本
│  └─ sidebar.bmp           # 安装向导侧边栏品牌图
├─ qml/
│  └─ Main.qml              # 唯一界面文件（黑白、跟随系统、设置对话框）
└─ src/
   ├─ main.cpp              # 入口、黑白调色板、命令行参数、高 DPI 适配
   ├─ Backend.h/.cpp        # QML 后端：已选文件、输出目录（默认音乐文件夹）、设置、日志
   ├─ DecryptWorker.h/.cpp  # 任务分流：QQ 音乐交给 32 位宿主，其他平台交给内置离线线程
   ├─ PlatformDecrypt.h/.cpp# 酷狗 KGM/VPR、网易云 NCM、酷我 KWM、喜马拉雅/虾米 XM 离线解密
   ├─ FileNaming.h/.cpp     # 文件名格式（歌手+歌名 / 歌名+歌手 / 歌词+歌曲）
   └─ OpenQQmusic/
      ├─ host.c             # 32 位宿主（离线批量 + --client 注入桥接模式，来自原项目并扩展）
      └─ client_dll.c       # 32 位客户端协同桥接模块（注入 QQMusic.exe 进程内解密）
```

## 实现说明

- 原项目是 Qt/QML + Python（Frida 注入）双引擎；v1.0.0 去掉了 Python / Frida / 联网刮削，只保留离线引擎；v1.1.0 用原生 32 位模块补回了「客户端协同」能力，同样不依赖 Python / Frida；v1.2.0 修复了客户端模式进度回显、设置单选组互斥、拖拽与错误提示等问题；v1.3.0 新增酷狗 / 网易云 / 酷我 / 喜马拉雅等平台的内置离线解密，并把默认输出目录改为系统「音乐」文件夹；v1.3.2 在设置里新增「帮助」选项页（联系邮箱：z18126222832@icloud.com）；v1.3.3 把音质提示固定显示在「清空」按钮后和底部输出栏顶部；v1.4.0 正式更名为 Zero Open Music，并新增 Windows 安装版与便携版打包；v1.4.1 换回旧版三竖条 Logo 并优化下方的 Zero Open Music 字标；v1.5.0 新增启动自动更新检查（GitHub / Gitee 双源）与更新提示弹窗；v1.6.0 适配 Android（横竖屏、动画、APK 与源码）并让 Windows 便携版启动时检查更新、显示版本号与更新内容、把便携包下载到当前软件文件夹（Gitee 优先、GitHub 回退）。
- **QQ 音乐本地离线解密（默认）**：64 位主程序 → 32 位 `OpenQQmusic.exe`（`clang --target=i686-w64-mingw32` 编译）→ 加载 QQ 音乐的 `QQMusicCommon.dll`，直接调用 `EncAndDesMediaFile` 解密，按 CPU 并行开 1~16 个进程。
- **QQ 音乐客户端协同解密**：32 位宿主查找运行中的 `QQMusic.exe`（优先有窗口的进程），把 `omc_client.dll` 注入客户端进程，模块在工作线程内加载同一套导出函数并逐行处理任务；宿主在等待期间把 `results.txt` 的新增行实时回显给主程序（进度条逐文件刷新），在注入失败、模块超时、客户端退出、120 秒无响应等情况返回错误码。
- **其他平台内置离线解密**（`src/PlatformDecrypt.cpp`，纯 C++ 实现，不联网、不依赖第三方库）：
  - 酷狗 `.kgm` / `.kgma` / `.vpr`：读取文件头里的密钥与数据偏移，按酷狗 KGM V3 / VPR 掩码逐字节还原
  - 网易云 `.ncm`：用内置 AES-128-ECB 解开 RC4 密钥，跳过元数据与封面后按密钥盒 XOR 还原音频
  - 酷我 `.kwm`：读取文件头里的数字密钥并生成 32 字节掩码后 XOR 还原
  - 喜马拉雅 / 虾米 `.xm`：解析 `ifmt` 文件头里的格式、偏移和密钥后解密
  - 解密后按真实音频头自动判断输出后缀；辅助算法参考了开源项目 unlock-music（MIT）及其 KgmWasm 的公开实现
- **Android 版实现**（`android/`，原生 Java + Android SDK，不依赖 Gradle / AndroidX）：`MainActivity` 使用 `layout/activity_main.xml`（竖屏单列）与 `layout-land/activity_main.xml`（横屏左右双栏，控件 ID 一致），旋转时保留文件列表、设置与转换任务并重播过渡动画；使用系统 SAF（`ACTION_OPEN_DOCUMENT` / `ACTION_OPEN_DOCUMENT_TREE`）选择文件、文件夹与自定义输出目录；`Decryptor.java` 逐字节移植 `PlatformDecrypt.cpp` 的 KGM / VPR / NCM / KWM / XM 离线算法；`UpdateChecker.java` 启动时访问 GitHub `releases/latest` 并弹窗，点击更新时优先检测 Gitee 下载地址、不可用则回退 GitHub。
- 输出文件会检查文件头（`fLaC` / `OggS` / `ID3` 或 MP3 帧同步 / `RIFF WAVE` / `ftyp`），防止把失败产物当成成功。
- 同名冲突自动加 ` (2)`；`跳过已存在的文件` 打开时直接跳过。
- 界面全黑白：`QPalette` + QML `palette` 两层都改成了白/黑/灰；品牌图标采用旧版黑底白三竖条图形，下方配一行「Zero Open Music」小字。

## 许可证与致谢

- 本项目遵循 **GPL-3.0**（见 `LICENSE`），派生自 [louhui-hello/openmusic](https://github.com/louhui-hello/openmusic)。
- `src/OpenQQmusic/host.c` 来自原项目；`src/OpenQQmusic/client_dll.c` 为本版本新增的客户端协同桥接模块；`QQMusicCommon.dll` 等文件版权归腾讯所有，仅从本机 QQ 音乐安装目录复制，不在源码里分发。
- 酷狗 / 网易云 / 酷我 / 喜马拉雅离线解密算法参考了 [unlock-music](https://github.com/unlock-music)（MIT）公开实现；`src/PlatformDecrypt.cpp` 为独立 C++ 重写。
- 请只转换你自己合法获得的音乐文件，遵守各音乐平台用户协议和当地法律。