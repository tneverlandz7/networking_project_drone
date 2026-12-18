# Lab 10 — Ted（B 板）现场流程

依据 Coursework 1 pp. 2–8、Lab 10 pp. 1–4、同学现场聊天反馈。Step 2 和 Step 5 是个人考核；Step 3 和 Step 4 是全组考核；Step 1 仅介绍。

## 0. 助教到场前

- [ ] 确认 A = 142b2fb77d0c，B = 901506d5d380（我；上次 COM8），C = 901506d8b0f0。A < B < C。
- [ ] 三台确认同 team、PHY、密钥和 NTP。老师分配 0–19 后修改 main/main.c:5，自动切 868.5 MHz；练习使用组内约定的 >=20（现为 187；组员确认）。本机 secrets.h 使用 Lab10 指定默认 key；三人自己的固件提前编译。
- [ ] 检查天线，确认端口。从工程目录在 PowerShell 执行。

    Set-ExecutionPolicy -Scope Process Bypass -Force
    . "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
    idf.py --version
    idf.py -B build-final -p COM8 build flash
    New-Item -ItemType Directory -Force logs | Out-Null
    idf.py -B build-final -p COM8 monitor 2>&1 | Tee-Object -FilePath ("logs/B-" + (Get-Date -Format "yyyyMMdd-HHmmss") + ".log")

- [ ] Monitor 退出 Ctrl+]。若管道无法互动，改用 monitor 内置日志快捷键 Ctrl+T 再 Ctrl+L。移动工程后使用新 -B 路径。
- [ ] 组员分别记录 A/B/C 全程串口；等待至少 2–3 个广播周期，三台 visualizer ID 正确，B TABLE 有 A 和 C。
- [ ] 组员预先确定 Step 4 已自行编写、实际测试、伦理计划覆盖的活动及恢复正常 firmware。
- [ ] 打开 main.c、flight.c、neighbors.c、protocol.c、radio_task.c、telemetry.c 和 Q&A。准备实际事件时间记录表。

## Step 1 — 1 min，介绍

“We have three nodes, team [assigned]. My node is B, 901506d5d380. A has the lowest MAC and is the current leader. Our group has prepared [actual pretested activity].”

## Step 2 — 2 min，个人 B

1. TASK：两条相隔约 1 秒，physics 增量约 50、control 约 10、telemetry 约 2；radio 视收发/调度而变。jitter_us 为最近一次 20ms 周期误差。
2. TX：B 的连续两个递增 seq 和 OK。TX 不等于邻居收到。
3. RX：分别找 A 和 C 的 OK，证明本板接收并校验同伴状态。
4. TABLE：首地址自己，之后 A/C 表示两个活跃邻居；SWARM 显示 leader=A、followers 包括 B/C。
5. 拒绝：解释实际 RX 拒绝原因；SECURITY 每 10 秒累计计数，取差量。
6. S1 截图 B 的 TASK/TX/RX/TABLE/SWARM，保留完整原始日志。

## Step 3 — 3 min，全组

| 顺序 | A | B（我） | C | 证据 |
|---|---|---|---|---|
| 1. 正常 | 领队 | 跟随 | 跟随 | S2 三个真实 ID、TABLE 和 leader |
| 2. 等助教示意 | 断电 | 始终在线 | 在线 | S3 记录断电时间 |
| 3. 等重选 | 离线 | A 最后有效 RX 后约 17s 过期；B 选自己 | 应选 B | B/C 的 GONE、LEADER/SWARM；S4 画面 |
| 4. 助教确认 B 已选出 | 重新上电 | 继续运行 | 同时重启 C | 记录两者操作时间 |
| 5. 等两者重入 | 重新出现 | TABLE 再有 A/C；A 再选主 | 重入并跟随 A | S5 三节点画面、B/C 日志 |

17s 是从最后一次有效 RX 计算而非从拔电瞬间。由于最后接收时间不同，B 和 C 可能短暂不同步。不要提前重启 C。

## Step 4 — 3 min，全组

- 由组员按 Lab10 展示自己之前已经编写、批准和测试的课程活动，约一分钟；其 start/stop 需要真实记录。B 留在正常 firmware，保留 RX、SECURITY、TABLE/SWARM、TASK 与 visualizer。记录观察的结果。
- 解释 B 的防御条件和已经观察到的影响；同之前实际测试比较。若没有拒绝增加，以真实日志说明。
- 该成员恢复正常 firmware 并重入；确认 B 的两邻居和领队关系恢复。S6：真实 start/stop、B 拒绝/变化和画面；S7：恢复。
- 仅组内，遵守课程伦理计划，MQTT 保持正常。恢复目标约一分钟，最多 15 分钟。

## Step 5 — 每人约 3 min

按 Q&A 前 12 题准备。讲四任务、latest-value 队列、physics 不等待网络的原因、验证和拒绝、真实困难、一个安全决定以及自己实际测试的结果。

## 数据和截图

| 保存 | 用途 |
|---|---|
| A/B/C 全程串口 | TX/RX、TASK、过期和领导、拒绝、恢复 |
| S1 B 串口 | 个人 Step 2 |
| S2、S4、S5 visualizer | 正常、失联、恢复 |
| S3 操作时间 | A 最后 RX 与 B/C 新 leader 事件的间隔 |
| S6/S7 安全实测 start/stop、日志、画面 | 观察结果和恢复 |
| MQTT 位置时间序列 | 领导距离、最小分离、轨迹 |
| 代表性功耗表和运行时长 | Coursework energy 测量 |

还需采集正常与实验期间的 latency/jitter、邻居消息可用性、领导距离、最小分离、切换耗时、能耗。S1 以前 B 的部分实测已有；完整三板事件和安全试验需现场保存。
