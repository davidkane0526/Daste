# 开发路线与优先级

当前状态（2026-11-30）：上游已锁定，原生 UI 探针、服务契约、协议头解析、只读历史检索及实验性数据库迁移已提交。全产品验收尚未开始。时间仅为粗略工作量，不是承诺。每个复选框仅在对应出口真正通过后勾选。

| 阶段 | 任务 | 规划工作日 | 出口 |
| --- | --- | ---: | --- |
| Phase 0 | 导入固定 Ditto commit、保留许可证、原版 Release x64 构建、性能基准 | 2 | 原版真实捕获/粘贴通过 |
| Phase 1 | Direct2D/DWrite/DXGI/Win32 渲染、控件与 DPI | 4 | 原生窗口、设备丢失恢复、资源测量 |
| Phase 2 | Paste 风格卡片、搜索栏、主题、导航、预览 | 5 | 原生交互完整，测试数据只用于 UI 开发 |
| Phase 3 | Ditto adapters、真实数据库、捕获、粘贴和焦点 | 4 | 实际剪贴板回归 |
| Phase 4 | 配对、TLS、协议、持久化队列、LAN/Tailscale | 6 | 两台 Windows 真实双向同步，无环路 |
| Phase 5 | Pinboards、分类、完整设置、多设备管理、冲突处理 | 4 | P1 功能完成 |
| Phase 6 | 多屏/IME/权限/长时间运行、性能和安装包 | 5 | 验收报告及 Release |
| 合计 | 估算 | 30 | 以实测为准 |

## P0 核心可用

- [ ] 固定上游并成功编译原版。
  - **PARTIAL** — 上游 SHA 与 GPL 已锁定，子模块已提交；原版 Release x64 已编译 PASS（Windows Actions #1）；原版实际捕获/粘贴仍 NOT RUN。
- [ ] 原生 Direct2D 窗口、底部虚拟横向卡片。
  - **PARTIAL** — Win32 + Direct2D HWND 探针和虚拟卡片源码；Linux 布局单测 PASS；Windows/DXGI 未验证。
- [ ] Ditto 服务封装、热键、焦点恢复、文本/图片/HTML/RTF 格式回归。
  - **PARTIAL** — DTO、服务契约及基于锁定版 Main schema 的只读查询已实现；SQLite fixture PASS；新增同进程原生面板、Ditto 热键路由与焦点校验源码；Windows 构建、真实格式回归 NOT RUN。
- [ ] 搜索、删除、复制、自动粘贴、错误反馈。
  - **PARTIAL** — 已实现只读历史分页、字面量搜索、参数边界及异常反馈；Linux SQLite fixture PASS。新增独立只读原生 HistoryProbe 源码（搜索框、异步查询、卡片绑定）；新增嵌入式面板调用 CProcessPaste / CClipIDs::DeleteIDs，原格式复制、受守卫粘贴和删除源码；Windows NOT RUN。
- [ ] 两设备 LAN 和 Tailscale 同步、显式配对、认证加密、去重、断线补传、隐私排除、大小限制。
  - **PARTIAL** — 有界协议头及实验性事件/outbox 持久化表约束、重启保留 fixture PASS；新增独立事件/outbox 原子写入、去重、退避、逐事件 ACK、信任状态筛选 fixture PASS；新增有界多格式编解码；新增文本 wire 协议与 Schannel 握手候选源码；真实捕获事务、认证验收、隐私策略、完整传输未完成；双机 NOT RUN。
- [ ] 性能基线及最小实际测试记录。
  - **PARTIAL** — 既有布局/协议头、历史查询、SQL 迁移、异步查询和快照迁移及 outbox fixture 及载荷编解码及文本隔离接收及设备信任/文本发送事务及文本调度清理及文本 wire 消息及文本流重组及会话驱动合成 fixture 及离线入库共十五项独立测试记录 PASS；性能基线与实际 Windows 测试 NOT RUN。

## P1 产品级体验

- [ ] Pinboards、分组成员、拖拽排序、多选。
  - **NOT STARTED** — Pinboards、分组、拖拽、多选未实现；NOT RUN。
- [ ] 浅色/深色、Acrylic 降级、按需动画。
  - **PARTIAL** — 探针固定深色配色；浅色、Acrylic、动画未实现；NOT RUN。
- [ ] 文本、链接、代码、图片预览，来源应用/设备。
  - **PARTIAL** — 类型样例和来源 DTO；真实预览未实现，NOT RUN。
- [ ] 多屏 DPI、中文输入法、键盘无障碍。
  - **PARTIAL** — DPI 消息和键盘导航源码；多屏、IME、UIA 未实现/验证；NOT RUN。
- [ ] 完整历史增量同步、收藏/编辑/删除冲突、三设备收敛。
  - **NOT STARTED** — 历史增量与冲突收敛未实现；NOT RUN。
- [ ] 设备管理及撤销、同步范围与隐私设置。
  - **PARTIAL** — 设备信任登记、指纹匹配、撤销与队列清理独立模块已实现；INT-05 PASS；设备管理 UI、真实配对、隐私设置未实现，Windows NOT RUN。
- [ ] 设置 UI、安装版/便携版、持续稳定性和性能验收。
  - **NOT STARTED** — 设置 UI、安装/便携、72h 测试未实现或未运行。

## P2 可选

- [ ] Paste Stack 顺序粘贴。
  - **NOT STARTED** — 顺序粘贴未实现；NOT RUN。
- [ ] OCR、正则高级搜索、跨设备显式文件传输。
  - **NOT STARTED** — OCR、正则、文件传输未实现；NOT RUN。
- [ ] 可选自建中转（端到端加密）、本地数据库加密。
  - **NOT STARTED** — 中转和 DB 加密未实现；NOT RUN。
- [x] [可选本机只读 MCP 诊断](MCP_DIAGNOSTICS.md)：Alpha 192 支持命令行授权。当前源码增加托盘及设置入口，授权限当次运行，默认关闭；界面验收以 Windows 隔离回放结果为准。
- [ ] 脚本插件。
  - **NOT STARTED** — 脚本插件未实现；NOT RUN。

优先直接构建真实原生 UI，不先做 Web Demo。每阶段保留可运行基线，避免重复实现上游功能。无真实 Windows 硬件或双设备时只能标记相应测试未运行。

## 阶段实施记录（2026-11-30）

| Phase | 实现状态 | 实际结果 / 下一门禁 |
| --- | --- | --- |
| 0 | PARTIAL | Git 子模块固定 Ditto、GPL、构建脚本已提交；Windows 原版构建、捕获、粘贴、资源测试 NOT RUN |
| 1 | PARTIAL | Win32/D2D HWND/DirectWrite 探针源码；DPI 与 target recreate 路径；DXGI、WIC、实际 Windows 测试 NOT RUN |
| 2 | PARTIAL | 卡片布局、导航及固定深色样例；布局单测 PASS；独立 HistoryProbe 搜索与摘要绑定源码；Windows NOT RUN；真实预览、主题与原生交互未完整 |
| 3 | PARTIAL | 模型/服务接口、只读 SQLite 查询、实验性 SQL 迁移；两个新增 fixture PASS；独立 HistoryProbe 接入只读服务源码；真实 Ditto DB、捕获、粘贴、焦点与生产 UI 未验证 |
| 4 | PARTIAL | 协议头边界及持久化表 fixture PASS；独立 outbox 元数据队列 fixture PASS；生产捕获、接收、TLS、配对、LAN/Tailscale 未实现；不启用网络 |
| 5 | NOT STARTED | 分组、设置、设备管理、冲突处理未实现 |
| 6 | NOT STARTED | Windows 功能/性能/安装包验收 NOT RUN；无 Release |

状态：PARTIAL = 有实质代码或交付物但未满足出口；NOT STARTED = 未实现；PASS 只适用于注明范围的实际测试；NOT RUN = 未执行。当前所有 17 个产品级复选框均未通过完整出口。

详细证据：[上游](UPSTREAM.md)、[原生探针](UI_PROBE.md)、[验收记录](ACCEPTANCE_TEST.md)。

### 第二轮实施记录

- [x] 核对固定上游 Main/Data/Types、删除 trigger、CProcessPaste 与 CQPasteWnd::OpenID 源码。
- [x] 独立只读历史分页及字面量检索：UNIT-03 PASS（测试库，非 Windows）。
- [x] 实验性 v1 扩展 SQL：INT-01 PASS（重复迁移、失败回滚、原表保留、事件约束及 outbox 重启保留）。
- [ ] 真实 Ditto 数据库读取和 UI 数据绑定：NOT RUN / 未集成。
- [ ] 正式迁移执行器：一致性备份、版本/现有表检测、UUID 回填、原生 SQLite 兼容及恢复验证未实现。
- [ ] 原生粘贴、复制、删除与焦点恢复：未实现，必须复用上游入口。
- [ ] 生产同步队列事务、身份验证、授权与隐私策略：未实现。

当前 17 个产品级任务：9 项 PARTIAL、8 项 NOT STARTED、0 项完整验收。子任务勾选不代表产品验收。详见 [验收记录](ACCEPTANCE_TEST.md) 与 [数据库说明](DATABASE_SCHEMA.md)。

### 第三轮实施记录

- [x] 有界异步查询 worker：合并待处理请求、丢弃过期结果、异常与关闭，UNIT-04 PASS。
- [x] 非破坏性 SQLite 快照迁移工具：WAL 一致性备份、拒绝覆盖、完整性/版本检查与失败清理，INT-02 PASS。
- [ ] 原生只读 HistoryProbe：真实数据库路径参数、原生 EDIT、异步查询、摘要卡片、错误状态源码已提交；Windows 编译/运行 NOT RUN。第三轮最多展示 200 条；第四轮加入每页 100 条及 PgUp/PgDn（源码，Windows NOT RUN）；原版样例探针保留。
- [ ] 正式原位迁移与 UUID 回填、Windows 验证未完成。
- [ ] 原生复制/粘贴/删除、全局热键及目标焦点恢复仍未实现。
- [ ] 生产同步队列及 TLS/配对尚未实现（本轮未推进）。

17 项产品任务仍为 9 PARTIAL / 8 NOT STARTED / 0 完整验收；本轮两个子任务通过独立测试，不替代真实 Windows 验收。

### 第四轮实施记录

- [x] 独立 C++ SQLite 元数据 outbox：事件及待发队列事务写入、重复 ID 校验、origin 序号冲突拒绝、退避重试、逐事件 ACK、重启保留、信任状态筛选与撤销阻断；INT-03 PASS。
- [ ] HistoryProbe 每页 100 条、PgUp/PgDn 游标导航、记录 ID 保留、过期查询代次校验及窗口尺寸类型修正；源码已实现，Windows NOT RUN。当前不自动加载下一页，最多 10000 页游标，实时变化时非快照一致分页。
- [ ] P0 原生复制/粘贴/删除、热键与目标焦点：未实现。
- [ ] 真实捕获/隐私策略、原子 payload 应用、认证 ACK、持久序号分配、游标缺口、TLS/配对：未实现；不开放网络。

产品级 17 项：9 PARTIAL、8 NOT STARTED、0 完整验收。本轮增加 1 项通过的独立集成测试，累计记录 7 项。

### 第五轮实施记录

- [ ] Ditto 进程内原生面板：新增 opt-in 热键入口、真实 DB 只读卡片、复制、原格式/纯文本粘贴、删除确认、双击、F12 回退源码；Windows 编译及运行 NOT RUN。
- [ ] 构建整合：独立 pinned worktree、受限源码替换、复用上游 SQLite 与 MFC；已检查七处补丁锚点，修正非唯一 UAC 注释；实际 staging、MSBuild NOT RUN（本地 github.com DNS 失败）。
- [x] CLIP_CREATE 多格式二进制载荷编解码：UNIT-05 PASS，允许列表、字节保留、截断、重复、异常长度、未知格式、16 MiB 边界。
- [ ] 同步真实格式提取、摘要哈希、接收事务、TLS、配对：未实现。
- [ ] 真实 Windows 焦点恢复及粘贴回归（包括 UAC、IME、竞争条件）、旧 Ditto 自动发送隔离及数据迁移：尚未验收。新原生面板默认关闭，须显式设置 DASTE_NATIVE_PANEL=1。

产品级 17 项仍为 9 PARTIAL / 8 NOT STARTED / 0 完整验收。详见 [嵌入式集成](EMBEDDED_PANEL.md)；历史轮次记录保留当时状态。

### 第六轮实施记录

- [x] 显式逐条授权后的单一 CF_UNICODETEXT 原始数据提取：SQLite fixture PASS，拒绝分组、未知记录、混合格式和无授权读取。
- [x] 严格 UTF-16LE 校验与 1 MiB 限制；拒绝内部 NUL、孤立代理项及异常长度；INT-04 PASS。
- [x] 独立接收隔离表：事务持久化、按事件 ID/来源序号/对象 ID 去重及冲突拒绝、信任状态及调用方验证指纹匹配；重启及撤销 fixture PASS。
- [ ] 真实 Ditto 数据库格式读取、远端记录应用至 Main/Data、端到端 ACK、网络配对/TLS、哈希、生产迁移和配额未完成；无网络开启。

产品级 17 项仍为 9 PARTIAL / 8 NOT STARTED / 0 完整验收。新增一项独立集成测试；真实 Windows 和双设备验收 NOT RUN。第六轮采用保守的 Unicode 单格式隔离接收，而非直接写入原剪贴板数据库。

### 第七轮实施记录

- [x] 设备信任登记：显式确认、64 位十六进制 SHA-256 指纹格式、拒绝覆盖已有身份或重复指纹，INT-05 PASS。
- [x] 撤销事务：信任状态更新、删除该设备待发队列及游标、拒绝直接重新授权，INT-05 PASS。
- [x] 单设备逐条批准的文本发送事务：读取已批准 Unicode、拒绝标记为远端的记录、原始字节快照、持久序号、事件和 outbox 原子写入、重启序号递增，INT-05 PASS。
- [x] 文本载荷取出、重试调度、调用方确认后的事务清理、撤销后孤立快照清理，INT-06 PASS。
- [ ] 已实现 64 MiB 发送载荷总量门禁，尚无边界专项测试；载荷为本地明文，不能投入生产。
- [ ] 实际证书生成、配对界面、Schannel、网络身份认证、真实网络 ACK 验证、接收隔离数据导入 Ditto、生产迁移仍未实现。没有网络启用。

产品级 17 项：10 PARTIAL、7 NOT STARTED、0 完整验收。累计 11 项独立测试记录 PASS。设备管理条目从 NOT STARTED 转为 PARTIAL；安全同步仍未通过产品验收。

### 第八轮实施记录

- [x] 文本 wire 协议：固定 12 B 帧头、ASCII 有界 ID、序号、UTF-16LE 内容、1 MiB 边界、拒绝截断和错误类型，隔离与应用 ACK 分离及完整事件匹配；UNIT-06 PASS。
- [ ] CNG 随机 ID、DER 证书 SHA-256 指纹及 DPAPI 用户级 blob 保护：源码实现、Windows smoke test 已添加，NOT RUN。
- [ ] Schannel 双向证书 TLS 1.2 握手候选：输入/输出 token 上限、证书 pin/有效期、本地证书与协商属性检查；源码实现，Windows 编译、双端握手 NOT RUN。仍缺证书私钥生成及保存、配对、TCP I/O、TLS record 加密解密、会话撤销和真实应用 ACK；不启用网络。
- [ ] 远端 Ditto 导入、实际同步调度、自动捕获与主程序整合尚未完成。

产品级 17 项：10 PARTIAL、7 NOT STARTED、0 完整验收；累计 12 项独立测试记录 PASS。Windows 专属代码未计入通过测试。

### 第九轮实施记录

- [x] TextStream 有界增量重组：任意分段、粘连多帧、异常头部/消息失败闭锁、1 MiB 载荷；UNIT-07 在 Linux C++20 + ASan/UBSan 实际执行 PASS。
- [ ] Windows TCP 候选：非阻塞数字 IPv4/IPv6 连接、绝对截止时间、部分写入处理、EOF、仅 loopback listener 及合成数据测试；源码已提交，Windows NOT RUN。无 LAN listener。
- [ ] Schannel TLS record 候选：已验证握手后查询 stream sizes、EncryptMessage/DecryptMessage、extra/不完整输入、拒绝 renegotiation、授权失败关闭；Windows 编译和真实握手/记录测试 NOT RUN。无 TLS 驱动、证书生成、真实配对及生产调用者。
- [ ] 远端 Ditto 入库、生产调度、自动捕获及主程序集成未完成；无应用网络启用。

产品级 17 项仍为 10 PARTIAL、7 NOT STARTED、0 完整验收；累计 13 项独立测试记录 PASS（历史记录保留）。

### 第十轮实施记录

- [x] 通用单 worker 会话驱动：握手分段、extra 缓冲、最后 token、记录分块收发、授权失败/异常/超时关闭；UNIT-08 合成 transport/record fixture PASS（ASan/UBSan），不是实际 TLS 验证。
- [ ] WindowsTextSession：组合 Winsock/Schannel/TextStream，核对 Create/Ack 的方向及 origin，按操作复查调用方信任 gate；Windows NOT RUN。
- [ ] Windows 证书管理：显式 PowerShell 生成 CurrentUser/My 非导出 CNG RSA 测试证书、双用途 EKU、SHA-256 DER pin、按 pin 加载有 CNG 私钥的证书；不添加 root trust、不替换既有身份；Windows NOT RUN。
- [ ] 本机 TLS 测试入口：两证书、1 MiB 合成文本、隔离 ACK 及撤销；仅源码，未编译/执行；不启动生产服务。
- [ ] 真实配对、证书续期、负向握手、最终 ACK、接收实际入库、生产服务与 UI 集成仍未完成。网络默认不启用。

产品级 17 项：10 PARTIAL、7 NOT STARTED、0 完整验收。累计 14 项独立测试记录 PASS；UNIT-08 为合成驱动测试，不作为真实网络通过项。

### 第十一轮实施记录

- [x] 用户要求开始 GitHub Windows 编译验证；新增按 workflow 文件变更首次触发及手动触发的 Windows 托管 runner 构建任务，不对日常代码推送持续构建；已提交 `656ac3370c06e86bd3a0f9fa83f7f4810e2037fe`，未确认 Actions run 或编译结果。
- [x] OfflineTextImport 离线测试入库：核对固定 Ditto Main/Data 结构，逐条授权及信任记录复查，隔离记录完整匹配，Main/Data/metadata/receipt 原子写入，Unicode 摘要、原始 BLOB、来源标记、去重及本地删除后不复活，INT-07 C++20/SQLite + ASan/UBSan PASS。
- [ ] 直接 SQL 仅为离线 fixture 候选，CRC/排序/缓存/删除触发器等真实 Ditto 行为未验证；尚未调用主程序、真实用户 DB 或系统剪贴板。最终网络 ACK 与 TextDelivery 联动、真实迁移、配额清理仍未完成。
- [ ] 首次 Windows 构建结果已取得：upstream PASS、native-tests 16/16 PASS、daste FAIL；GUI/双机验证尚未执行。Actions 首次任务使用前一提交的代码快照，当前 HEAD 的新增测试需手动 Run workflow 再构建。

产品级 17 项：10 PARTIAL、7 NOT STARTED、0 完整验收；累计 15 项独立测试记录 PASS。

### Windows 首次编译纠错（2026-11-30）

- [x] Actions run 46427356146（656ac33）：原版 Ditto Release x64 MSBuild 0 errors；native-tests CTest 16/16 PASS（包括 Windows TCP/安全 smoke tests，未执行真实双向 TLS 手动测试）。
- [x] 读取 Daste 失败 job 141877657869：1614 errors、66 warnings；全工程强制 C++20 导致 MSVC 严格模式与旧 MFC/ATL 源码冲突。日志中的 C3861/C4596/C2440/C2664/C2665/C2059 多为旧源码兼容性问题。
- [x] 修正 stage_daste.py：保留固定 Ditto CP_Main 工程的 C++17 及原有 PCH/编译选项，嵌入式面板所用头文件不要求 C++20；独立 CMake 测试/同步模块仍采用 C++20。不修改 vendor 或屏蔽诊断。修改 workflow 文件以请求一次新 HEAD 构建；不启用日常 push 自动构建。
- [ ] 修正后 Windows Daste 编译结果待确认；真实 GUI、剪贴板、TLS、双机与发布验收仍 NOT RUN。

### Alpha 发行交付

- [x] 根据用户要求新增 v0.1.0-alpha.1 发布门禁及预览说明。仅同一提交所有 Windows 构建/注册测试成功后上传 Daste 集成版 ZIP（不是上游原版 artifact）、源码与校验清单，并创建 prerelease；无日常自动发布。
- [ ] 首次实际 Release / 可下载产物尚待确认；GUI、真实剪贴板、性能、网络与双设备仍未完整验收。

### Alpha 2：优先修复 UI

- [ ] 用户实际 Alpha 1 运行仍显示 Ditto。源码定位：新界面仅 hotkey 拦截且无有效目标即退回 legacy；托盘/CLI 入口绕过。改为新面板默认、入口覆盖、启动请求与 paste target 解耦；Windows 运行待验收。
- [ ] 新视觉布局、彩色类型标题、时间、真实格式筛选、搜索和快捷提示已实现源码。真实图像缩略图、来源应用图标、Pinboards、动画、毛玻璃、交互验收仍未完成。
- [ ] 发布 v0.1.0-alpha.2，保留 alpha.1，编译/测试门禁；实际发行待确认。不再增加同步底层直到主要 UI 可用。

- [x] Alpha 2 DIB 解码器（C++17 ASan/UBSan fixture PASS：行填充、上下行方向、截断、非法头、降采样）；实际读取 Data/Direct2D 绘制、格式筛选 fixture 已新增，Windows 待验证。保持现有 220 DIP 卡宽，避免破坏布局测试。

### Alpha 3 UI 实施

- [x] Alpha 2 Release 已核实，tag 指向 5cce68502bbaa17e3db35a5d07492eb5982d83bd（发布门禁成功，真实 GUI 未验收）。
- [ ] Alpha 3 源码：PNG 缩略图、较大图/Unicode 预览、右键动作、已有分组浏览、跨页及键盘路由。新增 WIC 和 DB fixtures，Windows 新版本未确认。
- [ ] 发布新增集成程序启动可见 DasteEmbeddedHistory HWND 冒烟门禁，隔离 portable profile；未执行确认。Alpha 3 发行需所有门禁通过。

- [x] Alpha 3 本地 C++17/SQLite ASan+UBSan：DIB 回归、现有分组查询、原始 Unicode 文本及详情、既有筛选/分页测试通过，四个测试文件 Git blob 已核对。Windows 实际界面启动门禁、WIC 和发行待确认。

### Alpha 3 UI 纠错与交互迭代

- [x] 实际 Actions #6 / 46459215142：native-tests、原版编译 PASS；集成版 MSBuild PASS，真实可见窗口 smoke FAIL，未发布。
- [ ] 启动路径与窗口验证修正候选：显式打开、独立顶级面板、进程窗口枚举/诊断；待真实 runner 重试，不降低发布门禁。
- [ ] UI 源码：收藏保护/过滤、分组新建/移动、主题/设置、鼠标高亮和分页按钮；真实交互验收待执行。未扩展同步。

- [x] 收藏筛选及既有 UI 数据查询回归：本地 C++17/SQLite ASan/UBSan + Werror PASS，哈希核对一致。写入操作、主题及真实交互仍待验收。Windows retry #46462759258 已实际启动，待结果。

### Alpha 4 UI implementation

- [x] Shared responsive toolbar geometry and bounded scroll animation math: PanelGeometryTest C++17 ASan/UBSan PASS (360–1920 DIP, hit tests, interrupted motion, reduced motion, jumps).
- [ ] Integrated two-row compact toolbar, DPI-scaled search placement, horizontal animation, clipped cards, bounded thumbnail LRU, actual Windows verification pending. No source app metadata fabricated; capture integration remains pending.
- [ ] Alpha 4 release requested, still requires original/integrated Windows builds, registered tests and real visible-window startup gate. Does not overwrite Alpha 3.

- [x] Alpha 3 retry 46462759258 已通过全部发布门禁，原版/集成版编译成功、19/19 CTest PASS，实际 DasteEmbeddedHistory 可见窗口 983×386；v0.1.0-alpha.3 实际 Release 与 ZIP 已核实。交互/视觉仍未完整验收。
- [ ] Alpha 4 实际 Windows run 46464025620 已启动，结果待确认。

### Alpha 5

- [x] Alpha 4 实际 Windows run 46464025620 完成：20/20 CTest PASS，原版/集成版编译及真实可见窗口 PASS，v0.1.0-alpha.4 ZIP 已核实。
- [x] 160/120 ms 动画控制器 C++17 ASan/UBSan 单元测试 PASS。
- [ ] 面板设置页、打开关闭动画、卡片类型标识、DirectWrite 省略及增强绘制门禁源码已实现，真实 Windows 验证待确认。Acrylic、来源图标、拖拽多选仍待开发。

- [ ] 独立 UI 截图证据任务：已发布 Alpha 4 ZIP SHA256 校验，隔离 portable profile，禁用剪贴板接收和联网选项，先创建空库再注入六条合成历史，PrintWindow 只截取目标 HWND，拒绝空白结果。源码已提交，runner 是否支持实际截图待确认，不影响 Alpha 5 独立编译。

### Alpha 6 UI

- [x] Alpha 5 实际发布：run 46466428381，21/21 CTest，集成版零错误及成功绘制门禁 PASS；Alpha 4 实际截图任务 46466816047 成功，artifact 15400624258，983×386，合成测试数据；未完成视觉评审。
- [x] PageSelection 独立 fixture C++17 ASan/UBSan PASS，48条边界、范围/切换/重置。
- [ ] 多选、选中边框、批量复制/收藏/移动、编号快速粘贴已接入实际面板；Windows 构建/真实交互待确认。批量操作非原子，不自动连续粘贴，不批量删除。同步未修改。

### Alpha 7

- [x] Alpha 6 run 46573212424 编译、注册测试、实际窗口绘制与发行 job success，v0.1.0-alpha.6 ZIP 已核实。
- [ ] 新增本地 owner 进程标签、独立元数据表与删除触发器、兼容旧库查询；真实 Windows 捕获待验证，图标仍未完成。
- [ ] 新增内部卡片拖拽到 Favorites / Pinboards、取消与目标高亮、CardDrag fixture；Windows 交互待验证。尚未实现外部拖放/重排序/Acrylic。

- [x] CardDrag math fixture local ASan/UBSan PASS, exact hashes verified. Separate SQLite metadata insert/duplicate/delete trigger PASS; added owner-label reader regression for next build, not in original Alpha 7 release candidate. Windows run 46577287806 confirmed started. No actual Windows capture or icon acceptance claim.

### Alpha 8 visual priorities

- [ ] Actual capture-time owner-window icons, optional DB blob, fallback glyph and icon cache; local byte validator fixture added; live Windows capture/visual verification pending.
- [ ] Official Desktop Acrylic with alpha-capable DComp renderer, material setting and solid fallback; actual blur, DPI, keyboard/child HWND and device loss acceptance pending.
- [ ] Gradient card headers, revised palette, spacing/radii; Windows screenshot review pending. Alpha 8 release gated on build/tests/render, not visual blur proof.

- [x] Alpha 7 run 46577287806 all jobs successful, v0.1.0-alpha.7 release verified. Alpha 8 OwnerIcon exact C++17 ASan/UBSan fixture PASS; isolated SQLite insert/duplicate/delete trigger PASS. Alpha 8 run 46578215560 started. Actual HICON capture and Acrylic visual effect remain unverified.

### Unified UI acceptance (user will review only after completion)

- [x] Alpha 8 run 46578215560 all four jobs successful; release gate passed. Actual icon capture and Acrylic visual effect still need acceptance.
- [ ] Alpha 9 source implements native editing, properties, code cards, stored payload/summary metrics, native sorting, single-card guarded swap, direct search input, brand icons/version metadata and branded launcher. Expanded reader fixture includes exact swap SQL. Windows run not yet confirmed.
- [ ] Remaining before unified acceptance: arbitrary insert/reflow and cross-page ordering; board rename/delete and accessible custom controls; richer format/file details; DPI/IME/multi-monitor/RDP, real clipboard and focus/drag actions, Acrylic/icon screenshot verification, final performance baseline; device controls dependent on actual safe sync, no fake status. Do not ask user to accept intermediate releases.

- [x] Alpha 9 isolated SQLite 3.46.1 query/swap test PASS (sort, keyset, group, code, stale compare and sticky). GitHub run 46580691794 started; actual full Windows test pending at check.
- [ ] Alpha 10 pinboard rename/empty inactive deletion, native MSAA snapshot and safe select/open, panel icon; build and accessibility acceptance pending. Full UIA fragments, multiselect accessibility, actual screen-reader test, arbitrary insertion reordering and cross-page reorder remain open.

- [x] Alpha 10 run 46581083321 all jobs successful, release confirmed. Alpha 9 compilation/test passed but publication failed; superseded by Alpha 10, no reissue.
- [ ] UI completion iteration: insert-relative ordering and cross-page pickup source implemented; guarded SQL fixture extended. Dense/tied target ranks rejected; full automatic reflow not implemented. Windows validation requested without intermediate release.

- [x] Insert-order helper tested locally C++17 ASan/UBSan + SQLite 3.46.1: before/after, group isolation, stale source, sticky, equal-rank target, precision exhaustion, unaffected ranks. Exact Git blob f535ac2e298a73738533cea06eae7dfcccbd27c7. Windows validation run 46585799880 started; no release requested.
- [ ] Separate actual Alpha 10 baseline UI evidence run: 60 synthetic records, native message-driven 48/12 page transition, real search, Unicode preview, Favorites and Settings transitions, verified executable ZIP, isolated profile with Acrylic disabled for screenshot. Does not exercise physical focus, paste, drag, owner capture, or compositor path. Must wait for actual result before marking pass.

- [ ] Native Pinboards grid and toolbar (responsive 2–5 columns, two rows; group list, actual create/open/rename/empty delete, keyboard/mouse paging, MSAA entries). BoardGrid fixture added; not yet in previous Windows validation run. Consolidate before next deliberate build.

- [x] Alpha 10 actual interaction evidence run 46586023446, job 142432000145 PASS (11 assertions, 60 real seeded records, 48/12 paging, search, Unicode preview, Favorites, settings). Actual 983×386 window screenshot artifact 15456494229 verified, visual review not performed. No physical keyboard/focus/paste/drag/Acrylic acceptance claim.
- [x] BoardGrid fixture local C++17 ASan/UBSan PASS for 320–1920 DIP, page and selection boundaries; exact Git blobs 40d1b5b66fcfedcbc020c84febf0e7b92d539209 / 6a23b363cef2074386b4986864cddf9afd5c6e54, isolated identical PanelRect declaration.
- [ ] Consolidated next build adds actual current-commit native interaction gate incl two seeded pinboards, real open/empty/history transition, screenshot. Must pass in addition to previous build/CTest/startup requirements. No intermediate release requested.

- [ ] Settings center three tabs, persisted theme/language/width/cache, guarded retention and named startup entry, bilingual main UI and refreshed palette. Source implemented; Windows validation pending; advanced hotkeys/capture/database and legacy dialogs remain.

- [x] Previous consolidated Windows run 46586524191: native tests, upstream/integrated compilation and real seeded Pinboards interaction gate all succeeded; no intermediate release.
- [ ] Current UI: settings/localization and richer previews implemented in source; includes new file-list/code-span fixture, original image dimensions and separate code/link/file styling. Current consolidated Windows verification requested; no release marker.

- [x] PreviewContent fixture local C++17 ASan/UBSan PASS; exact Git hashes b2226c04adebb07e536c05e3397edbc4b37b4ef8 and faaac259472993fd1dae6d0772fcde3972ce5134. Prior consolidated UI run 46586524191: 25/25 CTest, 17 real-window history/Pinboards assertions, actual screenshot and integrated build all passed. New consolidated run 46587807102 started; no intermediate publication.

- [x] Run 46587807102 completed all build/test/GUI jobs: 26/26 CTest and 17 actual seeded interactions; publication skipped.
- [ ] Native primary activation hotkey presets with rollback, clipboard capture control, current database info and additional localized status/properties; source implemented. Windows build and runtime registration/capture tests pending.

- [ ] Current integrated build requires actual native settings preference persistence (Chinese/English, cache, 72/84/96% width with geometry) and real CF_HDROP file-list display, in addition to prior history/Pinboards checks. No intermediate publication. Hotkey/capture/startup/retention side-effect tests are deliberately not performed by this fixture.

- [x] Run 46590486195 completed all build/test/GUI jobs; actual preference, width and CF_HDROP checks passed. Publication skipped.
- [ ] Layout page with persisted height 386/440/500 DIP and card width 184/220/268 DIP, geometry shared across drawing and hit-testing; DPI font/reposition and dark-card/high-contrast improvements. Windows validation pending. Very short work areas, full high-contrast and multi-monitor physical testing remain open.

- [x] CardLayoutTest, PanelGeometryTest, BoardGridTest local C++17 ASan/UBSan PASS; all six exact source/test blobs matched GitHub. New current-build gate verifies actual height change, card width, rendered capacity and reset. High contrast and DPI physical acceptance remain open.

- [x] Run 46592042090 all required jobs succeeded; publication skipped.
- [ ] User screenshot-driven visual refinement: search shell/cue, neutral cards, type glyphs, thin selection, restrained tint, centered empty state and consistent board/settings surfaces. Windows compile and screenshot review pending.

- [ ] Refined search field clear icon and centered empty state now covered by current actual native interaction gate; prior 26/26 registered tests and 44 integrated PASS lines verified. New visual screenshot still requires visual review.

- [x] Run 46595464312 required jobs succeeded, publication skipped; previous visual refinement and clear-query tests compiled and ran.
- [ ] Current visual iteration: bounded owner-window icon fallback, clean executable basename, larger bounded 224px thumbnails, fitted image frames, text line spacing, concise size/keyboard metadata, theme-aware code/file styling, actual light/dark/empty screenshot gate. Windows verification pending. No visual acceptance claim.

- [x] VisualMetricsTest local C++17 ASan/UBSan PASS, exact three Git blob hashes verified. Current Windows run 46596829809 started before the subsequent image-frame alignment and diverse synthetic screenshot ordering fix. Those small follow-up changes await next deliberate build; no intermediate release.

- [x] Run 46596829809 native-tests passed 27/27 including VisualMetrics; integrated jobs were still running when checked.
- [ ] New visual iteration: exact vertical toolbar alignment, 120ms hover entry feedback respecting OS animation settings, settings hover/selection/chevrons/toggle indicators, four persisted Acrylic tint levels (40/58/72/86 percent) independent of enable flag, expanded CTest and actual tint INI gate. Windows run pending. Actual Acrylic visual effect and menu/dialog visual restyling remain unverified/incomplete.

- [x] Run 46597513693 succeeded all required jobs; actual tint preference gate passed, three actual solid-path screenshots artifact 15462966333 (182506 bytes). Not visually reviewed.
- [ ] Native menu owner drawing, explicit localized Task Dialog buttons/negative default and modal database recheck implemented. Added actual filter menu paint/cancel gate. Windows compile, accessibility, menu selection, dialog and visual acceptance pending. No sync or release changes.

- [ ] Prior run 46599061990 native-tests succeeded but integrated compilation failed (LONG/int std::min/max mismatch, shadowed prompt identifier). Both repaired in current revision. Native create/rename dialog, preview surface and actual naming cancellation gate added; current Windows run pending. Legacy format editor and true material review remain open.

- [x] Run 46600133158 all required jobs successful; menu draw/cancel and native naming validation/cancel passed; publication skipped.
- [ ] Localized typography with installed YaHei UI detection in DirectWrite, native preview code font, explicit preview type, normalized display line endings, safe bounded allowlisted HTML text projection and actual HTML-only fixture. Windows verification pending. Styled HTML/RTF rendering and legacy format editor remain incomplete.

- [ ] Native read-only RichEdit preview for bounded allowlisted text RTF; stored rich format is now read even when Unicode text exists. Original fonts, colors and paragraphs are passed to the system control on a white document surface; unsupported destinations, oversized content, load failures and high contrast use text fallback. HTML styled rendering, independent editor and actual Windows verification remain open. Added parser fixture assertions; not executed at commit.

- [ ] Motion polish: high-resolution wheel accumulation, velocity-preserving scroll retarget, bounded selection and category/page surface transitions, longer panel travel, actual Acrylic rim and successful-render diagnostics. Added unit fixtures; Windows integrated and pixel inspection NOT RUN at source commit.

- [ ] Expanded native screenshot matrix (light/dark/empty/settings/Pinboards/plain/RTF/material path) and actual wheel navigation gates. Material-path evidence separates DWM from fallback; backdrop fidelity and 100/125/150/200% DPI inspection remain manual. Consolidated Windows build requested; no intermediate release.

- [ ] Screenshot feedback pass: inset card strokes and extended clip, neutral tab colors, larger bounded thumbnails, 64 px new owner icons with separate backwards-compatible storage, denser centered settings, translated back label, aligned footer, owner-drawn menu icons, top-edge height drag with persisted 360–720 DIP. Windows compile/visual acceptance pending. Existing 32 px icon records remain readable, not artificially restored.

- [ ] Application icon deduplication: bounded per-application 64px SQLite dictionary (NOCASE basename), bounded capture-thread cache, shared page DTO and renderer cache, backwards-compatible legacy per-clip fallback. New writes no longer persist per-clip icon blobs. Existing legacy tables retained for rollback. Fixture assertions added; actual test/build pending.

- [ ] Further visual pass: rounded native menu window with OS fallback, settings compact aligned value rows and shared geometry, full work-area width option, in-place Acrylic resize and revised real-window fixture coordinates. Windows build/interaction and pixel verification pending.

- [ ] UI live-reload foundation: strict bounded JSON visual tokens, event-driven directory notification only during panel lifetime, atomic validation/last-good state, shared draw/hit geometry, native typography/menu/motion parameters and defaults. No clipboard writes or dependency runtime. Native build and real live-reload interaction pending.

- [ ] Alpha 14: fixed GitHub channel pointer, version-bound immutable UI assets, HTTPS/size/SHA256/schema verification, async single-flight worker, atomic install/backup, rollback pauses auto, settings update menu. Full executable installer and live network acceptance pending.

- [ ] Alpha 15 P0: actual local save-batch notifications, debounced live first-page refresh preserving selected record, original target reactivation and bounded focus wait, executable icon extraction fallback and duplicate icon backfill. Windows real clipboard/focus/Chrome acceptance pending.

- [ ] Alpha 15 UI polish and final acceptance: real commit-triggered live clipboard capture gate, fallback local App Paths icons, aligned toolbar/footer/board labels, responsive settings, popup real Acrylic or solid fallback. Dedicated Alpha 15 UI update channel; Windows build and actual external paste/Chrome visual verification pending.

- [ ] Alpha 17: shared navigation, source-type header accents, custom opacity, native Mica/Mica Alt/Acrylic, optional experimental compositor blur approximation and distinct Glassmorphism rim, alpha mode, safe original DB discovery/read-only schema gate, fixed startup registration and debug isolation, guarded direct Ctrl+V input. Gaussian custom radius and true legacy Aero unavailable; external caret/real backdrop and database coexistence tests pending.


### Alpha 122 — portable clipboard capture boundary

- [x] Added a standard-library-only `IClipboardCapturePort` contract with an opaque generation/owner token, diagnostic observation timestamp and typed capture statuses.
- [x] Added the Win32 adapter with a stable sequence/owner observation and stale-generation validation; retained Ditto's native `CClip::LoadFromClipboard` and OLE serialization path.
- [x] Updated the staged CopyThread patch to use the adapter for the existing pre/post-load clipboard identity checks; retained the prior capture exclusion and source-app checks.
- [x] Added portable tests for valid/invalid tokens, ownerless observations, generation and owner changes, and unavailable/denied/unsupported/cancelled/failed outcomes. Registered them in both portable and root CMake test matrices.
- [x] GitHub CI #272/#273, upstream/integrated Windows Release builds and live clipboard/real-paste fixture passed. Manual testing on the user's own Windows machine remains recommended.
- [x] Canonical multi-format descriptor/payload model, bounded byte ownership, cancellation and generation revalidation are implemented. No macOS/Android clipboard adapter is claimed.


### Alpha 122 — shared multi-format payload contract (second increment)

- [x] Added stable platform-neutral IDs and descriptors for Unicode text, legacy ANSI text, RTF, HTML, PNG, DIB and DIBV5.
- [x] Added per-format encoding metadata and optional ANSI code-page metadata; UTF-8 and UTF-16LE text representations are expressible without exposing Windows handles.
- [x] Added owned byte storage, bounded copy/move insertion, lookup, removal, duplicate detection and invariant validation; the aggregate payload limit is 16 MiB.
- [x] Added C++17 tests for all supported format IDs, copy isolation, move rejection, encoding metadata, invalid buffers, duplicates and aggregate limits; registered in root and portable-core CMake test matrices.
- [ ] Map Win32 native format IDs to the shared model and implement bounded/cancellable OLE reads with sequence revalidation.
- [x] Bridge the shared model into the production CClip capture path without replacing Ditto's database format or paste mechanism. The optional portable snapshot is in-memory only; it does not yet have a database sidecar or sync outbox. CI #272/#273 verified live clipboard capture and real paste.


### Alpha 122 — versioned shared clipboard wire envelope (third increment)

- [x] Replaced the isolated string-name prototype codec with a versioned `DCP1` envelope over the shared `ClipboardPayload` model.
- [x] Encode/decode stable format IDs, explicit byte-encoding tags and optional ANSI code-page metadata; do not send native Windows format numbers or registered-format strings.
- [x] Reject bad magic/version, empty or excessive format counts, unsupported IDs/encodings, invalid code-page metadata, duplicate formats, empty/truncated/oversized payloads and trailing bytes.
- [x] Round-trip all seven supported formats and test every truncated prefix, malformed headers, duplicate IDs and aggregate envelope bounds.
- [x] DCP1 encode/decode is validated for all seven supported formats and malformed/truncated inputs. No live sync path is switched over; production transport remains disabled.


### Alpha 122 — atomic capture coordination (fourth increment)

- [x] Added `IClipboardPayloadReader` with the capture port/token and cancellation signal passed into the read operation.
- [x] Added a platform-neutral coordinator that observes once, checks cancellation, invokes the reader, validates the completed payload and revalidates the original token before publishing.
- [x] Added typed outcomes for captured, unavailable, denied, unsupported/no formats, cancelled, stale, invalid request, too large and failed.
- [x] Ensured all non-success paths return an empty payload; stale or partial data cannot be committed by the coordinator.
- [x] Registered C++17 coordinator tests in root and standalone portable-core CMake matrices.
- [x] Implemented Win32 native format mapping and bounded/cancellable HGLOBAL/IStream reads with generation revalidation. Windows native test and integrated Release validation passed.


### Alpha 122 — Win32 format map and bounded medium reader (fifth increment)

- [x] Map Unicode text, legacy ANSI text with CF_LOCALE source-code-page metadata (unknown code page is 0), RTF, HTML Format, PNG, DIB and DIBV5 to stable shared format IDs.
- [x] Copy HGLOBAL media into owned byte vectors with aggregate-size checks.
- [x] Read IStream media in bounded 64 KiB chunks; stop on cancellation, stale clipboard generation, read failure or the 16 MiB payload limit.
- [x] Preserve caller ownership of STGMEDIUM; the helper does not release the caller's COM medium.
- [x] Add Windows tests for format mapping, HGLOBAL, multi-chunk IStream, cancellation, denial, stale token, unsupported medium and oversize rejection.
- [x] Implemented IDataObject enumeration and COM medium ownership in a standalone reader. Production CopyThread avoids a second OLE read by deriving the snapshot from CClipFormats already loaded by Ditto.


### Alpha 122 — IDataObject enumeration and OLE lifetime (sixth increment)

- [x] Enumerate IDataObject formats with a bounded count and filter supported content media.
- [x] Release COM interfaces and STGMEDIUM exactly once; rewind IStream before bounded reads.
- [x] Read source ANSI code page from CF_LOCALE when available; never assume the host ACP.
- [x] Test unsupported/duplicate formats, denied reads, stale generation, cancellation and COM reference balance.
- [x] CI #269 passed; subsequent final Windows native tests passed 59/59.

### Alpha 122 — production CClip snapshot bridge (seventh increment)

- [x] Build the portable payload from Ditto's already-loaded CClipFormats; do not call OleGetClipboard/GetData a second time.
- [x] Bind the snapshot to the exact sequence/owner token observed by CopyThread.
- [x] Carry the owned snapshot in CClip memory while preserving original native formats, database persistence and paste behavior.
- [x] Clear/copy the snapshot with CClip lifetime and assignment.
- [x] Validate Unicode, ANSI/CF_LOCALE, RTF, HTML, PNG, DIB and DIBV5, stale/cancelled/oversize cases.
- [x] CI #272 and #273 passed all five jobs, including live clipboard, history, Pinboards and real paste.

**Alpha 122 publication gate:** automated acceptance passed. The snapshot is not yet persisted or sent; no live sync is enabled and no database migration is performed. Alpha 123 should address durable payload/outbox handoff with explicit privacy and trust gates before any production transport is enabled.

## 纵向侧边面板

- [x] 左侧、右侧停靠，默认仍为底部；宽度、密度、单列设置、内侧预览。
- [ ] 真实焦点粘贴、多显示器与混合 DPI、高对比度和屏幕阅读器验收（见 ACCEPTANCE_TEST）。

## Android 调研（备用笔记）

Android 10 及以后，读取系统剪贴板通常要求 App 在前台获得焦点或成为默认输入法。Daste 若做独立 Android 客户端，可先做分享菜单发送和前台收取，再把输入法作为用户单独启用的自动途径。与 iPhone CoreDevice 调试通道思路最接近的是 scrcpy，经用户授权连接后可获取剪贴板变化；Android 11 起可以使用系统的无线调试配对。
