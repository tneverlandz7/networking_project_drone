# COMP0221 CW1 ESP32 起步工程

这个工程用于在 LILYGO 的 ESP32 上确认启动、串口和 FreeRTOS 的 20 ms 调度周期。目标芯片为 `esp32`，本地工具链为 ESP-IDF 6.1。

## 编译和上板

在 VS Code 打开这个目录，运行 `ESP-IDF: Open ESP-IDF Terminal`，然后执行以下命令。电脑上的 LILYGO USB 串口为 `COM6`。

```powershell
idf.py build
idf.py -p COM6 flash monitor
```

串口速率是 115200。退出 monitor 用 `Ctrl+]`。如果只是查看已刷入的程序，运行 `idf.py -p COM6 monitor`。换电脑或串口后，把 `COM6` 改成实际端口。

## 验收输出

- 每次启动时出现一行 `BOOT`，显示目标芯片、核心数和 ESP-IDF 版本。
- 之后约每秒出现一行 `TIMING`。每行汇总 50 个实际周期，`target_us` 为 `20000`，另外给出最短、平均和最长的周期。
- `timing_probe` 用 `xTaskDelayUntil()` 按固定周期唤醒。它通过长度为 1 的队列交出统计，串口输出在优先级更低的主任务里执行。
- [上板验证记录](evidence/BRINGUP.md)和[原始串口日志](evidence/COM6-50Hz-bringup.log)用于验证起步固件。

## Demo 和写作资料

- [Lab 10 演示流程、故障排查和问答练习](DEMO.md)
- [技术报告结构与测量表](REPORT_TEMPLATE.md)
- [Blog 提纲](BLOG_OUTLINE.md)

## 接着做 CW1

1. 根据 Lab 8 实现 position、velocity 和 yaw 更新，并保留这套定时观测。先测 25 mm/s 持续 10 秒时移动约 250 mm，再测转向、加速和边界。
2. 接入你自己在 Week 7 使用的状态包和 freshness 逻辑，用两块板验证对收与重启后重新加入。根据班级约定配置 SX1276。
3. 加上 neighbour table 和 swarm control，并通过课程 MQTT visualiser 验证 2 Hz 的状态更新。
4. 按 Lab 10 彩排 leader 掉线和 follower 重启，保存每块板自己的串口日志。
