<img src="docs/app-icon.png" width="72" align="right" alt="">

# Sony Device Center 中文增强版

在 Windows 上查看 **WF-1000XM6** 的左右耳电量、充电仓状态和蓝牙编码，直接调节降噪、环境声及十段均衡器。

**[下载 Windows x64 便携版](https://github.com/cleanerkkk/sony-device-center/releases/download/v0.1.6-xm6.2/Sony-Device-Center-XM6.2-Windows-x64.zip)**　·　[版本说明与校验值](https://github.com/cleanerkkk/sony-device-center/releases/tag/v0.1.6-xm6.2)　·　[从源码构建](docs/xm6/build.md)　·　[Upstream README in English](README.en.md)

基于 [marconvcm/sony-device-center](https://github.com/marconvcm/sony-device-center) 的独立社区版本。当前版本为 **0.1.6-XM6.2**。本项目与索尼公司没有隶属或授权关系。

![中文概览页，分别显示左耳、右耳和充电仓的电量与状态](docs/xm6/overview.png)

## 开始使用

1. 在 Windows 蓝牙设置中连接 WF-1000XM6，确认它已出现在声音输出设备列表。
2. 完整解压下载的 ZIP。保留所有 DLL 和子文件夹，双击 `Sony Device Center\sony-device-center.exe`。
3. 在「概览」查看左右耳和充电仓。点击「降噪控制」可切换主动降噪、环境声与关闭，也可以调节环境声等级和人声聚焦。
4. 在「设置 → 显示语言」切换语言。简体中文系统首次启动默认使用简体中文，手动选择会保留。

便携版的应用程序未做代码签名。请从本仓库的 Releases 下载并[核对 SHA-256](docs/xm6/build.md#核对下载)。程序通过 Windows 蓝牙直接连接耳机，无需额外音频驱动。请避免同时运行另一份控制程序或 `sonyctl`。

## 看懂充电状态

| 界面显示 | 如何理解 |
| --- | --- |
| 在线 · 未充电 | 这只耳机已连接，并报告当前未充电。正常佩戴时通常如此。 |
| 充电中 / 已充满 | 耳机明确返回了相应状态。 |
| 离线 · 充电待确认 | 放回仓后耳机可能停止上报。此时用横线代替可能误导的 0%。 |
| 充电仓 | 显示最近一次由耳机转发的读数。电脑获取回复的时间可能晚于充电仓实际采样时间。 |
| 左右电量差异 | 双耳在线且相差至少 20 个百分点时提示检查。该阈值仅用于提醒。 |

想确认一只耳机有没有充进去电，可以让程序保持运行，另一只耳机留在仓外并保持连接。将待测耳机放入仓内，稍后取出并等待重连。概览会短暂显示断开前和重连后的读数。离线期间无法持续监测仓内充电过程。整机电量以在线耳机的较低有效读数为准。

## 声音与连接

- **均衡器** 支持 31 Hz 到 16 kHz 的十个频段和九个档位选项。拖动滑块会覆盖手动曲线。0 至 12 是耳机的原始调节档位，平直值为 6。
- **音频功能** 可控制 DSEE Extreme、智能免摘及摘下后自动关机。程序在写入后重新查询 WF-1000XM6，确认设置是否生效。
- **蓝牙编码** 显示耳机报告的编码。实际使用哪种编码取决于播放设备、驱动和耳机协商。此版本不包含第三方 LDAC 驱动。
- **连接恢复** 状态暂时缺失时，界面标注正在更新。控制通道连续三次查询没有回复时会自动重连。若音乐正常但读数停滞，先点「刷新状态」，再尝试「重连控制」。

![十段均衡器，展示预设、手动调节及频段分布](docs/xm6/equalizer.png)

两张界面图均由模拟耳机生成，电量和状态仅作演示。

## 验证范围

在 Windows 11 x64、WF-1000XM6 固件 2.0.5 上验证了蓝牙连接、电量、单耳入仓和重连、环境声与降噪、十段 EQ 读写、DSEE、智能免摘及自动关机选项的读回。充电标志的不同组合及控制通道持续无响应的恢复逻辑另有模拟测试覆盖。其他固件与机型尚需分别验证。

本次发布源码在 Qt 6.10.3、MinGW 13.1.0 下重新构建。150 项自动化测试中，149 项通过，1 项 Unix 套接字测试在 Windows 跳过。

## 来源与许可

- 上游项目 [Sony Device Center v0.1.6](https://github.com/marconvcm/sony-device-center/tree/v0.1.6)，遵循 [MIT 许可](LICENSE)。
- 简体中文适配基于 [Overbye 的贡献 #88](https://github.com/marconvcm/sony-device-center/pull/88)，本分支补充了耳机状态、均衡器和错误提示等翻译。
- 本分支包含 [WF-1000XM6 适配 #94](https://github.com/marconvcm/sony-device-center/pull/94) 及其后续增强。上游合并请求独立维护。
- Qt 库以动态链接方式使用。对应源码、许可和运行库说明见[第三方组件](docs/xm6/build.md#第三方组件)。Sony 及产品名称归各自权利人所有。
