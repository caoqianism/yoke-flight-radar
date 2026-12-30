# Yoke Flight Radar · 桌面航班雷达

把 ChipYoke c3mini 变成一台 320 × 240 的桌面航班显示器。薄荷绿的光束每 5 秒扫过一圈，金色小飞机标出下一架可能从头顶经过的航班。

**v1.0.0-rc1** · ESP32-C3 · ST7789 · [下载候选固件](https://github.com/caoqianism/yoke-flight-radar/releases/tag/v1.0.0-rc1) · [刷写步骤](FLASH.md)

![相同的 C 绘图代码生成的演示动画，北向上，右侧为经过倒计时和高度](docs/radar.gif)

图中是虚构的演示航班。动图由固件绘图代码在电脑上逐帧输出，未拍摄实体屏幕。这一版通过了 ESP-IDF 编译和主机测试，仍待实机验证。

## 看懂屏幕

| 即将经过 | 进入 5 km 范围 |
| --- | --- |
| ![T- 倒计时](docs/screen.png) | ![近距离脉冲](docs/overhead.png) |

- **左侧**以观测点为圆心，上北下南。四个等距圆环随量程变化。箭头表示地面航迹方向，空心方块表示航迹方向未知。橙色表示高度低于 3,000 m，金色表示当前选中。
- **右侧**显示呼号、航线、机型、水平距离、气压高度和地速。没有航线或机型信息时显示占位符。距离单位为 km，高度为 m，速度为 km/h。
- **T-** 以当前地速和航迹做直线估算，显示距最近点的时间。只提示预计 5 分钟内进入中心 5 km 范围且速度超过 100 km/h 的航班。飞机转弯后结果会变化。
- **OVERHEAD** 表示水平距离已在 5 km 内，优先跟踪最近一架。其余时间每 5 秒轮换目标。仅供桌面观赏，不用于导航、避碰或飞行决策。

## 三种使用方式

### 1. 离线看演示

首次刷写且未配置时进入 **DEMO**，无需网络或账号。9 架模拟飞机循环经过。右上角显示运行分秒。接入接收机后，同一位置显示按所设 UTC 偏移换算的接收机时间。

### 2. 接入自己的航班数据

Yoke 通过 Wi-Fi 请求局域网 JSON。真实航班需要另备可访问的接收机或数据服务，设备自身不解码 1090 MHz 无线电信号。

在 ESP-IDF 终端或装有 pyserial 的 Python 环境中运行以下命令，替换 PORT 为 Yoke 原生 USB 串口。请先退出串口监视器。

```sh
python -m serial.tools.list_ports
python tools/setup.py PORT
```

按提示输入 2.4 GHz Wi-Fi 名称、WPA2 密码、HTTP 地址、观测点经纬度（先纬度）、半径 10–150 km、UTC 偏移分钟和亮度 5–100%。北京时间填 480。设备确认后自动重启。

**数据格式**

| 来源 | 预期数据 |
| --- | --- |
| [readsb](https://github.com/wiedehopf/readsb/blob/dev/README-json.md) 或 [dump1090](https://github.com/flightaware/dump1090/blob/master/README-json.md) | 地址示例 `http://receiver/data/aircraft.json`。顶层 `now` 为 Unix 秒，`aircraft` 数组每项需要 `hex, lat, lon, seen_pos`。可选 `flight, t, alt_baro, gs, track, from, to`。英尺和节自动换算。 |
| 早期 Yoke 中转格式 | 顶层 `ts` 为 Unix 秒，`ac` 每行依次为 ID、呼号、航线、机型、向东公里、向南公里、航迹角、米、公里每小时。沿用中转服务的原点，设备经纬度对此格式无效。 |

每隔约 4 秒读取一次，单次响应上限 48 KiB。只支持未压缩的 HTTP 200 JSON。设备只保留范围内最近 24 架的短尾迹。大站点可在接收机端先做区域筛选。旧格式须让中转端先剔除过期目标与地面车辆。

**隐私** · 配置仅通过 USB 写入。密码不会出现在命令参数、源文件或屏幕上。此构建的 NVS 未加密，请保管好设备和备份。仅连接可信局域网 HTTP 服务，勿使用含口令或令牌的网址。清除本程序配置并返回演示可运行 `python tools/setup.py PORT --reset`，此操作不等同于安全擦除整片 Flash。

### 3. 在局域网模拟一次接收

在电脑上启动随附的模拟器，将 LAN_IP 替换成本机局域网地址。

```sh
python tools/simulator.py --bind LAN_IP
```

配网时填写 `http://LAN_IP:8080/data/aircraft.json`，纬度和经度都填 0。屏幕应显示 **TEST** 和 8 架模拟飞机。停止模拟器后，画面应清空航班。测试完可用上面的重置命令退出。

## 状态排查

| 标记 | 含义及处理 |
| --- | --- |
| WIFI / SYNC | 检查 Wi-Fi，等待两份时间戳递增的快照。 |
| LIVE / CLEAR SKY | 已接收递增快照。空域内没有有效目标时显示 CLEAR SKY。时钟依赖数据源，无法独立鉴别延迟回放。 |
| STALE | 时间戳约 20 秒没有推进。旧飞机停止显示，不会切换到模拟数据。 |
| FEED ERR / TOO BIG | 检查 HTTP 地址、JSON 格式、响应体大小。失败后重试间隔逐渐延长至 32 秒。 |
| NVS ERR | 检查分区和配置。固件不会自动清空 NVS。 |

## 开发

使用 [ESP-IDF v5.5.6 的 ESP32-C3 环境](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/get-started/index.html)。编译不需要私有服务、Wi-Fi 密码或外部地图。

```sh
idf.py build
sh tests/run.sh
sh tools/preview.sh
```

主机测试需要 C 编译器与 Python 3，会复用 IDF 自带的 cJSON。生成动图另需 FFmpeg。绘图采用两个 320 × 24 的 RGB565 缓冲区交替 DMA 传输，共 30 KiB。仪表数字由 `tools/digits.py` 从折线生成 4 位抗锯齿字形。

仓库只包含航班显示固件、配套工具和模拟数据。候选版未包含地区底图、天气、云中转服务或网页配置后台。
