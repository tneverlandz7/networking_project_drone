# Lab 10 三人演示流程

## 上台前

按实体板认角色。A 尾号 7D0C，初始 leader。B 尾号 D380，全程在线并在 A 过期后接任。C 尾号 B0F0，随 A 上电一起重启。若你拿的是 B 实体板，就讲 B 的部分。之前在本机 COM6 识别到的是 A。详细日志和截图清单见 [REHEARSAL.md](REHEARSAL.md)。

三人先彩排一整轮，用对应的串口采集工具。保存 `BOOT mode=live`、`RADIO_READY`、`RADIO_SCHEDULE`、`NTP_SYNC`、`MQTT_CONNECTED`。每板能指出其他两板的 verified RX，课程 visualiser 上能对上三块板及验证状态。排练配置见 [README.md](README.md)。正式演示按助教分配的组号设置。

## 演示顺序

| 顺序 | 现场怎么做 | 现场说什么或展示什么 |
| --- | --- | --- |
| 1，约 1 分钟 | 介绍三块板、组号及本组安全环节。 | “A initially leads. B stays online and is next in the ID order. C is the follower we will reboot.” |
| 2，约 2 分钟 | 各人展示本机的四项任务、两条递增 TX、两个组员各至少一条 verified RX、邻居数为 2。 | 读出本板日常日志的两条序号，指出来自两个真实节点的 `source=lora`。展示真实 MQTT 画面和每节点状态。 |
| 3，约 3 分钟 | 等助教示意后 A 断电。等 B、C 都记录新 leader B。B 保持在线，A 上电和 C 重启同时进行。 | B 用两次收到真实邻居的时间，给出 A、C 重新入表的证据。确认三节点重新可见，最终三板都选 A。 |
| 4，约 3 分钟 | 展示本组已获同意并提前测试过的课程安全环节。 | 给助教实际起止、守方观察和普通固件恢复记录。课程 MQTT 记录来自正常节点。 |
| 5，每人约 3 分钟 | 每人讲自己的源码、验证过程和排错。 | 说清任务频率、优先级与队列，讲 2–3 个亲身调试实例和一项安全设计，说明结论来自什么数据。 |

## 可以先展示的证据

- COM6 单板记录了 1,150 个 50 Hz physics 周期，位移检查通过，板内 MQTT 为 2.00 Hz，模拟邻居触发 A → B → 本机 → A。用它解释源码行为。 [实测摘要](evidence/SWARM_SELF_TEST.md) · [原始串口](evidence/COM6-swarm-self-test.log)
- 组员给的三板 RAM 诊断同一轮每板 TX 3/3、从另外两块各 RX 3/3，证明近距离无线链路曾工作。正式 CW1 三板画面、MAC 对照、选举、恢复和课程 MQTT 要用本次正常固件的日志展示。
- 默认排练预置的最短发送间隔是 10 秒。收到的 frame 若触发 airtime 限制，以实际 `RADIO_SCHEDULE` 为准。根据程序的 3.5 倍超时，10 秒配置对应 35 秒。现场以 `LEADER` 日志判定改选完成。

## 现场排查

- **有 TX、没看到真实 RX。** 核对 team、868.3/868.5 MHz、BW、SF、CR、sync word 和天线。正式应用和 RAM 诊断的同步字不同。
- **有 RX、没入表。** 先看明确的拒绝日志，区分 CMAC、timestamp 和序号。核对两块板的密钥来源及 NTP 记录。C 的旧日志出现 CMAC 拒收，原因仍需当场用当前配置复核。
- **没开始 TX，或 MQTT 没有更新。** 核对 `NTP_SYNC`。固件同步前不发实时 LoRa 和遥测。接着查 `MQTT_CONNECTED` 与订阅端实收。课程 visualiser 的 `unverified` 或 `ERROR` 要单独核对。
- **B 和 C 改选时间不同。** 各板按自己的最后一次有效邻居接收做超时，记录两条时间，等两板都确认再执行恢复。

[英文助教问答](DEMO_QA.md)含源码定位、现有测量和三分钟讲解顺序。
