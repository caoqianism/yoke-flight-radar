# Yoke c3mini 刷写指南

RC3 UI3a 候选版适配 ESP32-C3、4 MB Flash 布局、ST7789 横屏 320 × 240、原生 USB Serial/JTAG。其他同名板型请先核对。下载 ZIP 后先解压，以下命令均在解压目录运行。

| SCLK | MOSI | CS | DC | RST | BL |
| --- | --- | --- | --- | --- | --- |
| GPIO4 | GPIO6 | GPIO7 | GPIO3 | GPIO2 | GPIO21 |

**写入会替换原有应用、引导程序和分区表。** 先备份整片 Flash，确认可恢复。若设备启用了安全启动、Flash 加密或不允许读回，请停止并遵循该设备的维护流程。不要把备份上传到 GitHub。

下列命令使用 ESP-IDF v5.5.6 随附的 esptool 4.x。也可在独立 Python 虚拟环境安装。把 PORT 替换为设备实际串口。关闭其他占用串口的软件并核对设备身份。

```sh
python -m pip install 'esptool>=4.8,<5' pyserial
python -m serial.tools.list_ports
python -m esptool --chip esp32c3 --port PORT flash_id
python -m esptool --chip esp32c3 --port PORT read_flash 0 ALL backup-private.bin
```

确认 Flash 为 4 MB 且备份文件恰为 4,194,304 字节。妥善保管备份，并校验发布包中的三份镜像。

```sh
shasum -a 256 -c SHA256SUMS
python -m esptool --chip esp32c3 --port PORT write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 yoke_flight_radar.bin
```

三个镜像分别写入，不主动全片擦除。旧分区布局不同仍可能损坏旧数据。重启后检查屏幕方向、颜色、演示模式及 USB 配置。详见 [使用说明](README.md)。

从源码构建时，完成相同的备份与核对，再在工程根目录执行 `idf.py -p PORT flash`。

## 回退

仅在同一块未加密的板上使用刚备份并验证过的完整镜像。回退会覆盖板上全部内容，包括后续设置。

```sh
python -m esptool --chip esp32c3 --port PORT write_flash 0x0 backup-private.bin
```


## 从 RC1、RC2 或 RC3 更新

核对板型并完成上述完整备份后，如果设备已运行本仓库的 RC1、RC2 或 RC3、当前应用确实从 0x10000 启动，且应用分区足以容纳新版，可以只写应用镜像。其他分区布局请先核实，不要直接套用偏移。

```sh
python -m esptool --chip esp32c3 --port PORT write_flash 0x10000 yoke_flight_radar.bin
```

重启后先确认网络与航班数据，再通过 `tools/map.html` 写入地图。更新地图无需再次运行 esptool。

平滑地名需要 RC3 或更新版本。现有 RC2 地图可继续使用。降级前请先关闭平滑地名并写入兼容地图。
