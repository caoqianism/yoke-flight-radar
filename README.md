# Yoke Flight Radar · 桌面航班雷达

**[中文在线配置](https://caoqianism.github.io/yoke-flight-radar/?lang=zh) · [English setup](https://caoqianism.github.io/yoke-flight-radar/?lang=en) · [English guide](README.en.md)**

把 ChipYoke c3mini 变成一台 320 × 240 的桌面航班显示器。薄荷绿的光束每 6 秒扫过一圈，只有金色飞机旁显示呼号，与右栏同步，边缘小箭头预告即将进出的飞机。普通航班每 30 秒换一架，距离、高度和地速用同一字号显示。

**v1.0.0-rc3-ui3a** · ESP32-C3 · ST7789 · [下载候选固件](https://github.com/caoqianism/yoke-flight-radar/releases/tag/v1.0.0-rc3-ui3a) · [刷写步骤](FLASH.md)

实况更新之间，屏幕根据地速和航向估算位置。相对坐标最多推算 35 秒，其他坐标最多 10 秒。数据延迟时飞机可能暂时停住。估算只用于显示，不参与提醒或计数。呼号可以覆盖地名，靠近边界时自动换边。

![相同的 C 绘图代码生成的演示动画，北向上，右侧为经过倒计时和高度](docs/radar.gif)

上图由固件绘图代码在电脑上逐帧生成。使用旧金山湾区底图，飞机、航班号和起降机场均为模拟数据。

## 浏览器安装与配置

在连接 Yoke 的电脑上，用桌面 Chrome 或 Edge 打开[双语配置台](https://caoqianism.github.io/yoke-flight-radar/)。默认跟随浏览器语言，右上角可随时切换。关闭串口监视器，连接原生 USB 数据线，选择 Espressif USB 串口。无需安装 Python。

1. **[刷机](https://caoqianism.github.io/yoke-flight-radar/?lang=zh)**。仅适用于 ChipYoke c3mini、ESP32-C3、4 MB 闪存及下方指南中的屏幕接线。网页检查芯片、保护状态和容量，备份整机。确认下载的文件为 4,194,304 字节后再安装。安装会替换引导程序、分区表和应用，可能影响原有数据。请先阅读[恢复指南](FLASH.md)。刷完自动回读三份镜像并检查启动。已装 RC3 UI3a 请跳过此步。
2. **[Wi-Fi 与实况](https://caoqianism.github.io/yoke-flight-radar/?lang=zh#wifi)**。填写 2.4 GHz Wi-Fi、可用的航班数据地址和观测中心。重设网络会清除设备旧地图。若想保留配置或使用演示模式，直接进入地图。
3. **[地图](https://caoqianism.github.io/yoke-flight-radar/?lang=zh#map)**。定位或输入经纬度，选择样式与量程，预览后写入。重启后会核对地图，点击「读取状态」检查实况。手机及不支持 Web Serial 的浏览器仍可预览和导出地图。

网页从本站下载固件和开源依赖，使用 [Espressif esptool-js](https://github.com/espressif/esptool-js) 与 [Web Serial](https://developer.chrome.com/docs/capabilities/serial)。密码、接口地址和地图通过 USB 发给设备。设备配置未加密，备份可能包含密码，请勿上传。示例位置为上海，航班为模拟数据。**真实航班需自备接收机或兼容数据服务**。

## 离线工具

**[下载含固件和离线地图工具的 ZIP](https://github.com/caoqianism/yoke-flight-radar/releases/download/v1.0.0-rc3-ui3a/yoke-flight-radar-v1.0.0-rc3-ui3a-esp32c3.zip)**，完整解压后在电脑上打开 `tools/map.html`。地图工具和航班数据可以分开使用。如果准备接入实况，请先按下文配置网络，再设置地图。重设网络会移除已保存的地图。

![离线制图工具，选择观测中心、雷达样式与范围](docs/settings.png)

1. **选位置**。输入 WGS84 十进制度数，南纬或西经使用负数。也可点击「使用当前位置」并允许浏览器定位。网页在本机处理坐标，定位服务由浏览器和操作系统提供。
2. **选视图**。默认经典方屏，也能切换圆形。量程可选 25、45、90、120 km，指中心到最外刻度的距离。方屏的四个角还能显示更远的目标。可单独开关底图、主干道、尾迹和过顶提醒，提醒范围可选 3、5、8 km。
3. **看预览**。修改位置或量程会重新制图。内置图层包含海岸、河流、湖泊、一级行政线、部分主干道和主要城镇。想看当地的区县边界，可叠加自己的 WGS84 GeoJSON 文件。没有匹配要素时显示网格。
4. **写入设备**。退出串口监视器，连接 Yoke 原生 USB，在支持 [Web Serial](https://developer.chrome.com/docs/capabilities/serial) 的桌面浏览器中点「写入 Yoke」，选择 Espressif 设备。收到确认后设备会重启，工具重新连接并核对校验值。以后换城市无需刷固件。

如果浏览器不能访问串口，或 Yoke 插在另一台电脑上，选择「导出地图包」，把文件带到连接 Yoke 的电脑上，再运行以下命令。请将 PORT 与文件名换成实际值。

```sh
python -m pip install pyserial
python tools/upload.py PORT yoke-45km.ymap
```

方屏默认使用平滑地名。RC2 用户请关闭「平滑地名」或先升级。旧地图仍可用，重新生成并写入可获得新字形。圆屏使用标准地名。字体取决于浏览器可用字体，地名过密时优先保留靠近中心的可用标签。

地图包包含中心坐标，请勿公开上传。设备保存一张地图。地图上传使用分块确认、CRC32 和写后回读，最大 5,600 字节。如果出现 `ERR storage`，请先备份设备，尝试减少本地图层，勿直接擦除原厂分区。取消勾选「底图」后写入网格也会移除上次的底图。

### 离线地图的来源

[项目附带的 Natural Earth 数据](https://github.com/nvkelso/natural-earth-vector/tree/v5.1.2/geojson) 为 1:10m 比例尺、v5.1.2 版，按[来源的公共领域说明](https://www.naturalearthdata.com/about/terms-of-use/)使用。数据经过简化，县界、道路和小城镇可能缺失。自选 GeoJSON 支持 FeatureCollection、Feature、点、线、多边形及其组合。地名取自点或属性 `center`、`centroid` 和 `name`。英文界面优先使用 name_en、NAME_EN 或 name:en，中文优先使用 name_zh 或 name:zh，缺少翻译时沿用原名。请使用自己有权使用的数据，并核对坐标系。工具不会将导入的文件发送至网络。

`tools/atlas.js` 已预生成。需要复现时，在项目根目录执行 `python tools/build_atlas.py`。生成脚本从 Natural Earth 仓库下载六个固定版本的文件并校验 SHA-256。普通使用无需运行此步骤。


## 看懂屏幕

| 即将经过 | 进入 5 km 范围 |
| --- | --- |
| ![T- 倒计时](docs/screen.png) | ![近距离脉冲](docs/overhead.png) |

- **左侧**以观测点为中心，北向上。机头表示航迹方向，未知方向显示空心方块。淡蓝色飞机低于 3,000 m，金色飞机对应右栏选中航班。
- **边缘**的薄荷绿箭头朝内，橙色箭头朝外。按最新位置、航迹和地速估算未来 120 秒穿越方形或圆形显示边界的位置，最多显示四个互不拥挤的提示。仅考虑速度超过 100 km/h 的航班。入场预报需要数据源覆盖屏幕外，尚未入场的飞机不计入 AC。转弯或数据延迟会改变结果。
- **右侧**显示呼号、航线、机型、水平距离、气压高度和地速。没有航线或机型信息时显示占位符。距离单位为 km，高度为 m，速度为 km/h。
- **T-** 以当前地速和航迹做直线估算，显示距最近点的时间。只提示预计 5 分钟内到达设定提醒范围内的最近点且速度超过 100 km/h 的航班。飞机转弯后结果会变化。
- **OVERHEAD** 表示水平距离已进入提醒范围（默认 5 km），优先跟踪最近一架。普通航班每架显示 30 秒。距离排序变化时保持选中同一架，目标离开或失效时立即换班，过顶和倒计时提醒优先。仅供桌面观赏，不用于导航、避碰或飞行决策。

## 三种使用方式

### 1. 离线看演示

首次刷写且未配置时进入 **DEMO**，无需网络或账号。9 架模拟飞机循环经过。右上角显示运行分秒。接入接收机后，同一位置显示按所设 UTC 偏移换算的接收机时间。

### 2. 接入自己的航班数据

Yoke 通过 Wi-Fi 请求 HTTP 或 HTTPS JSON。真实航班需要另备可访问的接收机或数据服务，设备自身不解码 1090 MHz 无线电信号。

在 ESP-IDF 终端或装有 pyserial 的 Python 环境中运行以下命令，替换 PORT 为 Yoke 原生 USB 串口。请先退出串口监视器。

```sh
python -m serial.tools.list_ports
python tools/setup.py PORT
```

按提示输入 2.4 GHz Wi-Fi 名称、WPA2 密码、HTTP 或 HTTPS 地址、观测点经纬度（先纬度）、半径 10–150 km、UTC 偏移分钟和亮度 5–100%。北京时间填 480。设备确认后自动重启。

**数据格式**

| 来源 | 预期数据 |
| --- | --- |
| [readsb](https://github.com/wiedehopf/readsb/blob/dev/README-json.md) 或 [dump1090](https://github.com/flightaware/dump1090/blob/master/README-json.md) | 地址示例 `http://receiver/data/aircraft.json`。顶层 `now` 为 Unix 秒，`aircraft` 数组每项需要 `hex, lat, lon, seen_pos`。可选 `flight, t, alt_baro, gs, track, from, to`。英尺和节自动换算。 |
| 早期 Yoke 中转格式 | 顶层 `ts` 为 Unix 秒，`ac` 每行依次为 ID、呼号、航线、机型、向东公里、向南公里、航迹角、米、公里每小时。默认以初次设置的中心作为固定原点。如果观测中心与中转站不同，配置时追加 `--relay`，输入中转站原点经纬度。 |

HTTP 约每 4 秒读取，HTTPS 约每 8 秒读取，另加传输时间。HTTPS 会先通过网络校时，再校验证书和快照时间。单次响应上限 48 KiB。只支持未压缩的 HTTP 200 JSON，不跟随重定向。设备只保留范围内最近 24 架的短尾迹。大站点可在接收机端先做区域筛选。旧格式须让中转端先剔除过期目标与地面车辆。

兼容原厂 Wi-Fi 配置的 Yoke 可用 `python tools/setup.py PORT --saved-wifi` 在设备端复用原有网络槽位。没有兼容配置时用普通设置命令。该选项可与 `--relay` 同时使用。请只对本人的设备启用。

**隐私** · 配置仅通过 USB 写入。密码不会出现在命令参数、源文件或屏幕上。此构建的 NVS 未加密，请保管好设备和备份。HTTP 仅连接可信局域网服务，勿使用含口令或令牌的网址。清除本程序配置并返回演示可运行 `python tools/setup.py PORT --reset`，此操作不等同于安全擦除整片 Flash。

### 3. 在局域网模拟一次接收

在电脑上启动随附的模拟器，将 LAN_IP 替换成本机局域网地址。

```sh
python tools/simulator.py --bind LAN_IP
```

配网时填写 `http://LAN_IP:8080/data/aircraft.json`，纬度和经度都填 0。屏幕应显示 **TEST** 和 8 架模拟飞机。停止模拟器后，画面应清空航班。测试完可用上面的重置命令退出。

## 状态排查

| 标记 | 含义及处理 |
| --- | --- |
| WIFI / SYNC | 检查 Wi-Fi。HTTP 等待两份时间戳递增的快照，HTTPS 需要网络校时。 |
| LIVE / CLEAR SKY | 已收到有效快照。范围内没有目标时显示 CLEAR SKY，有入场预告时显示 INBOUND。HTTP 下时钟依赖数据源，无法独立鉴别延迟回放。 |
| STALE | readsb / dump1090 时间戳约 20 秒未推进，旧式中转格式为 75 秒。旧飞机停止显示，不会切换到模拟数据。 |
| FEED ERR / TOO BIG | 检查 HTTP 或 HTTPS 地址、JSON 格式、响应体大小。连续失败后重试等待时间延长至 20 秒。 |
| NVS ERR | 检查分区和配置。固件不会自动清空 NVS。 |

## 开发

网页源文件、构建和测试方法见 [web](web/README.md)。

使用 [ESP-IDF v5.5.6 的 ESP32-C3 环境](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c3/get-started/index.html)。编译不需要私有服务、Wi-Fi 密码或外部地图。

```sh
idf.py build
sh tests/run.sh
sh tools/preview.sh /path/to/map.ymap
```

主机测试需要 C 编译器、zlib 开发头文件与 Python 3，会复用 IDF 自带的 cJSON。生成动图另需 FFmpeg。绘图采用两个 320 × 24 的 RGB565 缓冲区交替 DMA 传输，共 30 KiB。右栏使用 [Barlow Semi Condensed](https://github.com/google/fonts/tree/main/ofl/barlowsemicondensed) 字形，随源码附带 [SIL OFL 1.1 许可](licenses/Barlow-OFL.txt)。实时状态旁的秒数表示数据距上次更新的时间。重新生成字形时，按 `tools/panel_font.py` 文件头的说明操作，普通编译无需安装字体。

仓库只包含航班显示固件、配套工具和模拟数据。正式使用需自备数据源。未包含私人站点、商业数据接口、天气或云中转服务。

## RC3 UI3a 验证

在一台 ChipYoke c3mini 上更新应用并逐字节读回，保留原分区、网络和 45 km 英文方形地图。两批实况数据、9 张回读画面中，金色呼号始终与右栏一致，约 30 秒后同步换班。网页安装、确认备份及写入流程在模拟串口测试。完整浏览器真机安装记录见下方 RC2 部分。

## RC2 实机验证范围

在一台 ChipYoke c3mini 上保留现有分区表，只更新应用区。测试了无底图网格、自动底图、90 km 圆形地图和 45 km 方形地图，重启后核对视图校验值。方形视图连续三批实况的时间戳和选中呼号均与数据源匹配。早期测试使用 Python 上传工具。另在同一台设备上通过 Linux Chrome for Testing 和正式配置网页完成整机安装。网页下载的 4 MiB 备份与独立读回一致，三份固件均通过回读。使用原厂 Wi-Fi 槽位保存网络配置后，通过网页写入带自选图层的 45 km 方形地图，核对地图校验值与实况数据。手填新密码仅通过模拟串口测试。

这台设备开启串口时会重启。读取状态时网页会保持同一连接，最多等待约 25 秒以确认联网。未覆盖所有硬件批次、浏览器和长期运行情形。

## 开源许可

项目自有代码采用 [MIT 许可](LICENSE)，署名 caoqianism。Barlow 字形适用 [SIL OFL 1.1](licenses/Barlow-OFL.txt)。第三方组件保留各自的许可，见[网页许可清单](https://caoqianism.github.io/yoke-flight-radar/licenses.txt)。地图来源见上方说明。接入的航班数据不包含在代码许可内。
