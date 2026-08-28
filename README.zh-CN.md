# M5Stack StopWatch 版 Codex Micro

[English](README.md)

把 **M5Stack StopWatch Dev Kit C152** 变成一个实验性的 Codex Micro 控制器和
Codex 额度仪表盘。

![466 x 466 原生仪表盘预览](artifacts/dashboard-preview-v2-round.png)

## 它能做什么

- 显示 Agent 状态。
- 显示本周 Codex 剩余额度和 reset 倒计时。
- 显示电池、充电/Dock 状态，并区分 Codex、BLE 和额度同步是否真正健康。
- Agent 完成时变为绿色并播放柔和提示音。
- 左侧实体键用于按住说话（Push to talk）。
- 右侧实体键用于进入或退出 Voice Chat。
- 点击中央大圆盘发送当前输入。
- 在全屏向上、右、下、左滑动，模拟 Codex Micro 摇杆的四个可自定义方向。
- 实体键和触屏操作提供振动反馈。
- 支持 BLE 保持在线的桌面休眠，以及长按确认的旅行关机。
- 可选地通过 USB 把 StopWatch 自带麦克风提供给 Mac。

控制操作使用 Codex Micro 兼容的 BLE HID 通道。额度数据则由 Mac 上的本地
companion 通过项目自有的 BLE GATT 通道单独发送。手表不会保存 OpenAI token。

## 使用要求

- **M5Stack StopWatch Dev Kit，SKU C152**。本移植不支持其他 M5Stack 设备。
- 一台支持蓝牙、运行 macOS 14 或更高版本的 Mac。
- 首次刷机所需的数据 USB-C 线；默认版本日常使用走无线连接，可选麦克风版本在
  录音时需要保持 USB 连接。
- Swift 5.10 或更高版本（Xcode 15.3 Command Line Tools 或更新版本）和
  PlatformIO Core。缺少工具时，Codex 会先解释将要进行的安装并征得同意。
- 支持 Codex Micro 的 ChatGPT Desktop，以及已经登录的本地 Codex 会话。
- 本地 Codex App、Codex CLI，或其他能够运行终端命令的本地 coding agent。

## 推荐安装方式：直接交给 Codex

这是本项目的主要安装方式。项目不会分发预编译的 macOS App、DMG 或 PKG。
Codex 会直接在用户的 Mac 上从源码构建固件和 companion，并把设备专属的信息
留在本地。

### 第一步：在本机打开仓库

下载本仓库的 ZIP 并解压，或用 Git clone，然后在 Codex Desktop 中打开这个
folder。仓库应该放在准备与 StopWatch 配对的那台 Mac 上。

### 第二步：连接 StopWatch

使用支持数据传输的 USB-C 线连接 C152。如果电脑还连接着其他开发板，不要猜测
哪个串口属于 StopWatch。

### 第三步：把下面这段话粘贴给 Codex

```text
请帮我把这个项目安装到真实的 M5Stack StopWatch Dev Kit C152 上。

开始前完整阅读 AGENTS.md 和 README.zh-CN.md。请自主完成安装流程，但严格遵守：

1. 先做只读检查，确认 macOS、C152 硬件、现有构建工具，以及刚刚接入的准确串口。
2. 不要构建或启用麦克风、USB Audio、BLE Audio、diagnostics 或其他暂缓实验；
   只使用 m5stack-stopwatch 固件环境。
3. 安装任何缺失依赖之前先向我解释。不要向我索要 OpenAI API key、登录 cookie、
   access token 或其他凭据。
4. 先向我展示 M5Stack 官方恢复出厂固件链接，再完成固件编译。
5. 刷机前再次解析并报告准确的 /dev/cu.* 端口，只针对这一次设备写入征求确认。
6. 刷机后使用 `python3 scripts/serial_probe.py <准确端口> --seconds 30 --expect
   CODEX_MICRO_STOPWATCH_READY` 验证启动标记，再引导我完成 macOS 蓝牙配对。
7. 帮我给 ChatGPT 开启 Input Monitoring，并配置 ChatGPT Desktop：左键 = Push to
   talk，Command Key 4 = Toggle voice chat，中间 = Send；四个滑动方向由我选择。
8. 从源码编译 Swift 额度 companion。先用 demo discovery 找出这台 Mac 看到的
   CoreBluetooth UUID，再把真实额度写入绑定到这一台设备。
9. 如果我同意开机自动运行，只在本机生成 app wrapper 和 LaunchAgent。路径、UUID、
   日志和生成的 app 都不能进入 Git。
10. 分别验证两个实体键、中央 Send、四向滑动、Agent 颜色、完成提示音、振动、
    真实额度和 reset 更新。没有在真机观察到的结果必须明确标成未验证。
```

仓库中的 [AGENTS.md](AGENTS.md) 为 Codex 提供持续生效的安装和隐私边界，因此
用户不需要在提示词里解释所有实现细节。Claude Code 等其他本地 coding agent
也可以按照同一套说明工作，但本项目默认并主要面向 Codex。

### 可选：把 StopWatch 作为 USB 麦克风（实验性）

默认版本仍使用 Mac 的麦克风。如果希望使用 StopWatch 自带麦克风，可以让 Codex
安装独立的 `usb-mic` 构建。它在 macOS 中显示为 **Codex StopWatch Mic**，
格式是 48 kHz、16-bit、mono 输入。这个版本不提供 USB
speaker；Mac 未在传输麦克风音频时，手表仍会播放本地 Agent 完成提示音；录音流
活跃时则会跳过提示音。固件仍然包含 BLE 控制和仪表盘。

在 Codex 中打开仓库后，粘贴：

```text
请把可选 USB 麦克风版本安装到我的 M5Stack StopWatch C152 真机上。
先完整阅读 AGENTS.md 和 README.zh-CN.md。使用 `pio run -d usb-mic` 构建隔离的
usb-mic PlatformIO 项目，不要增加 USB speaker/output endpoint；可以保留现有的
仅在空闲时播放的本地完成提示音。刷机前遵守文档中的官方恢复
路径和准确端口确认规则。这个 target 使用独立而且较大的工具链；开始前先说明首次
构建所需的下载、时间和磁盘空间。刷机后不要寻找默认固件的串口 READY 标记，而要
确认 macOS 输入设备中出现“Codex StopWatch Mic”、独立验证 BLE/HID，并帮我做一次
很短的本地录音测试。不要把录音、设备标识或本机路径提交到 Git。
```

安装后，在 **系统设置 > 声音 > 输入** 中选择 **Codex StopWatch Mic**。
ChatGPT Desktop 的 Push to talk 和 Voice Chat 触发动作仍通过蓝牙发送，语音样本则
通过 USB 进入 Mac。

两个版本都使用 Bluedroid 承载 Codex Micro BLE。如果切换固件后 macOS 仍缓存旧的
HID descriptor，请仅忽略属于 StopWatch 的 **Codex Micro**，然后重新配对。本项目
一次只支持一个处于连接状态的 Micro：可以保留真实 Codex Micro 的配对记录，但安装、
验证和使用 StopWatch 时应先将实体键盘断开或关机。

### 第四步：完成可见的系统授权

Codex 会完成终端工作，但 macOS 仍可能要求用户亲自：

1. 同意安装缺失的构建工具。
2. 在刷机前确认准确的设备端口。
3. 在 **系统设置 > 蓝牙** 中配对 **Codex Micro**。
4. 在 **系统设置 > 隐私与安全性 > 输入监控** 中允许 **ChatGPT**，然后退出并
   重新打开 ChatGPT。
5. 允许本机生成的 companion 使用蓝牙。
6. 在 **ChatGPT Desktop > Settings > Codex Micro** 中配置按键动作。

## 控制方式

| StopWatch 输入 | 上报的控制 | 推荐的 Codex 动作 |
| --- | --- | --- |
| 按住左侧实体键 | Mic key `ACT10` | Push to talk |
| 按一下右侧实体键 | Command Key 4 `ACT09` | Toggle voice chat |
| 点击中央额度圆盘 | Send key `ACT12` | 发送输入框消息 |
| 向上滑动 | 摇杆上 | 用户自定义 |
| 向右滑动 | 摇杆右 | 用户自定义 |
| 向下滑动 | 摇杆下 | 用户自定义 |
| 向左滑动 | 摇杆左 | 用户自定义 |
| 点按红色电源键 | 桌面休眠 / 唤醒 | BLE 提醒保持在线 |
| 快速双击红色电源键 | 旅行模式关机 | 电源键或接入 USB 后冷启动 |
| 按住中央表盘 6 秒 | 带警告的备用旅行关机 | 电源键或接入 USB 后冷启动 |

开发时使用的 ChatGPT Desktop 版本只显示一个 Mic key 设置，没有独立的
`ACT10`/`ACT11` 配置。因此右侧实体键有意映射为可配置的 Command Key 4，
而不是第二个 Mic switch。

电池供电时，屏幕会在两分钟后变暗、五分钟后进入桌面休眠；接入 USB 电源后会
自动进入 Dock Mode，并把这两个时间延长到十分钟和三十分钟。默认无线固件会在
桌面休眠时关闭 AMOLED/音频/马达共用电源轨，但保持 BLE 在线；可选 USB 麦克风
固件为了继续录音，会保持共用电源轨开启，并使用亮度归零式桌面休眠。旅行模式使用
PM1 真关机，因此在
按电源键或接入 USB 重新启动前，设备会错过 Agent 在线提醒。红键双击由固件先
显示关机提示并释放 HID，再请求 PM1 关机；长按红色电源键仍保留为硬件恢复 /
下载模式手势。中央表盘六秒长按是一个更难误触、带屏幕警告的备用入口。

原生渲染器和两种固件已经通过当前的构建检查，但这些检查无法验证真实电源切换。
C152 真机的休眠 / 唤醒与关机循环测试仍待完成；在完成验证清单前，请把相关时间与
唤醒行为视为实验性能力。

## 额度 companion 与隐私

Codex Micro HID 接口本身不包含账户额度。Swift companion 会使用用户已有的
本地登录状态启动 Codex App Server，读取 `account/rateLimits/read`，并且只向
明确绑定的手表发送以下小型快照：

- 剩余百分比；
- reset 倒计时；

它不会向手表发送 API key、access token、账户标识、prompt、任务文本或音频。
设备 MAC、CoreBluetooth UUID、用户名、home 路径和日志都属于本机安装数据，
绝不能提交到仓库。更多内容见 [companion 文档](companion/README.md)和
[GATT 协议](docs/COMPANION_PROTOCOL.md)。

BLE 配对采用平台的 Just Works 流程，没有 passkey 身份验证。请只在可信环境中
使用；Mac 或手表更换所有者时，应删除旧配对。

## 手动编译与刷机

推荐使用前面的 Codex 安装流程。维护者也可以使用
[PlatformIO Core](https://docs.platformio.org/en/latest/core/index.html) 手动构建：

```sh
pio run -e m5stack-stopwatch
pio device list
```

找出连接 C152 后新出现的准确串口。先完成构建并阅读 M5Stack 的
[StopWatch 官方恢复出厂说明](https://docs.m5stack.com/en/guide/restore_factory/stopwatch)，
然后才向已经确认的端口刷写：

```sh
pio run -e m5stack-stopwatch --target upload --upload-port /dev/cu.YOUR_C152_PORT
```

不要复制其他用户文档中的串口。启动成功时串口会输出：

```text
CODEX_MICRO_STOPWATCH_READY
```

请用同一个已确认的串口核对该标记：

```sh
python3 scripts/serial_probe.py /dev/cu.YOUR_C152_PORT --seconds 30 \
  --expect CODEX_MICRO_STOPWATCH_READY
```

随后在 macOS 中配对 **Codex Micro**，打开 ChatGPT Desktop，并按照上表配置。
如果 macOS 缓存了旧 HID descriptor，请在 Mac 上忽略该设备、重启手表，再重新
配对。

如需可选的纯输入 USB 麦克风版本，请遵守相同的准确端口确认和恢复步骤，然后使用：

```sh
pio run -d usb-mic
pio run -d usb-mic -e m5stack-stopwatch-usb-mic --target upload \
  --upload-port /dev/cu.YOUR_C152_PORT
```

它启动后，普通 USB 串口会被音频接口取代。首次干净构建会下载并编译一套独立的
ESP32 工具链，可能需要几分钟和较多临时磁盘空间。这个固件没有普通 USB 串口，
因此找不到 `CODEX_MICRO_STOPWATCH_READY` 属于正常现象。以后更新时，Codex 可以
通过 companion 的加密 `--enter-bootloader` 命令让设备自动进入下载模式，再核对
新出现的串口；M5Stack 的手动恢复手势仍作为兜底。

### 手动运行额度 companion

```sh
cd companion
swift build -c release

# 只写入演示数据，并打印这台 Mac 看到的 UUID。
.build/release/codex-watch-companion --demo --verbose

# 只在本机替换占位符，绝不能提交生成的 UUID。
.build/release/codex-watch-companion \
  --device-id YOUR_COREBLUETOOTH_UUID --watch --interval 60
```

默认每 60 秒刷新一次真实额度，低于固件 180 秒的 stale 阈值；如果当前 reset 时间更早，
companion 会在 reset 边界后立即再取一次，避免 C152 长时间显示上一个窗口。

如需登录后自动运行，让 Codex 在本机创建可选的 app wrapper 和当前用户的
LaunchAgent。仓库只提供通用模板，不包含任何用户生成的配置或预编译 companion。

## 常见问题

### 找不到 C152 串口

- 更换确认支持数据传输的 USB-C 线和接口。
- 断开其他开发板，重新列出端口，再只连接 C152。
- 如果现有固件无法启动，按照 M5Stack 官方 download mode 和恢复出厂流程操作。

### ChatGPT 能看到 Micro，但按键没有作用

- 在 **系统设置 > 隐私与安全性 > 输入监控** 中允许 ChatGPT，然后退出并重新打开。
- 断开其他正在工作的 Codex Micro；本项目一次只支持一个 active Micro。
- 暂时退出可能占用或拦截 HID 的键盘 remapper 或安全工具，再重新连接。

### 蓝牙设置中看不到 Codex Micro

- 重启手表后重新扫描。
- 先删除 Mac 上已有的旧 **Codex Micro** 配对。
- 默认固件应通过串口确认 `CODEX_MICRO_STOPWATCH_READY`；USB 麦克风固件没有普通
  USB 串口，应分别验证音频接口与 BLE/HID。

### 右键界面有反应，但没有进入 Voice Chat

在 ChatGPT Desktop 中把 **Command Key 4** 设置为 **Toggle voice chat**。
本移植的右键发送 `ACT09`，不是 `ACT11`。

### 屏幕显示 `SYNCING MAC`，或者额度已经 stale

- 确认 companion 正在已经配对的 Mac 上运行。
- 重新运行 demo discovery，并绑定那台 Mac 当次打印的准确 UUID。
- 不要复制其他电脑上的 UUID；CoreBluetooth 标识属于本地主机。

## 致谢、许可证与商标

本项目在 MIT License 下改编了
[`imliubo/codex-micro-4-core2`](https://github.com/imliubo/codex-micro-4-core2)
的部分 BLE 兼容层。感谢原作者的工作；相关 attribution 保留在 [LICENSE](LICENSE)
和 [NOTICE.md](NOTICE.md) 中。StopWatch UI、电源逻辑、额度 companion 和可选 USB
麦克风是本移植新增的部分。Space Mono 继续使用 `assets/fonts/OFL.txt` 中的 SIL
Open Font License 1.1。

OpenAI 关于原始设备的说明见
[Codex Micro](https://learn.chatgpt.com/docs/features/codex-micro)，companion 所用的
本地客户端接口见 [Codex App Server](https://learn.chatgpt.com/docs/app-server)。

所有名称和标识只用于说明兼容性。版权归属、协议风险、安全、免责声明和商标说明
见 [NOTICE.md](NOTICE.md)。

## 实验性低延迟 Wi-Fi 麦克风

隔离的 `wifi-mic` 环境从 C152 实体麦克风采集 48 kHz、16 位、单声道 PCM，
每 10 ms 通过 AES-256-GCM 认证 UDP 发送到 Mac；BLE 只保留按键、滑动、Agent
状态和额度。它没有 USB Audio、BLE Audio、网络扬声器或音频输出 endpoint。

Mac 使用源码构建的 input-only `C152 Wireless Mic` HAL 插件与 Swift 桥接。桥接在
两包预缓冲后临时切换输入并触发本机 AIv2t，松开左键后保留 100 ms 尾音，再恢复
原来的准确输入设备。右键继续使用用户现有的 Codex“创建新对话”绑定。

Bridge 会发布与现有网络密钥绑定的 `_c152host._udp` Bonjour 服务。只要 C152 与
Mac 仍在同一局域网，C152 会自动发现 Bridge 当前的 IPv4 地址和端口；Mac 的 DHCP
地址变化或 Bridge 重启后，不再需要通过 USB 重新配网。换到不同 Wi-Fi 仍需写入新的
网络凭据。开始请求等待 Bridge 的认证响应时，手表显示 `CONNECTING`；收到响应后才
显示 `LISTENING`。等待超过一秒会停止采集、丢弃旧地址并按上限五秒的退避自动发现。
本机安装脚本还会安装 AIv2t 存活保护：AIv2t 退出或 Mac 重启后会被自动重新启动，
让本机直连接收器在下一次语音前恢复。

```sh
pio run -d wifi-mic -e m5stack-stopwatch-wifi-mic
cd wireless-audio && swift test && swift build -c release
scripts/build_driver.sh
```

刷机前阅读 [M5Stack 官方恢复说明](https://docs.m5stack.com/en/guide/restore_factory/stopwatch)，
重新比较 `/dev/cu.*`，只把唯一新增的 C152 下载端口传给 `--upload-port`。Wi-Fi
凭据、随机密钥、恢复标记、LaunchAgent、日志、设备标识和音频都只留在本机，不能
提交。最终应分别验证无线认证、input-only 枚举、短时内存音频、BLE/HID、AIv2t、
输入恢复和传输延迟；未在真机观察到的项目必须标为“未验证”。

### 可选方案 3：直接注入 AIv2t

已经安装兼容版 `AIv2tCustomizer.dylib` 时，本机私有 `bridge.json` 可增加：

```json
{"audioMode":"aiv2t-direct"}
```

此模式继续使用相同的 C152 `m5stack-stopwatch-wifi-mic` 固件、设备到 Mac 的认证
UDP 和 20 ms 预缓冲，因此切换模式不需要刷机。桥接不会切换 macOS 默认输入，也
不会选择 `C152 Wireless Mic`；它改为把经过抖动缓冲的 48 kHz 单声道 PCM 发送到
AIv2t 进程内的仅回环接收器。接收器用本机私有的 `loopbackKeyBase64` 验证每个包，
并在认证 reset 后回复 ACK。桥接收不到 ACK 时不会触发 AIv2t。

AIv2t 私有 `AudioRecorder.stop()` 只在 arm64 符号、函数开头指纹和 recorder 布局都
匹配当前已验证版本时才会安装内存 hook。未知版本或 AIv2t 更新后会自动停用直接
注入，不修改原始录音缓冲；运行下列命令可在不触发录音的情况下验证兼容性和 ACK：

```sh
cd wireless-audio
swift build -c release
.build/release/c152-audio-bridge --config "$HOME/Library/Application Support/C152WirelessMic/bridge.json" --dry-run
```

删除 `audioMode` 或改回 `virtual-input` 即恢复方案 1。Core Audio input-only 驱动可
保留作为回退，但直接注入模式使用独立的本机端口，不与驱动争用。音频只存在内存
中，单次会话最长 120 秒；配置、密钥、LaunchAgent、日志和测试音频仍不得提交。

### 摇晃撤销最近一次语音输入

无线语音停止且识别文字出现在 ChatGPT 输入框后，C152 会在 Mac 确认同一个前台、
可编辑输入框确实发生变化后，开启 60 秒的摇晃撤销窗口。一次有意的左右往返摇晃
只撤销这一段尚未发送的语音文字；下一次语音、点击发送、手动修改输入框、切换应用、
Wi-Fi 重连、桌面休眠或超时都会立即作废，不能继续撤销更早的内容。

首次使用需要在 **系统设置 > 隐私与安全性 > 辅助功能** 中允许本机生成的
**C152 Wireless Audio Bridge**。桥接只在 ChatGPT（bundle ID `com.openai.codex`）
位于前台且同一可编辑输入框仍匹配时发送一次 Command-Z；不会向其他应用发送，
也不会自动重试。输入框和识别文字只在内存中计算 SHA-256 摘要，不写日志、不保存、
不发给 C152。

摇晃被接受后屏幕先显示 `UNDO…`。只有 Mac 验证输入框已经恢复到语音前状态后，
C152 才显示约 900 ms 的 `UNDONE` 并短振一次；失败显示 `UNDO FAILED`，不会发出
成功振动。检测只在屏幕正常唤醒时运行，不会从桌面休眠唤醒设备，也不改变现有 BLE、
电源键、休眠、背部指示灯和下载模式行为。

Bridge 必须先更新再刷入新固件。新 Bridge 仍接受没有 generation 的旧 Start 包，
但将其按 generation 0 处理并关闭摇晃撤销，因此可以安全回退旧固件。回退本功能时，
先刷回上一版 Wi-Fi 固件，再恢复上一版 Bridge；macOS 的辅助功能授权可保留，也可以
在系统设置中手动移除。
