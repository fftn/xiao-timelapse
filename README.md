# XIAO ESP32-S3 Sense 定时相机

适配 OV3660、8 MB PSRAM 和 Sense 扩展板 TF 卡槽。默认每 60 秒保存一张 2048 × 1536 JPEG。高清模式使用 JPEG 质量参数 8、自动白平衡和锐度 +1，初始化后等待 500 ms 并丢弃两帧。电池供电时，每次唤醒依次挂载 TF 卡、初始化摄像头、拍照和写卡。随后让 OV3660 待机，释放摄像头驱动、卸载 TF 卡并进入深睡。RTC 保存下一个拍摄时刻与批次编号，拍摄和写卡时间计入设定间隔。

写卡时先同步并关闭临时文件，再重新打开逐字节比对。完全一致后改名为 JPG。

## 从零开始

已有设备可从 [v0.1.0 下载页](https://github.com/fftn/xiao-timelapse/releases/tag/v0.1.0) 获取预编译的高清固件和打印件。刷写步骤见 [刷机说明](docs/flash-guide.md)。

1. 使用 XIAO ESP32-S3 Sense、OV3660 和 FAT32 格式的 TF 卡。装机前核对下文的 USB 检测分压接线。
2. 安装 [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)，克隆仓库，在仓库根目录执行下列命令。
3. USB 连接设备。用 `pio device list` 确认串口，替换命令中的 `<PORT>`（macOS 如 `/dev/cu.usbmodem1101`，Windows 如 `COM3`）。串口未出现时，按住 BOOT 再短按 RESET，松开 BOOT 后重新识别。

```sh
pio run -e battery24
pio device list
pio run -e battery24 -t upload --upload-port <PORT>
pio device monitor --port <PORT> --baud 115200
```

在串口输入 `?`。当前交付设备对应 `battery24`，插 USB 时应显示 `mounted=1 interval=60 upload=0` 和 `PHOTO_MODE=hd`。拔掉 USB 后开始按分钟拍摄并周期性进入深睡，接回 USB 后暂停。使用 TF 读卡器查看 `CAPTURE` 中的照片，插拔 TF 卡前先关闭设备电源。也可在 USB 待机时发送 `T` 试拍，参见下文的高清试拍命令。

| 构建环境 | 行为 |
| --- | --- |
| `battery24` | 当前交付固件。固定 60 秒，USB 待机，支持 USB 试拍和 TF 续航日志。 |
| `xiao_sense` | 支持配置拍摄间隔及 USB 供电时自动上传。上传后按回执删除本地文件。 |

机壳设计、STL 和装配说明见 [AirS3](mechanical/enclosure/README.md)。固件和外壳可独立修改。

## 查看最近的拍摄记录

插回 USB 后，用 115200 波特率打开串口，发送半角问号 `?`。设备会返回最近 64 条 RTC 事件。复位或断电可能清空记录。第二列为 RTC 毫秒计数，用相邻记录之差计算间隔。

- `timer` 表示定时唤醒，`ext1 4` 表示 GPIO2（D1）高电平唤醒。
- `capture` 表示开始拍照，`verified` 后的数字为回读一致并成功改名的 JPEG 字节数。
- `sleep` 表示准备进入深睡，结合下一条唤醒原因判断是否成功。USB 供电期间，`xiao_sense` 保持唤醒并继续按周期拍摄，`battery24` 暂停定时拍摄。
- `usb` 表示 D1 电平，`upload` 表示是否配置上传。

### USB 唤醒滤波复测

串口状态中的 `filter=v1` 标识本次固件。USB 断开时等 D1 连续低电平 800 ms 再睡眠，普通定时拍照后不加这段等待。进入深睡前设置 RTC 的 GPIO 唤醒滤波位。外部唤醒后记录原始 `ext1` 掩码，再复核 D1。若高电平未持续 100 ms 且随后连续低电平达到 150 ms，记录 `rejected`。距离拍摄还超过 250 ms 时直接再睡，跳过挂载 TF 卡。启动上传任务前也检查连续高电平。

统计时将 `rejected` 与它之前的 `ext1` 算作一次外部唤醒。即使软件拒绝了脉冲，芯片也已经醒过一次。对比相近时长的电池运行记录，分别检查额外外部唤醒次数、定时拍摄间隔、回读结果，以及重新插线后是否出现 `ext1 4 usb=1` 并保持供电。

## 配置 TF 卡

使用 FAT32 卡。首次使用时把 `config/camera.ini.example` 复制到卡根目录并命名为 `camera.ini`。修改后重新上电生效。

| 配置项 | 用途 |
| --- | --- |
| `photo_mode` | 缺省为 `hd`。使用 `standard` 切回 1600 × 1200、JPEG 质量参数 12、等待 300 ms 并丢弃一帧。两种固件均支持此项。 |
| `interval_seconds` | 1 至 86400 的整数，单位为秒。缺省为 60。实际频率受拍摄和写卡速度限制，错过的时刻直接跳过。 |
| `wifi_ssid`、`wifi_password` | 可用的 2.4 GHz Wi‑Fi 名称和密码。值直接填写，无需引号。 |
| `upload_url` | 接收 JPEG 的完整 HTTPS 地址。证书需受固件内置的公共根证书信任。 |
| `bearer_token` | 接口要求 Bearer 认证时填写。配置文件以明文保存在 TF 卡上。 |

缺少配置文件时仍按默认间隔拍摄。`battery24` 仅读取 `photo_mode`，其余配置适用于 `xiao_sense`。配置上传地址和 SSID 后启用充电上传。冷启动通过 NTP 校时以验证 TLS 证书，网络需允许 DNS 和 NTP。

## USB 供电检测

按下图连接。D1 对应 GPIO2，使用外部分压下拉。摄像头和 TF 卡可同时使用。

```text
5V/VBUS ── 220 kΩ ──┬── D1 / GPIO2
                    │
                  330 kΩ
                    │
                   GND
```

USB 供电时检测点约为 3.0 V，拔线后由 330 kΩ 拉低。请先接好分压再配置上传。GPIO2 只能接分压中点。该触发方式在接普通充电器、充电宝或电脑时均适用，电池充满后可继续上传。板卡参考 [Seeed Sense 原理图](https://files.seeedstudio.com/wiki/SeeedStudio-XIAO-ESP32S3/new-res/202003753_XIAO%20ESP32S3%20Sense_v1.5_SCH_260226.pdf.pdf)。

## 照片与重试

设备把新照片写入 `/CAPTURE/B…/P000.TMP`，完成写入、同步并关闭文件后改为 `.JPG`。每个新目录最多容纳 256 张。突然断电可能留下临时文件，上传器会跳过。卡满时保留已有照片，下一个拍摄周期继续尝试写入。卡根目录已有的试拍文件不在上传队列中。

定时器和 GPIO2 高电平都可以从深睡唤醒设备。插线提前唤醒时沿用原拍摄时刻。检测到外接电源后设备连接 Wi‑Fi，扫描每个批次里的 JPEG。联网期间继续按设定间隔拍照。拔线时停止发起新传输，进行中的同步网络调用返回后关闭 Wi‑Fi。完成正在进行的文件操作后恢复电池深睡。重启后重新扫描 TF 卡，失败文件进入后续重试。

## 服务端接口约定

设备向 `upload_url` 发送 HTTPS POST，请求体为 JPEG 原始字节。请求头包含 `Content-Type: image/jpeg`、`X-Photo-Id` 和 `X-Photo-SHA256`。SHA‑256 采用 64 位小写十六进制。照片 ID 由设备标识、批次和文件名组成，同一文件重试时保持一致。配置令牌后还会发送 `Authorization: Bearer <token>`。

服务端应按收到的完整文件计算 SHA‑256，与请求哈希核对。照片及其 ID 成功持久化后，返回无正文的响应，格式如下。

```http
HTTP/1.1 204 No Content
X-Stored-Photo-Id: <本次照片 ID>
X-Stored-SHA256: <服务端计算并持久化的 SHA-256>
```

设备要求响应状态为 204，两个回执头各出现一次，值逐项匹配，并且 USB 仍供电、Wi‑Fi 仍连接，才删除对应的本地 JPEG。超时、普通 200、重定向、回执缺失和不匹配都会保留文件。服务端需按 ID 幂等处理并发和重试。相同 ID、相同内容已持久化时返回同一回执。相同 ID、不同内容时应报告冲突，保留已存数据。

## 编译与维护

在本目录使用 PlatformIO Core 运行以下命令。配置固定为 Espressif32 平台 7.0.1、Arduino 框架和 `seeed_xiao_esp32s3` 板型。

```sh
pio run -e battery24 -e xiao_sense
```

构建产物位于 `.pio/build/<环境名>/`。常规升级使用 PlatformIO 的 upload 目标。单独的 `firmware.bin` 是应用镜像，不能作为整片 Flash 镜像写入。

固件入口为 [src/main.cpp](src/main.cpp)。TF 卡写入及回读校验见 [src/storage.cpp](src/storage.cpp)，配置解析见 [src/settings.cpp](src/settings.cpp)，上传逻辑见 [src/upload.cpp](src/upload.cpp)，续航计数见 [src/battery24.h](src/battery24.h)。提交前编译两个环境，并在设备上复核 USB 待机、拔线拍摄、写卡和插线恢复。涉及上传的改动需接实际服务端验证回执行为。

交付版本已在 OV3660 上实拍校验 3 张 2048 × 1536 JPEG，约 135 KB/张，USB 试拍请求间隔 60 秒。相机释放阶段出现过驱动 DMA 报错，样片均通过写卡回读和 JPEG 解码验证。此前接近五天的续航记录来自标准分辨率固件，高清续航待实测。

## 1800 mAh 电池的 24 小时预算

默认每分钟一张，一天约 1440 张。按可用容量为标称容量的 90% 估算，一天可用 1620 mAh，允许的电池端平均电流为 67.5 mA。每分钟平均电流等于（清醒电流 × 清醒秒数 + 深睡电流 × 剩余秒数）÷ 60。清醒时间需包括启动、挂卡、相机预热、拍照、同步写入和卸载。

假设每分钟清醒 5 秒、清醒平均 180 mA、深睡 3 mA，一天约用 426 mAh。若每分钟清醒 10 秒、清醒平均 250 mA、深睡 20 mA，一天约用 1400 mAh。两组数值是情景估算。厂家给出的 Sense 深睡参考值为 3 mA；实际装上的 OV3660、TF 卡、接线和电池会影响整机结果。[Seeed 功耗规格](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)

实测时拔掉 USB，用电量计串接电池供电线，累计若干完整拍摄周期。连续 10 个一分钟周期低于 11.25 mAh，即满足上述一天的平均电流预算。

## 24 小时续航测试

单独构建环境 `pio run -e battery24`，默认环境仍为日常固件。测试版使用固定 60 秒间隔，不读取上传配置。USB 供电时待机，D1 连续低 800 ms 后另起一段，立即拍照，之后继续拍摄直至重新接入 USB。满 24 小时不自动停止，统计时取前 86400000 ms。24 小时内预计有 1440 张。USB 连续高 500 ms 后写入 usb 行并暂停。冷启动会开启新段，旧记录保留。

每段从 TF 根目录 TEST24.CSV 的 start 行开始。每张拍摄完成时追加 ok 或 fail 并同步文件。elapsed_ms 是相对本段开始的 RTC 时间。timer、ext1、rejected、mount_fail、attempts、saved、total_bytes、capture_ms、log_errors 是段内累计值。last_bytes 只对应本次。capture_ms 包含摄像头初始化、保存、回读和释放，不含整个启动和挂卡时间。ext1 包括正常插线，rejected 是其中被拒绝的次数。快速拒绝和挂卡失败先保存在 RTC，下一次成功写日志才落盘。突然断电可能丢失末尾事件。reset 记录本轮复位原因。电池电量和电流没有接入采集电路。

测试版 USB 待机时，串口发送大写 `T` 可试拍一张并保存到 TF 卡。该操作不计入电池续航日志。回读验证通过后，串口先输出 PHOTO 行（字节数、CRC32、传感器 PID、JPEG 质量、自动白平衡、锐度），紧随 JPEG 数据。安装 pyserial 后运行 `python3 tools/hd_trial.py 串口路径 已有输出目录`，可在高清模式下间隔 60 秒试拍三张。使用新的空目录以保留之前的样片。

在 macOS 或 Linux 上接回原 USB 口后，在本目录运行 `python3 tools/battery24.py <PORT>` 读取 CSV 和最近事件，保存到 logs。若已启动 --watch 则等该进程先读完。不要同时占用串口。断电后再接 USB 可从 TF 读取既有日志。时间以设备和电脑两边记录交叉核对。
