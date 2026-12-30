const phrases = {
  "平滑地名（方屏，RC3+）": "Smooth labels (square, RC3+)",
  "薄荷绿箭头朝内，橙色箭头朝外，预告未来两分钟的进出。旧版 RC2 请关闭平滑地名。": "Mint arrows point in, orange arrows point out. Markers forecast the next two minutes. Turn off smooth labels on RC2.",
  "Yoke 航班雷达 · 设备配置": "Yoke Flight Radar · Device setup",
  "航班雷达配置台": "Flight radar setup",
  "当前浏览器可以预览和导出地图。刷机与配置请在连接 Yoke 的电脑上，用 Chrome 或 Edge 打开此页。": "Preview and export maps here. To install or configure a device, open this page in desktop Chrome or Edge on the computer connected to your Yoke.",
  "屏幕预览": "Display preview",
  "上海示例": "Shanghai sample",
  "尚未读取设备": "Device not checked",
  "读取状态": "Read status",
  "模拟航班每 30 秒切换。连接 Yoke 后可读取实机状态。": "Simulated flights rotate every 30 seconds. Connect your Yoke to read its status.",
  "刷机": "Install",
  "地图": "Map",
  "安装雷达固件": "Install radar firmware",
  "用 USB 数据线将 Yoke 直连这台电脑，关闭其他串口工具。点击连接后，选择 Espressif USB 串口。": "Connect the Yoke to this computer with a USB data cable. Close other serial tools, then select the Espressif USB port when prompted.",
  "全新安装会覆盖引导程序、分区表和应用，可能影响原有数据。备份可能包含密码，请私下保管。": "Installation replaces the bootloader, partition table and app. Existing data may be lost. Keep the backup private. It may contain passwords.",
  "我已核对设备为 ChipYoke c3mini": "I checked that this is a ChipYoke c3mini",
  "连接并下载整机备份": "Connect and download backup",
  "请核对下载的备份为 4,194,304 字节。": "Check that your backup is 4,194,304 bytes.",
  "重新下载": "Download again",
  "已保存备份，确认覆盖原固件": "I saved the backup and agree to overwrite the firmware",
  "退出": "Cancel",
  "开始刷机": "Install firmware",
  "已安装 RC3 UI2，直接配置 Wi-Fi →": "Already on RC3 UI2? Set up Wi-Fi →",
  "无法连接或需要恢复设备？": "Connection or recovery help",
  "换一根支持数据的线，确认串口未被占用。若设备有 BOOT 和 RESET，按住 BOOT，点按 RESET 再松开 BOOT，重新连接。若已手动进下载模式，刷完请重新插拔。": "Try a USB data cable and close other serial tools. If your board has BOOT and RESET buttons, hold BOOT, tap RESET, release BOOT and connect again. After manual download mode, unplug and reconnect the board once flashing finishes.",
  "硬件引脚与恢复指南 ↗": "Pinout and recovery guide ↗",
  "接入实时航班": "Connect a live feed",
  "准备 2.4 GHz Wi-Fi 和你自己的航班数据地址。没有接收机？可以直接用演示模式体验地图。": "Use a 2.4 GHz Wi-Fi network and your own flight feed. You can also skip this step and try a map in demo mode.",
  "Wi-Fi 名称": "Wi-Fi name",
  "Wi-Fi 密码": "Wi-Fi password",
  "使用本机原厂 Yoke 已保存的 Wi-Fi 槽位": "Reuse the factory Yoke Wi-Fi slots on this device",
  "航班数据地址": "Flight feed URL",
  "支持 readsb、dump1090 或 Yoke 中转。仅使用可信地址，不含凭证或查询参数。": "Use readsb, dump1090 or a Yoke relay. Use a trusted URL without credentials or query parameters.",
  "格式说明 ↗": "Feed format ↗",
  "时区、亮度与中转站原点": "Time zone, brightness and relay origin",
  "UTC 偏移 · 分钟": "UTC offset · min",
  "亮度 · %": "Brightness · %",
  "为相对坐标数据指定中转站原点": "Specify the origin for a relative-coordinate feed",
  "原点纬度": "Origin latitude",
  "原点经度": "Origin longitude",
  "写入会替换网络设置并清除旧地图。重启后请在第 03 步重新写图。密码经 USB 发送，设备上的配置未加密。": "Saving replaces the network settings and clears the map. Write the map again in step 03. Credentials travel over USB and are stored unencrypted on the device.",
  "连接并写入网络设置": "Connect and save network",
  "保留现有设置，直接配地图 →": "Keep current settings and set up a map →",
  "选择观测空域": "Choose your airspace",
  "观测中心 · WGS84": "Center · WGS84",
  "使用当前位置": "Use my location",
  "纬度 °N": "Latitude °N",
  "经度 °E": "Longitude °E",
  "当前为上海示例。请定位或修改坐标，或": "Shanghai preview. Enter coordinates, use your location or",
  "使用示例位置": "use the sample",
  "经典方屏": "Square",
  "圆形雷达": "Circle",
  "中心到最外刻度": "Distance to outer scale",
  "底图": "Map",
  "主干道": "Roads",
  "尾迹": "Trails",
  "过顶提醒": "Overhead alert",
  "叠加本地 GeoJSON": "Add local GeoJSON",
  "可同时添加多个 WGS84 边界、水系或地名文件。": "Select one or more WGS84 files with boundaries, waterways or place names.",
  "移除本地图层": "Remove local layers",
  "连接并写入地图": "Connect and write map",
  "导出地图包": "Export map",
  "换地图无需重刷或配网。地图包包含所选坐标，请妥善保管。": "You can change maps without reinstalling or changing Wi-Fi. Keep map files private. They contain the chosen coordinates.",
  "配置与制图在浏览器本地完成，定位由浏览器提供。仅供观赏。": "Setup and map processing run locally. Your browser provides location. For display only.",
  "开源许可": "Licenses",
  "离线包 ↗": "Offline kit ↗",
  "下载失败，请检查网络后重试。": "Download failed. Check your connection and retry.",
  "固件校验不符，已停止。请刷新页面。": "Firmware checksum mismatch. Reload the page.",
  "识别芯片": "Identifying chip",
  "仅支持 ESP32-C3，已停止。": "Only ESP32-C3 is supported. Stopped.",
  "检测到安全启动、受限下载或加密配置，已停止。": "Secure boot, restricted download or encryption detected. Stopped.",
  "未能确认 4 MB Flash，已停止。": "Could not confirm 4 MB flash. Stopped.",
  "备份整机": "Backing up device",
  "备份长度不符，未写入。": "Incomplete backup. Nothing written.",
  "镜像验证失败。": "Image verification failed.",
  "写入固件 · 请勿拔线": "Writing firmware · Keep USB connected",
  "回读验证": "Checking flash contents",
  "回读不一致，请保留备份并重新刷写。": "Readback mismatch. Keep your backup and retry installation.",
  "设备没有回应，请检查固件版本和串口占用。": "No response. Check the firmware and close any serial monitors.",
  "USB 已断开": "USB disconnected",
  "浏览器不支持 Web Serial。请用电脑 Chrome 或 Edge，或导出地图包后使用 upload.py。": "Use desktop Chrome or Edge, or export a map and use upload.py.",
  "正在识别 Yoke…": "Checking Yoke…",
  "正在写入 ": "Writing",
  "已保存，正在等待重启并核对…": "Saved. Waiting for restart and verification…",
  "已保存，设备读回一致。校验值 ": "Saved. Checksum verified",
  "已收到保存确认。重启后未能读回，请重新连接核对。": "Saved. Reconnect to verify after restart.",
  "未完成写入。": "Write incomplete."
};
const translations=[];
const textNodes=document.createTreeWalker(document,NodeFilter.SHOW_TEXT);
while(textNodes.nextNode()){
  const node=textNodes.currentNode, zh=node.data, key=zh.trim();
  if(Object.hasOwn(phrases,key))translations.push(en=>node.data=en?zh.replace(key,phrases[key]):zh);
}
function setLanguage(en) {
  document.documentElement.lang=en?'en':'zh-CN';
  for(const apply of translations)apply(en);
  const button=document.getElementById('language');
  button.textContent=en?'中文':'English';
  button.lang=en?'zh-CN':'en';
  document.getElementById('pwd').placeholder=en?'WPA2 · 8–63 bytes':'WPA2 · 8–63 字节';
  for(const [sel,zh,english] of [['#steps','配置步骤','Setup steps'],['canvas','Yoke 雷达屏幕模拟预览','Yoke radar preview'],['#radius','过顶范围','Alert distance']])
    document.querySelector(sel).setAttribute('aria-label',en?english:zh);
  document.getElementById('recovery').href=en?'https://github.com/caoqianism/yoke-flight-radar/blob/v1.0.0-rc3-ui2/README.en.md#recovery':'https://github.com/caoqianism/yoke-flight-radar/blob/v1.0.0-rc3-ui2/FLASH.md';
  document.querySelector('a[href*="#2-"],a[href*="#feed"]').href=en?'https://github.com/caoqianism/yoke-flight-radar/blob/v1.0.0-rc3-ui2/README.en.md#feed':'https://github.com/caoqianism/yoke-flight-radar#2-接入自己的航班数据';
}
const choice=new URLSearchParams(location.search).get('lang');
setLanguage(choice==='en'||(choice!=='zh'&&!navigator.language.toLowerCase().startsWith('zh')));
