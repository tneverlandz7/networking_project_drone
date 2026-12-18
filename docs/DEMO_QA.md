# Demo Q&A — Ted / B, 最终源码

同学现场反馈优先级：visualizer；leader 失去和重入；neighbour table；TX、RX、拒绝原因；code structure、challenges 和 security decision。以下英文按真实现场情况组织。

## 高频 12 题

### 1. Which board is yours, who is the leader?

"My node is B, 901506d5d380. A, 142b2fb77d0c, has the lowest six-byte MAC, so when all peers see each other A is leader. Every board makes this decision locally."

定位 main.c:36 app_main 读取 MAC；neighbors.c:13 elect。C = 901506d8b0f0；B 的第四字节 d5 小于 C 的 d8。

### 2. Show me your neighbour table. What does it contain?

"The first ID in TABLE is my own node, followed by currently active neighbours. Each memory row stores the full neighbour ID, sequence, sender UTC, last accepted local monotonic time, position, velocity, heading and active flag. I expect A and C in B's table."

定位 state.h:10 Peer，neighbors.c:42 accept_packet，radio_task.c:63 log_table。TABLE 的第一地址只起标识作用；表变量本身没有自己那一行。

### 3. Show your TX and RX. How do you know they were accepted?

"TX OK means our radio completed a broadcast. RX OK means our radio returned a complete frame and its authentication, team, structure and freshness checks passed. Only then is the neighbour state updated."

定位 radio_task.c:105–147，neighbors.c:42–82。展示 B 两次递增 TX 和 A/C 各自 RX OK。PUB ACCEPTED 是 MQTT 本地调用结果。

### 4. What happens when A is powered off?

"Every node removes a neighbour 17 seconds after its last accepted packet. B and C then independently compare IDs. B is lowest remaining, follows its own trajectory, and C follows B when it can hear B. No separate election messages are needed."

定位 neighbors.c:86 expire_neighbors，:13 elect；flight.c:103 control_task；cw1_config.h:11。展示实际 GONE,A、LEADER,B。17 秒从最后有效 RX 起算。

### 5. What happens when A rejoins and C reboots?

"A sends fresh authenticated states after boot and clock synchronization, while C reconstructs its own table. B can accept A again with a newer timestamp and A's smaller ID regains leadership. NVS sequence reservation helps maintain radio sequence continuity across reboots."

定位 neighbors.c:28 freshness_check；radio_task.c:45 next_sequence；main.c:36 app_main。展示双邻居恢复。

### 6. Explain your four tasks, rates and priorities.

"Physics is 50 Hz, priority 12. Control is 10 Hz, priority 9. Radio is priority 7, polling every 5 ms when available, and broadcasts roughly every 5.4 seconds plus jitter. Telemetry is 2 Hz, priority 5. All four application tasks are pinned to core 1."

定位 main.c:62–67，cw1_config.h:8–13，flight.c:33/103，radio_task.c:90，telemetry.c:33。TASK 是累计值，两行之差可估频率。

### 7. Why does physics never wait for other tasks?

"Three one-element queues hold the newest complete state. Physics peeks its command with a zero wait, updates locally and overwrites the position queue. Radio and MQTT operations are outside physics. Priority and delay-until maintain the intended schedule."

定位 main.c:40–42，flight.c:44–58,109–125。定时延迟和短内核临界区仍存在；没有等网络、命令消息或串口输出。

### 8. What do you reject and why?

"First I check length and version. I compute AES-128 CMAC over the first 43 bytes, compare the last four bytes in constant time, then check flags, team, self ID, ranges, synchronized clock, sequence freshness and capacity. A rejection never updates or refreshes a peer."

定位 neighbors.c:42–82，protocol.c:40–55，radio_task.c:20–42,105–123。顺序 LENGTH、VERSION、TAG、FLAGS、TEAM、SELF、RANGE(位置/时间字段)、TIME/REPLAY/OLD、FULL、RANGE(速度)。

### 9. How do you prevent replay? TIME vs REPLAY vs OLD?

"The UTC timestamp must be within two seconds. An active peer's modular 16-bit sequence difference must be positive and below 32768. Zero is REPLAY; 32768 or above is OLD. The sender timestamp must also strictly increase. An inactive record can rejoin if its timestamp is newer."

定位 neighbors.c:28–39、radio_task.c:45–59。65535 -> 0 的模差是 1；时间窗优先，超窗可能先报告 TIME。有限记录容量和重启意味着历史有限。

### 10. One security decision and actual adversarial evidence?

"My design authenticates state before admitting it and combines sequence ordering with synchronized timestamps. This prevents rejected state from influencing local election. In our actual experiment I saw [actual RX reason/count/time], and [actual table or visualizer result]."

定位 neighbors.c:28–82、protocol.c:40–55、radio_task.c:20–42。用实际 Step 4 日志填写，SECURITY 可计算拒绝增量；历史 B 只有 accept 证据。

### 11. What challenges did you face?

选择自己真实经历的 2–3 个，按现象、定位、改动、结果讲。以下是这次前序对话中真实出现的线索：

- PowerShell idf.py 找不到及脚本执行被禁止。定位环境未加载；进程级 execution policy 和 ESP-IDF profile，idf.py --version 确认。
- 移动工程后 CMakeCache 指向旧绝对路径。终端实际报 configured for project ... not ...；用新 -B 目录重新配置。
- B 的 TABLE 一开始只有 A，后来同时出现 A/C。周期和局部视图导致暂时不一致；如本人确实排查过，说明自己检查频道、密钥、NTP、接收日志的真实步骤和结果。

### 12. Show me your code structure.

"main initializes the board, queues and tasks. flight handles physics and control. protocol defines the wire schema and authentication. neighbors handles validation, local table and election. radio_task owns the radio. telemetry publishes state over MQTT."

打开 PDF 对应段落，Ctrl+Shift+O 找函数，Ctrl+G 跳行。

## 进一步追问

| Question / English answer | 定位 |
|---|---|
| Why two clocks? "UTC compares across boards; the local monotonic clock measures periods and expiry without NTP jumps." | main.c:30; neighbors.c:28,79,86 |
| Why 17s? "Roughly three 5.4-second intervals, tolerating two missed broadcasts. Faster expiry risks false loss." | cw1_config.h:10–11 |
| Why 5.4s? "47 bytes, SF7, BW250 kHz, CR4/5, explicit header, CRC, preamble 8 give about 46.208 ms airtime, around 0.856% at 5.4s." | radio_task.c:94–100 |
| Why jitter? "Random startup offset plus 0–100 ms per send reduce repeated collisions." | radio_task.c:100,147 |
| What is the wire format? "47 bytes, big endian, 43 body plus four tag bytes, mm, signed body velocities, centidegrees." | protocol.h:6–17 |
| Why body-frame velocity? "It is the team's agreed baseline; world-to-body yaw rotation is reversed on receive." | protocol.c:58–77; neighbors.c:69–78 |
| CMAC vs CRC? "CRC detects radio errors; CMAC authenticates state with the group key. It does not encrypt." | protocol.c:40; neighbors.c:45–46 |
| Why four tag bytes? "32-bit tag balances airtime and security, with limited forgery resistance. A shared key cannot uniquely prove the sender." | protocol.c:52–55 |
| Why constant-time compare? "Avoids early-exit comparison leaking which prefix matched." | neighbors.c:46 |
| How do you bound values? "Position 0–100 m, timestamp remainder <1000, heading <36000, received velocity norm <=20 m/s." | neighbors.c:43–74 |
| Is a valid peer always trusted physically? "No. Plausibility has limits; even an authenticated state satisfying bounds may be misleading." | neighbors.c:73; flight.c:118 |
| Table full? "16 rows. Reuse the least recently heard inactive row; reject FULL if all are active and the peer is new." | neighbors.c:53–66; state.h:17 |
| What about flooding? "Fixed memory, validation and priority bound some impact; shared airtime, crypto and logs can still be stressed. Measure actual timing." | radio_task.c:90–147; flight.c:44–58 |
| Why reserve 64 seq? "Persist the next block first, so reboot can skip unused numbers and avoid reusing previous ones; fewer flash writes." | radio_task.c:45–59 |
| What if control stops? "After a 500ms-old command physics uses a zero command and decelerates with the acceleration limit." | flight.c:44–50 |
| How does leader move? "Orbit of 18m around (50,50), nominal tangential speed 1m/s and altitude 40m." | flight.c:63–71 |
| How do followers flock? "70% leader tracking, 30% averaged peer cohesion/alignment, with repulsion under 8m." | flight.c:73–99 |
| Collision guarantee? "Separation is a heuristic. Delayed states and exact overlap can limit it." | flight.c:88–98 |
| Physics limits? "3m/s command, 2m/s² acceleration, 60°/s yaw rate, 0–100m per axis." | flight.c:14–29,44–54,118–121 |
| Why separate MQTT? "LoRa coordinates neighbours. MQTT sends state to the instructor visualizer; local election uses LoRa." | telemetry.c:13–30; flight.c:111–115 |
| PUB ACCEPTED means delivery? "No, QoS 0 publish returns local API status; verify visualizer or a broker recording." | telemetry.c:28–29 |
| What if radio stalls? "The controller also expires its table snapshot on monotonic time, so stale peers cannot steer indefinitely." | flight.c:110–114; neighbors.c:86 |
| What does SECURITY count? "Accepted and first rejection reason counts since boot; compare snapshots and RX lines." | radio_task.c:15–42,132–135 |
| What if NTP fails? "Startup requires successful NTP before online tasks are started. Clock disagreement can reject valid frames as TIME." | main.c:46–55; neighbors.c:30 |
| What was tested? "Earlier B logs show real TX/RX from both peers. Final code validation and real three-board demo are separate." | evidence/VERIFICATION.md |

来源：Coursework 1 pp.2–8、Lab10 pp.1–4、同学截图和最新版 main.c；实际答题以自己理解和实测为准；按课程承认 AI 辅助。
