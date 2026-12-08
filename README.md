# PacketLens 1.3

一个用 C++20 + Win32 + Direct2D 写的网络抓包分析器：卡片式界面（深色 / 浅色）、60 秒实时速率曲线、逐包报文列表 + 十六进制详情、历史报文窗口（过滤 / 列宽拖动 / CSV）、离线 pcap/pcapng 回放、按应用分组的会话视图、按进程过滤、Npcap 内核级 BPF 过滤，以及自动停止 + JSON 摘要。解析覆盖以太网 / 802.1Q VLAN / IPv4 / IPv6 / TCP / UDP。v1.2 起会话行支持右键「应用到历史报文」直接联动过滤，两个列表都有右键快捷菜单与键盘快捷键。v1.3 增加最近过滤表达式、导出当前过滤结果为 pcap、详情字段点击过滤、会话时间线、图表缩放与框选，并把列宽/过滤器/跨度写进注册表。

> 📘 完整的使用说明与设计文档（操作手册 + 原理 + 设计 + 版本规划）：[docs/使用说明.md](docs/使用说明.md)

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| 一 | 网卡监听、上下行速率可视化 | 已完成 |
| 二 | 历史报文窗口、过滤语法、CSV 导出 | 已完成 |
| 三 | 离线 pcap/pcapng 解析、会话聚合视图 | 已完成 |
| 四（v1.1） | 服务名/应用列、报文详情、BPF 内核过滤、浅色主题、离线回放、自动停止+摘要、IPv6/VLAN、列宽拖动、会话按应用分组 | 已完成 |
| 五（v1.2） | 会话右键 → 历史过滤联动、历史行右键菜单、共享右键菜单组件、快捷键，修复预设下拉点击穿透 | 已完成 |
| 六（v1.3） | 最近过滤表达式、导出当前过滤为 pcap、详情字段点击过滤、会话时间线、图表缩放/框选、偏好持久化 | 已完成 |

## 环境要求

- Windows 10 1809+ / Windows 11
- MinGW-w64 g++（本机为 MSYS2 `C:\msys64\mingw64\bin\g++.exe`，16.1.0），需要 `windres`
- 可选：Npcap（安装时勾选 "Support WinPcap API-compatible Mode"）——装了才能逐包抓包与内核过滤；没装或没权限时自动降级为系统计数器

不需要 CMake、不需要 MSVC、不需要 Qt。

## 构建 / 测试

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
powershell -ExecutionPolicy Bypass -File test.ps1
```

产物 `PacketLens.exe`（静态链接 libgcc/libstdc++，单文件可拷走）。构建前先关掉正在运行的实例，否则链接会报 `Permission denied`。

测试覆盖（`test.ps1` 一次跑完）：

| 可执行文件 | 覆盖内容 | 断言数 |
| --- | --- | --- |
| `build/tests.exe` | 过滤语法、CSV 写入 | 42 passed |
| `build/file_test.exe` | pcap 大小端、pcapng、截断/错误魔数、会话聚合 | 58 checks |
| `build/frame_detail_test.exe` | 字段树解码、十六进制转储、payload 缓冲（完整字节、容量上限） | 20 checks |
| `build/bpf_test.exe` | Npcap BPF 编译（合法/非法表达式），未装 Npcap 时 SKIP | 7 checks |
| `build/parser6_test.exe` | IPv6 / 802.1Q 解析、TCP 标志与序号 | 15 checks |
| `build/summary_test.exe` | JSON 摘要字段、转义、路径回退 | 13 checks |
| `build/filter_expr_test.exe` | 会话/报文 → 过滤表达式、详情字段 → 过滤 | 36 checks |
| `build/menu_test.exe` | 右键菜单几何：高度/贴边翻转/命中判定 | 15 checks |
| `build/pcap_writer_test.exe` | pcap 写出往返、空文件、过滤导出跳过已淘汰帧 | 24 checks |
| `build/timeline_test.exe` | 会话时间线方向/标志/Δ/疑似重传/截断 | 17 checks |
| `build/prefs_test.exe` | 注册表偏好往返、缺省值、进程内降级 | 8 checks |

## 运行与三种数据源

| 数据源 | 需要什么 | 能看到什么 |
| --- | --- | --- |
| **Npcap 逐包抓包**（首选） | 已安装 Npcap + 权限 | 每帧方向、协议、五元组、长度；可挂内核 BPF |
| **系统接口计数器**（降级） | 无需权限 | 真实上下行速率与累计量；**没有逐包信息**，也没有内核过滤 |
| **离线文件** | 一个 .pcap / .pcapng 文件 | 逐帧列表、可拖动的回放、会话聚合、时间跨度 |

```powershell
.\PacketLens.exe D:\capture\sample.pcap      # 直接进入离线回放
```

## 界面

- 顶栏：主题切换（月亮/太阳）、打开文件、会话、历史报文、网卡下拉、开始/停止监听
- 应用过滤行：「应用」下拉 + 清除 +「内核过滤」+「自动停止」
- 四张指标卡：实时为上下行速率与累计；文件模式为总包数/总字节/TCP/UDP
- 中部：60 秒双色面积曲线；文件模式显示回放条（播放/暂停、进度、倍速）
- 左下：最近报文；右下：协议构成
- 底栏：数据源、网卡、帧数、丢弃数，右侧版本与帧率

## v1.3 新增功能

### 最近过滤表达式

每次过滤成功都会进入 MRU，最多 10 条，显示在「过滤语法 ▾」下拉底部；点一下复用，跨启动保留。

### 导出当前过滤结果为 pcap

把历史窗口当前视图按时间顺序写成经典 pcap（linktype 1）。只有原始字节仍在 48 MB 字节缓存内的帧会写出，其余计入「跳过」并在状态栏显示数量；一帧都写不出时不建文件。

### 详情字段点击过滤

详情面板的地址/端口/协议行以强调色显示，单击即生成 `src`/`dst`/`sport`/`dport`/`tcp` 等条件并立即应用；面板默认高度加大到 300 DIP。

### 会话时间线与图表分析

- 会话窗口点行展开逐包时间线：方向、TCP 标志（S/A/P/F/R 彩色）、长度、Δ、疑似重传，最多 400 帧，可拖上边框调高。
- 主窗口曲线支持滚轮在 60/30/15/6 秒间缩放，拖拽框选显示区间平均上下行速率。

### 偏好持久化

`HKCU\\Software\\PacketLens` 保存 `theme`、`histCols`、`sessCols`、`histFilter`、`histRecent`、`chartSpan`；无写权限时退化为进程内缓存并在文档中说明。

## v1.2 新增功能

### 会话右键 → 历史过滤联动

- 会话窗口右键任意会话行，菜单里选「应用到历史报文（本会话）」：历史窗口自动打开（已开则前置），过滤框填入该会话表达式并立即生效，例：`host 172.21.47.27 port 12345 or host 222.200.254.169 port 443`。
- 同一菜单还能只按主机 A / 主机 B / 端口 B 过滤，或复制端点、复制为 BPF 表达式（`(host A and port PA) or (host B and port PB)`，可直接粘进内核过滤）。

### 历史报文右键菜单

右键任意行：作为过滤条件（源+目的五元组）、只按源/目的地址、复制一行、复制为 BPF 表达式。

### 共享菜单与快捷键

- 右键菜单与「过滤语法」下拉共用 `src/ui/ContextMenu`（几何可单测、浅色主题下也是浅色弹层）。
- 历史窗口：`Ctrl+F` 聚焦过滤框、`Ctrl+C` 复制选中行、`F5` 重新读取、`Esc` 关弹层。
- 修复：「过滤语法 ▾」的弹层与列表重叠时，点击原来会被下方列表吞掉；现在弹层优先消费点击，预设立即生效。

## v1.1 新增功能

### 主题切换与列宽拖动

- 顶栏月亮/太阳按钮在深色与浅色之间切换，三个窗口同步、DWM 标题栏跟随；偏好写入 `HKCU\Software\PacketLens` 的 `theme`，下次启动保持。
- 历史报文与会话窗口表头的分隔线可拖动（悬停变左右箭头，双击恢复默认）；地址列自动吸收剩余宽度，最小尺寸下也不会重叠。

### 服务名与应用分组

- 会话窗口新增「服务」列：443 HTTPS、8443 HTTPS-Alt、53 DNS、22 SSH、3389 RDP 等约 50 条常见端口；识别不出显示 `:端口`。
- 会话总是按应用分组：组头 `▾ 应用名 · N 包 · 字节`，点击折叠/展开；无法归属的进「未归属进程」。

### 报文详情（十六进制 + 字段树）

- 历史窗口单击一行，下方出现详情：左侧以太网 / 802.1Q / IPv4 或 IPv6 / TCP 或 UDP 字段树（MAC、TTL、标志、窗口、校验和、地址），右侧每行 16 字节的十六进制 + ASCII。
- 只保留最近 4096 条报文的原始字节（每条 1600 字节上限），更早的行提示「原始字节已被覆盖」。

### 内核过滤（BPF）

- 「内核过滤」按钮弹输入面板，写标准 BPF 表达式（`tcp port 443`、`host 1.1.1.1`、`vlan and ip6`），回车或点「应用」。
- 应用前用 `pcap_open_dead` + `pcap_compile` 校验，写错只红字提示、不影响当前抓包。
- 生效需要在驱动层重装过滤器：会停止并重启抓包，**当前缓冲、会话、计数器清零**；清空输入再应用 = 关闭过滤。

### 离线回放

- 打开文件后按原始时间戳回放：播放/暂停、点击进度条跳转、`已回放 / 总时长`、倍速 1x → 2x → 5x → 0.5x。
- 跳转会从文件头快进到目标时刻；最多 40 万帧进内存。

### 自动停止 + JSON 摘要

- 「自动停止」循环：关 / 1 分钟 / 5 分钟 / 100 MB / 500 MB。
- 触发后自动停止抓包，把摘要写到 `文档\PacketLens\summary-YYYYMMDD-HHMMSS.json`：mode、adapter、kernel_filter、duration、packets、bytes、direction、protocols、top_apps(8)、top_sessions(10)。

### IPv6 与 VLAN

- 解析 802.1Q/802.1AD 标签（最多 3 层，记录 VID）与 IPv6（含 Hop-by-Hop/Routing/Destination Options 跳过）。
- 地址用 `IpAddr` 统一表示；窗口中 IPv6 端点带方括号 `[2001:db8::1]:443`，CSV 中写压缩形式。
- 过滤语法新增 `ip6` / `vlan` / `vlan 100`，`host` 支持 IPv6 字面量。

## 过滤语法（历史窗口）

| 写法 | 含义 |
| --- | --- |
| `tcp` / `udp` / `icmp` / `other` | 协议（`other` 指非 TCP/UDP/ICMP/ICMPv6） |
| `ip` / `all` / `ip6` | 全部 / 全部 / 只看 IPv6 |
| `vlan` / `vlan 100` | 有 802.1Q 标签 / 指定 VID |
| `port 443` / `sport 50000` / `dport 443` | 端口 |
| `host 8.8.8.8` / `host 2001:db8::1` / `src` / `dst` | 地址（IPv4 与 IPv6 字面量） |
| `up` / `down` / `dir=up` | 方向（文件模式无方向，匹配 0 条） |
| `len>1000` / `len<=60` / `len=54` | 帧长比较 |
| 空格 / `or` | 与 / 或 |

## CSV 列

报文：`time,direction,src_ip,src_port,dst_ip,dst_port,protocol,length,vlan`

会话：`a_ip,a_port,b_ip,b_port,protocol,packets,bytes,duration_s,first_time,last_time,service,app,pid`

UTF-8 带 BOM、CRLF；文件模式 `direction` 统一写 `down`；无 VLAN 标签写 `-`。

## 应用过滤（按进程）

- 下拉列出已观测到并归属成功的进程（`msedge.exe · 1832 包 · 2.1 MB`），按字节排序。
- 选中后速率、曲线、最近报文、历史报文、会话都只保留该进程的报文；切换时清空历史与会话表。
- 这是**采集后过滤**（网卡仍收全部报文）；要省驱动层开销请用内核过滤，两者可以叠加。
- 归属来源：`GetExtendedTcpTable` 的 TCP/UDP OWNER_PID 表 + Toolhelp 进程名（400 ms 刷新）。**只覆盖 IPv4**，IPv6 会话会落到「未归属进程」。

## 已知限制

- 解析范围为以太网 / 802.1Q（最多 3 层）/ IPv4 / IPv6；不做 IP 分片重组、TCP 流重组，PPPoE/GRE/IPsec 等隧道不解析。
- 内核过滤只在 Npcap 模式可用，且改表达式会重启抓包、清空缓冲。
- 应用归属只认 IPv4；IPv6 会话无进程归属。
- 主题只有深/浅两套（不跟随系统）；列宽只在当前窗口实例内有效，不写注册表。
- 离线文件只支持以太网 linktype；pcapng 只支持 SHB/IDB/EPB；回放最多 40 万帧。
- 会话表最多 5 万条，报文环形缓冲 20 万条；超出按字节/时间淘汰。

## 源码结构

```
src/main.cpp              入口：DPI 感知、命令行文件、消息循环
src/app/App.{h,cpp}       状态机、抓包线程、离线加载与回放、BPF、应用统计
src/core/Addr.{h,cpp}     IpAddr（IPv4/IPv6）与文本化
src/core/FrameStore.*     报文环形缓冲（20 万条，含 TCP 标志/序号）
src/core/PayloadStore.*   最近帧原始字节（48 MB 预算，详情 + pcap 导出用）
src/core/SessionTable.*   五元组聚合（5 万会话上限，IpAddr 键）
src/core/TrafficModel.*   速率/累计/60 秒历史/协议计数
src/core/Filter.*         过滤语法解析与匹配（含 ip6/vlan）
src/core/CsvExport.*      两种 CSV 导出与保存对话框
src/core/SummaryExport.*  JSON 摘要导出
src/core/FilterExpr.*     会话/报文 → 过滤表达式 / BPF 文本 / 字段过滤
src/core/PcapWriter.*     经典 pcap 写出
src/core/PcapExport.*     当前过滤结果 → pcap（跳过已淘汰字节）
src/core/Prefs.*          注册表偏好（读失败静默、写失败进程内降级）
src/core/Timeline.*       会话时间线、标志文本、疑似重传
src/core/Format.* / Log.* / Util.h
src/net/FrameParser.*     以太网/VLAN/IPv4/IPv6/TCP/UDP 解析
src/net/FrameDetail.*     详情字段树 + 十六进制转储
src/net/Services.*        端口 → 服务名
src/net/PcapApi.*         wpcap 动态加载 + BPF 编译/应用
src/net/PcapFile.*        pcap/pcapng 读取
src/net/ProcessMap.*      连接表 → pid → 进程名
src/net/Adapters.* / CounterSource.*
src/ui/MainWindow.*       主窗口、布局、绘制、交互（主题/BPF/回放/自动停止）
src/ui/HistoryWindow.*    历史报文（过滤、最近表达式、详情字段点击、导出 CSV/pcap）
src/ui/SessionWindow.*    会话（分组、服务列、排序、列宽、时间线、导出）
src/ui/Theme.h / WindowStyle.h / Gfx.h / LineChart.* / D2DContext.*
src/ui/ContextMenu.*      右键菜单几何 + 绘制（两个窗口共用）
tests/*.cpp               filter / file / frame_detail / bpf / parser6 / summary / filter_expr / menu / pcap_writer / timeline / prefs
```

## 自检日志

程序在同目录写 `PacketLens.log`（UTF-8，追加）：网卡数量、Npcap 检测、提权、选中网卡、实际数据源、每 10 秒统计、文件导入、BPF 应用/拒绝、主题切换、自动停止与摘要路径、导出结果。

## 后续

TCP 流重组与应用层识别；IPv6 进程归属；pcapng 导出与直接录制；HTML 报告导出；过滤表达式搜索/收藏；多文件对比。详见 [docs/使用说明.md](docs/使用说明.md) 第 10 节。
