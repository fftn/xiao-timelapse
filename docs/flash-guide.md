# AirS3 高清固件刷机说明

适用于配有 OV3660 的 Seeed Studio XIAO ESP32-S3 Sense（8 MB Flash）。刷入后默认每 60 秒拍一张 2048 × 1536 的 JPEG，插 USB 时暂停定时拍摄，拔掉 USB 后开始电池拍摄。

## 下载与准备

- 下载 `airs3-hd-v0.1.0.bin`。这是包含引导程序、分区表和应用的合并镜像，刷写地址为 **0x0**。
- 使用能传输数据的 USB-C 线。备份已有 Flash 配置。刷写会覆盖板上镜像涉及的 Flash 区域，TF 卡是独立存储。可在断电后取出 TF 卡，等刷完再装回。
- 插入 FAT32 格式的 TF 卡。如果使用已有 `camera.ini`，将 `photo_mode` 设为 `hd` 或删掉该项以使用默认高清模式。电池模式需要设备的 USB 检测接线，详见 [仓库 README](https://github.com/fftn/xiao-timelapse#usb-供电检测)。

## 刷写

安装 Python 3 后，在固件文件所在目录执行以下命令。Windows 如使用 `py` 启动 Python，可把两处 `python` 换成 `py`。

```sh
python -m pip install "esptool>=5,<6"
python -m esptool --chip esp32s3 --port PORT write-flash 0x0 airs3-hd-v0.1.0.bin
```

把 `PORT` 替换为设备连接后出现的串口，例如 macOS 的 `/dev/cu.usbmodem1101`、Linux 的 `/dev/ttyACM0` 或 Windows 的 `COM3`。刷写前关闭占用串口的监视器。如果连接失败，按住 BOOT、短按 RESET，再松开 BOOT，重新查看串口名称后重试。

## 验证

1. 确认 esptool 写入校验通过。板子若未自动运行，短按 RESET。
2. 插 USB 并用 115200 波特率打开串口。发送 `?`，应看到 `mounted=1 interval=60` 和 `PHOTO_MODE=hd`。发送大写 `T` 可在插 USB 时试拍一张。串口会同时传输 JPEG 二进制，终端可能显示乱码。
3. 拔掉 USB，装有电池的设备会按分钟拍照。TF 卡上的照片位于 `CAPTURE` 目录。

`airs3-enclosure-stl.zip` 内含上盖、底壳、板卡内托和背托，单位为毫米。按自己的设备与耗材重新切片。下载文件的 SHA-256 列在 `SHA256SUMS.txt`。
