# COMP0221 CW1 · LILYGO ESP32 LoRa swarm

ESP-IDF 6.1 工程，目标芯片为 ESP32，LoRa 驱动使用 RadioLib 7.3.0。默认运行单板自测，组号 **7**。正式组号在 `idf.py menuconfig → COMP0221 swarm → Team ID` 修改，源码默认值在 [main/Kconfig.projbuild](main/Kconfig.projbuild)。

| 任务 | 周期 | FreeRTOS 优先级 | 职责 |
| --- | --- | --- | --- |
| Physics | 20 ms | 5 | 用固定步长更新 XYZ、速度和 yaw，通过队列发布最新状态 |
| Swarm control | 100 ms | 4 | 根据有效邻居选择最小 `node_id`，计算 leader 轨迹或 follower 指令 |
| Radio I/O | 10 ms 轮询 | 3 | 初始化 SX1276、校验 47 字节 LoRa 状态包、维护邻居表和控制发包间隔 |
| MQTT telemetry | 500 ms | 2 | 将状态转换为课程 JSON，发送到 `COMP0221/swarm/0/state` |

Physics 的邮箱操作使用零等待时间，串口、无线和 MQTT 操作在其他任务执行。3D 模型使用米和秒，保持水平运动沿 yaw，前向加速上限 2 m/s²、垂直加速上限 1 m/s²，边界处理范围为 0–100 m。正式模式下，LoRa 序号每次按 32 个在 NVS 里先预留，设备重启后从下一个未使用块继续。无线周期取配置值和单包 airtime 的 100 倍中较大者，发包后加小幅随机延迟。有效邻居超时取该最短周期的 3.5 倍。

## COM6 单板自测

在 VS Code 打开工程，运行 `ESP-IDF: Open ESP-IDF Terminal`，然后执行：

```powershell
idf.py build
idf.py -p COM6 flash monitor
```

串口 115200，退出 monitor 用 `Ctrl+]`。自测在板上将两个模拟邻居的已认证状态包交给正式接收逻辑，同时 SX1276 进入仅接收模式。板内 MQTT 3.1.1 测试接收端监听 `127.0.0.1`，供同一块板上的 ESP-MQTT 客户端通过 TCP 连接和发布。日志包括：

- `PHYSICS_CHECK ... result=PASS` 和每 50 个周期的 `PHYSICS_50HZ`。
- `RADIO_READY` 和两位模拟邻居的 `RX_VERIFIED source=local`。
- `LEADER` 显示 A → B → 本机 → A 的切换。
- `BROKER_RX` 提供接收端实际收到的 MQTT topic 和 payload。

关闭 monitor 后可直接保存并验证串口输出。ESP-IDF Python 环境需要 `pyserial` 和 `cryptography`。

```powershell
python tools/check_self_test.py evidence/COM6-swarm-self-test.log --capture COM6
```

## 三人排练

排练预置使用小组交接的 team 42、868.3 MHz、SF7、250 kHz、CR 4/5、5 dBm 及课程 NTP 和 broker。先确认组号没有撞组。三人核对相同的无线参数和密钥来源，各板的 `node_id` 在 live 下由本板 MAC 决定。包 A、B、C 的串口工具按板号使用，三人各自运行正常 CW1 固件。 [排练分工与采集清单](REHEARSAL.md)

- 在 ESP-IDF 终端运行下面第一行，在 **COMP0221 swarm** 填本机课程 Wi-Fi 和小组的练习密钥。凭据保存到 Git 忽略的 `sdkconfig.rehearsal.local`。
- 用第二行编译。核对自己的实际串口后，才用第三行刷入并打开 monitor。

```powershell
idf.py -B build/r -D SDKCONFIG=sdkconfig.rehearsal.local -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.rehearsal' menuconfig
idf.py -B build/r build
idf.py -B build/r -p COM6 flash monitor
```

正常起机后查看 `BOOT mode=live`、`RADIO_READY`、`RADIO_SCHEDULE`、`NTP_SYNC` 和 `MQTT_CONNECTED`，再核对 `LORA_TX`、`RX_VERIFIED source=lora` 和课程 visualiser。正式演示前在同一配置页改为助教分配的 0–19 组号、868.5 MHz 和讲义的默认值。完整现场顺序见 [DEMO.md](DEMO.md)。

## 验证和写作资料

- [Team 7 整理包 ZIP](https://github.com/tneverlandz7/networking_project_drone/blob/main/output/archives/COMP0221-CW1-Team7.zip) · [内容和验证范围](PACKAGE_CONTENTS.md)
- [Team 7 单板联调结果和原始串口日志](evidence/SWARM_SELF_TEST.md)
- [最初的板卡启动和定时验证](evidence/BRINGUP.md)
- [Lab 10 演示流程与现场排查](DEMO.md) · [英文助教问答](DEMO_QA.md)
- [英文技术报告 PDF](output/pdf/COMP0221-CW1-Team7-Technical-Report.pdf) · [可编辑报告](REPORT.md)
- [英文 Blog 文章](BLOG_POST.md)
