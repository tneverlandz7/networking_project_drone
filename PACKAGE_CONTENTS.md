# COMP0221 CW1 · Team 7 归档说明

本包收录个人 CW1 源码、三人排练材料和 COM6 的原始证据。固件使用 ESP-IDF 6.1，单板自测默认组号 7，排练预置组号 42。小组诊断的结果按摘要引用。

## 解压后从这里开始

| 需要查看 | 文件 |
| --- | --- |
| 编译、刷写和联调配置 | [README.md](README.md) |
| 完整固件源码和测试 | `main/`、`tools/`、`CMakeLists.txt`、`sdkconfig.defaults`、`sdkconfig.rehearsal` 和 `dependencies.lock` |
| Lab 10 流程及三人证据清单 | [DEMO.md](DEMO.md) · [REHEARSAL.md](REHEARSAL.md) |
| 助教问答和三分钟讲解 | [DEMO_QA.md](DEMO_QA.md) |
| 英文技术报告 | [PDF，3 页](output/pdf/COMP0221-CW1-Team7-Technical-Report.pdf) · [可编辑 Markdown](REPORT.md) |
| 英文 Blog | [BLOG_POST.md](BLOG_POST.md) |
| 实测证据 | [COM6 单板测试摘要](evidence/SWARM_SELF_TEST.md) · [原始联调日志](evidence/COM6-swarm-self-test.log) · [起步固件日志](evidence/COM6-50Hz-bringup.log) |

## 已验证

- COM6 单板记录了 1,150 个 physics 周期，平均约 20.000 ms。10 秒位移检查得到水平 250 mm、垂直 1,000 mm。
- SX1276 成功进入接收模式。两个在同一块板内注入的已认证邻居触发了 A → B → 本机 → A 的 leader 切换。
- 板内 MQTT TCP 接收端测得 2.00 Hz，至少接收 40 条发布。6 条完整日志报文通过独立认证检查。
- 三人排练预置已编译和链接通过。B 包的离线 visualiser 格式检查核对了六条历史 MQTT 样本。
- 组员 RAM 诊断的同一轮每板 TX 3/3、从两台同伴各 RX 3/3。该项对应诊断固件和诊断同步字。

## 待验证

- 三人正常 CW1 固件的 LoRa 空口收发和邻居消息可用性。
- 实体 leader 关机后全组改选、旧 leader 恢复、重启 follower 重新加入，以及跟随距离和最小间距。
- 课程 Wi-Fi、NTP、课程 MQTT broker 和 visualiser，以及正式联机负载下的任务时序。
- 实际能耗、小组批准的安全实验和守方观察。

课程连接信息和认证密钥在各自电脑的 `menuconfig` 中配置。报告和 Blog 为基于当前数据整理的工作稿，AI 辅助和测试范围已在文档中注明。
