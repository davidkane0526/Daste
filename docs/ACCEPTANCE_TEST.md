# 验收规范（未执行）

## 性能目标

在约定 Windows 11 x64 机器（记录 CPU/RAM/GPU/OS build、DPI、数据库规模、网络条件）使用 Release 构建，对比原版 Ditto，记录中位数/P95 及峰值。目标不代表实测。

| 指标 | 目标 | 测量 |
| --- | --- | --- |
| 隐藏后台 Private Working Set | ≤30 MB | 空闲 5 分钟后 |
| 展开 UI Private Working Set | ≤60 MB | 常规文本与图片负载 |
| Private Bytes / GPU 内存 | 持续记录 | 包含缓存、峰值、72h 趋势 |
| 热键到首帧 | P95 ≤100 ms | 热启动 100 次，冷启动另记 |
| 空闲 CPU | 平均 ≤0.1% | 约定 CPU 归一化方法，5 分钟 |
| 万条历史搜索 | P95 ≤100 ms | 定义查询集合、冷/热缓存分开 |
| LAN 文本同步 | P95 ≤200 ms | 从捕获提交至远端可见，双方校时或 ACK RTT 辅助 |
| 动画 | 60–120 FPS | 按显示器刷新率；记录掉帧 |
| 稳定性 | 连续 72 h | 无崩溃、异常内存增长、同步丢失 |

## 功能检查

| ID | 用例 | 预期 |
| --- | --- | --- |
| C01 | 复制 Unicode、中英文、长文本、HTML、RTF、图片、文件路径及支持的自定义格式 | 正确入库、原格式粘贴 |
| C02 | Word/Excel/浏览器/VS Code/普通编辑器 | 选中记录自动恢复焦点并粘贴 |
| C03 | 高权限应用、RDP、锁屏、目标已退出 | 不误粘贴，不越权；可恢复或报错 |
| C04 | 连续复制、重复复制、仅复制历史 | 无意外重复和循环，顺序符合配置 |
| C05 | 搜索、收藏、编辑、删除、多选、拖拽 | UI 与实际数据一致 |
| U01 | 100/125/150/200% DPI、双屏、任务栏变化 | 尺寸和位置正确 |
| U02 | IME、键盘、触摸板/滚轮、主题、高对比度、无障碍 | 输入正确、交互可达 |
| U03 | 休眠、GPU 设备丢失、RDP、透明关闭 | 渲染恢复或安全降级 |
| S01 | 两台 PC 在 LAN/Tailscale 配对与文本/图片同步 | 加密、双向、完整 |
| S02 | 非授权设备、错误码、证书改变、撤销 | 拒绝访问 |
| S03 | 断网、丢 ACK、重连、重启、重复及乱序帧 | 不丢、不重、可补传 |
| S04 | 三节点环路、时钟偏移、并发编辑删除 | 收敛，无循环/复活 |
| S05 | 接收远端内容、敏感应用排除、暂停 | 默认不覆盖系统剪贴板，不发送排除项 |
| S06 | 超大帧、非法 schema、损坏 blob、未知版本 | 安全拒绝、无崩溃 |
| S07 | 文件路径、未知自定义格式 | 默认不自动传输；无无效远端文件承诺 |
| D01 | Ditto 现有 DB 导入、迁移中断、备份恢复 | 原记录完整、回滚可用 |
| D02 | 自动本地清理及明确全局删除 | 不误删其他设备数据 |
| P01 | 一万条记录、高频复制和搜索、大图、72h | 资源预算与稳定性有报告 |

每个测试保留环境、版本/commit、步骤、实际结果和日志（脱敏）。状态为 PASS / FAIL / NOT RUN，不将静态检查或 mock 标为真实验收。P0 必须通过实际 Windows 捕获/粘贴、授权双机同步及隐私门禁。发布前验证安装/卸载/便携模式、许可证及源代码提供义务。

## 2026-11-30 实际执行记录

环境：Linux x86_64 执行容器，C++20 编译器；无 Windows/MFC/Ditto GUI/双设备。GitHub API 可访问，容器直接 Git clone DNS 失败。

| ID | 状态 | 结果 |
| --- | --- | --- |
| UNIT-01 | PASS | CardLayout.h + CardLayoutTest.cpp 以 c++ -std=c++20 -Wall -Wextra -Werror 编译运行，空列表、导航、越界、缩放断言通过 |
| UNIT-02 | PASS | Frame.h + FrameTest.cpp 同样编译运行，版本、类型、长度、元数据、chunk 上限、完整性断言通过 |
| C01/C02/C03/C04/C05 | NOT RUN | 缺少 Windows 上游构建和 Ditto 适配 |
| U01/U02/U03 | NOT RUN | 缺少 Windows 交互及设备丢失测试环境 |
| S01/S02/S03/S04/S05/S06/S07 | NOT RUN | 无实际同步连接；UNIT-02 不等于 S06 端到端通过 |
| D01/D02 | NOT RUN | 无真实 Ditto DB 迁移实现 |
| P01 | NOT RUN | 无实测资源/长时运行数据 |

没有编译或发布 Windows EXE。上述两项独立单测不计入产品级验收通过项。

### 第二轮：实际执行（2026-11-30）

Linux x86_64；系统 SQLite 3.46.1（C++ 链接）；Python sqlite3 fixture。直接 Git clone 仍因 DNS 不可用失败。通过 GitHub 文件 SHA 核对，以下四个测试相关文件与本地已测试字节一致。CMake 新增测试注册已写入，整仓 CMake 配置与 Windows 构建尚未执行。

| ID | 状态 | 实际证据 |
| --- | --- | --- |
| UNIT-03 | PASS | `c++ -std=c++20 -Wall -Wextra -Werror HistoryReaderTest.cpp -lsqlite3 -o reader` 后运行测试库；分页、中文、字面量 `%_`、注入式输入、NULL、排除分组、越界和不存在文件拒绝通过 |
| INT-01 | PASS | `python tests/integration/MigrationTest.py DK/Storage/migrations/001.sql`；重复执行、Main/Data 保留、事务回滚、origin 序号唯一、外键拒绝及 outbox 重启保留通过 |
| D01/D02 | NOT RUN | 无真实用户 DB；备份执行器和 UUID 回填未实现 |
| C01-C05/S01-S07 | NOT RUN | 只读模块与 schema fixture 不替代 Windows 粘贴和网络端到端验收 |

测试提交：`03efec53626c674f7c79bbfa143b1e25c5d97840`。文件 blob：HistoryReader.h `46200abf5cf015e71736fbae6bafb88168f2ae5a`；HistoryReaderTest.cpp `fb6b32168b6128c2360e3cc7d1aafd396347a1b9`；001.sql `23b3da38a3cdc18aaee655462fcb22071df20402`；MigrationTest.py `0d98911ce2a0122b18a1f5c3379552d0ea34693c`。

### 第三轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| UNIT-04 | PASS | Linux `c++ -std=c++20 -Wall -Wextra -Werror -pthread -I DK/Services tests/unit/LatestQueryTest.cpp`；过期请求丢弃、最新结果、异常、停止后拒绝通过 |
| INT-02 | PASS | Linux `python tests/integration/SnapshotTest.py scripts/migrate_snapshot.py DK/Storage/migrations/001.sql`；活跃 WAL 数据保留、源库未迁移、拒绝覆盖、失败清理、拒绝已有 Daste schema 通过 |
| HistoryProbe Windows build/run | NOT RUN | 已编写原生窗口数据绑定与 EDIT 搜索，缺少 MSVC/Windows；没有真实截图或 EXE |
| D01/D02 | NOT RUN | 测试库不是用户真实 Ditto DB；原位迁移和 UUID 回填尚未实现 |
| C01-C05/S01-S07 | NOT RUN | 原生粘贴及网络尚未接入 |

本轮两项测试文件、实现及依赖 SQL 已通过 Git blob SHA 对照，确认与本地测试文件一致。测试代码提交 `d9935ad8240df4b0d7174c8169ce4ed7f54d5fc4`。整仓 CMake 与 Windows 尚未执行；Linux Git clone DNS 不可用。

### 第四轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| INT-03 | PASS | Linux `c++ -std=c++20 -Wall -Wextra -Werror -I DK/Sync tests/integration/OutboxTest.cpp -lsqlite3`；运行 v1 SQL fixture，退出码 0：拒绝无授权、来源设备/未授权/撤销设备不入队、重复事件不再入队、ID/序号冲突拒绝、队列写入失败回滚、重启保留、退避、错误 peer ACK 拒绝、重复 ACK 幂等、撤销后 due/retry/ACK 阻断 |
| HistoryProbe 分页 | NOT RUN | 新增源码与代次校验；无 Windows 编译或交互环境 |
| S01–S07 | NOT RUN | 无网络、真实 payload、认证、配对及双机；INT-03 不是端到端同步验收 |

代码提交 `755da06e926f0fe99dc3c4a488bf5027267746c2`；测试文件与本地 Git blob 校验一致：Outbox.h `9d497bb99ff21b932a83439c4b314791952c4992`、OutboxTest.cpp `5fce71ed6ec17d1548f76e780bb93deeaa6ae95b`、001.sql `23b3da38a3cdc18aaee655462fcb22071df20402`。整仓 CMake 与 Windows 构建本轮未运行。

### 第五轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| UNIT-05 | PASS | Linux `c++ -std=c++20 -Wall -Wextra -Werror ClipPayloadTest.cpp -o cliptest`，运行退出码 0；往返字节、所有截断前缀、尾部垃圾、未知名称、重复、空数据、16 MiB 上限通过 |
| Upstream patch anchors | STATIC CHECK | 已查固定 Ditto 源文件；原 UAC 注释有三处，替换为含粘贴日志的唯一锚点；非编译测试 |
| Staging / MSBuild / C01–C05 / U01–U03 | NOT RUN | Git clone/ls-remote DNS 失败；无 Windows 或实际剪贴板环境 |
| S01–S07 | NOT RUN | 编解码不等同于格式安全验证、接收应用、身份认证或网络传输 |

本轮实际本地 Git blob：ClipPayload.h `c93c8aa764ce8385c572343011c71f36631d0809`；ClipPayloadTest.cpp `93b4331ad7c9cfadfbc104d41ce2b7612341afde`。未生成 Windows EXE。

### 第六轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| INT-04 | PASS | Linux SQLite 3.46.1；`g++ -std=c++20 -Wall -Wextra -Werror TextInboxTest.cpp -lsqlite3 -o test`；`./test 002_inbox.sql fixture.db` 退出 0。UTF-16LE、授权读取、混合格式/分组拒绝、信任状态与指纹匹配、重复/冲突、重启、撤销、原 Main/Data 行数未变。使用合成 SQLite fixture，非真实 Ditto。 |
| S01–S07 / C01–C05 / D01 | NOT RUN | 未接入 TLS、主程序及真实数据；不声明网络身份验证或实际剪贴板成功。 |

本地测试文件 Git blob：TextInbox.h `cc6beb8ef531dbccf5052514c11c8c21f3f3a19d`；TextInboxTest.cpp `7f722a2ea11b987b7f480c4a9ee68db107a562e1`；002_inbox.sql `d80ae5c30f70b2f5b1923c3345a62c417bd7fbee`。本轮整仓 CMake、MSBuild 未执行；Git ls-remote 仍因 DNS 失败。

### 第七轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| INT-05 | PASS | Linux g++ C++20 `-Wall -Wextra -Werror`，SQLite 3.46.1；执行 PeerStoreTest + 001/002/003 SQL，退出 0。确认/指纹格式、重复 pin 与 ID、授权和来源拒绝、单 peer 入队、故障事务回滚、重启序号、撤销与拒绝直接再授权通过。 |
| 64 MiB quota boundary | NOT RUN | 已有总量查询门禁，无专项边界用例。 |
| S01–S07 / D01 / Windows | NOT RUN | 无真实配对、TLS、主程序同步或接收导入。 |

测试文件本地 Git blob：PeerStore.h `e35c278254015c13d715388d0445899df9be957b`；PeerStoreTest.cpp `c2766b5b1d1bdced7c5915da8c1396a8c180d0ab`；003_peer.sql `aadf2d2ccd0865afe088a97cceeab3c01b248587`。依赖 TextInbox.h 和 001/002 与第六轮记录一致。

| 第七轮补充 | 状态 | 实际结果 |
| --- | --- | --- |
| INT-06 | PASS | Linux g++ C++20 `-Wall -Wextra -Werror`，SQLite 3.46.1；TextDeliveryTest + 001/002/003 SQL，退出 0。冻结快照、拒绝错误指纹/暂停、退避、拒绝未发 ACK、重复 ACK、确认清理、撤销清理、其他设备队列保留、序号保留通过。 |

本地 Git blob：TextDelivery.h `756920da81589c7ffb27f9819a12468b59ed98f7`；TextDeliveryTest.cpp `1995930fcba47f631fed552d01c78720fa0ae67a`。真实网络 ACK、实际入库及 Windows 仍 NOT RUN。

### 第八轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| UNIT-06 | PASS | Linux `g++ -std=c++20 -Wall -Wextra -Werror TextWireTest.cpp -o wire`；运行退出 0。往返、截断前缀、尾部垃圾、非法长度/类型/ID/序号、ACK 阶段及对象/序号匹配、1 MiB 边界通过。 |
| WindowsSecurityTest | NOT RUN | Windows SDK CNG/DPAPI/Schannel；新增 smoke test 源码，未执行。 |
| 双向握手及 TLS record / S01–S07 | NOT RUN | 无真实证书、Windows 或双设备；握手候选无 socket 与应用数据接口。 |

UNIT-06 本地 Git blob：TextWire.h `9767e6d4d3f54509d7cb9eff9be16032bd26b186`；TextWireTest.cpp `db5eb24a23b72366d135a3ac451726f0290254db`。未执行整仓 CMake 或 MSBuild，未生成 EXE。

### 第九轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| UNIT-07 | PASS | Linux `g++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined TextStreamTest.cpp -o streamtest && ./streamtest` 退出 0，所有单切分点、连续两帧、异常头/内容闭锁、1 MiB 分段重组通过，无 sanitizer 报告。 |
| WindowsTcpTest | NOT RUN | 新增 loopback 合成 token 收发、EOF、非法地址源码；无 Windows SDK。 |
| TLS record / S01–S07 | NOT RUN | 新增 record API 但无真实证书、握手、加密链路或主程序调用。 |

UNIT-07 本地 Git blob：TextStream.h `b5a51cc30f9d1a413e3be1bcc31cad01ebe47797`；TextStreamTest.cpp `d79a73c6ae2fdf6ed202a8093d5682607a320b74`；依赖 TextWire.h `9767e6d4d3f54509d7cb9eff9be16032bd26b186`。Git ls-remote 仍因 DNS 失败；未执行整仓 CMake 或 Windows 编译，未生成 EXE。

### 第十轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| UNIT-08 | PASS | Linux g++ C++20 `-Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie`，SecureChannelTest 退出 0；合成 Socket/FakeTls：分段握手、保留 extra、最后 token、记录重组、分块发送、拒绝授权、截断握手、写入失败、握手失败及撤销后关闭。不是密码学或真实网络测试。 |
| WindowsTlsLoopbackTest | NOT RUN | 需要 Windows SDK 和两枚明确生成的测试证书；包含 1 MiB 合成消息和隔离 ACK，不触碰实际剪贴板。 |
| Windows 证书生成/加载、真实 TLS、S01–S07 | NOT RUN | 未执行 PowerShell、MSVC 或真实 Schannel；无双设备。 |

UNIT-08 本地 Git blob：SecureChannel.h `0ba847fc153120a7be3db8c0e05ef9a62d4132dd`；SecureChannelTest.cpp `fbee5e225a7c16a3f0e4db71587f0df61598343a`。Git ls-remote 仍因 DNS 失败；无整仓构建或 EXE。

### 第十一轮：实际执行（2026-11-30）

| ID | 状态 | 实际结果 |
| --- | --- | --- |
| INT-07 | PASS | Linux g++ C++20 `-Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie`，SQLite 3.46.1；OfflineTextImportTest + 实际 001/002/003/004 迁移 SQL，退出 0；合成 Main/Data 结构，实际 TextInbox::receive、授权、指纹、载荷匹配、原子回滚、UTF-8 摘要和 UTF-16LE BLOB、来源、重复及 tombstone/本地删除不复活通过。 |
| Windows build validation | NOT CONFIRMED | `656ac3370c06e86bd3a0f9fa83f7f4810e2037fe` 已推送首次触发配置，当前连接无可确认的运行记录（状态列表为空，通用 fetch 不允许 Actions endpoint）。不宣称已开始或已通过。 |
| Real Ditto import / S01–S07 / C01–C05 | NOT RUN | 无真实数据库及交互会话，离线 fixture 不等于 Windows 验收。 |

实际测试文件 Git blob：OfflineTextImport.h `cf7d50e45a8b7acfa6eaf88409a5ac2772569249`；OfflineTextImportTest.cpp `aca1463d7cbb5b644befcf20b92bf12d7e5eb6d8`；004_applied.sql `c750a4339f5266110963ffd8ab064fed84be7c96`；TextInbox.h `cc6beb8ef531dbccf5052514c11c8c21f3f3a19d`；001 `23b3da38a3cdc18aaee655462fcb22071df20402`、002 `d80ae5c30f70b2f5b1923c3345a62c417bd7fbee`、003 `aadf2d2ccd0865afe088a97cceeab3c01b248587`。整仓本地 CMake 未执行，git ls-remote DNS 失败；无 EXE 已确认。

### 首次 Windows Actions 结果与修正

实际 run：https://github.com/davidkane0526/Daste/actions/runs/46427356146 （commit 656ac3370c06e86bd3a0f9fa83f7f4810e2037fe）。

| Job | 状态 | 证据 |
| --- | --- | --- |
| ditto-build (upstream) | PASS | 141877657273，MSBuild Release x64，0 errors，artifact 上传成功 |
| native-tests | PASS | 141877657902，CMake Release 构建成功，CTest 16/16 PASS，5.89 s；Windows TCP/security smoke 已注册；证书双向 TLS loopback 手动测试未运行 |
| ditto-build (daste) | FAIL | 141877657869，MSBuild 1614 errors / 66 warnings；未产生集成版 artifact |
| 修正后的 Daste | NOT CONFIRMED | 移除 stage 脚本的全工程 stdcpp20 替换，保留原版 stdcpp17；请求新 workflow，尚无结果 |

首轮构建不含 95732d3 的 INT-07；不得将旧 commit 的 Windows 测试作为最新 HEAD 的全量验收。真实剪贴板、GUI、双向 TLS、双设备同步仍 NOT RUN。

### Alpha 发布门禁

已配置 `publish-alpha1` job，依赖同一 run 的 native-tests 和 ditto-build 两个 job（含原版/集成版矩阵）；下载的必须是 Daste 集成 artifact，源码 SHA 及 exe hash 校验后打包并创建预发布，附 GPL 对应源码。只有明确 release 标记或手动 publish_alpha1 输入才运行。当前只记录发布请求，实际 Release/资产 NOT CONFIRMED，不声称 GUI 或生产同步已验收。

### Alpha 2 UI 缺陷修复

用户报告 alpha.1 仍显示 Ditto；确认源码原先只拦截 WM_HOTKEY 且依赖有效外部焦点。改动启动、托盘、open、hotkey 入口，默认新 UI；浏览与粘贴安全检查解耦。新增类型筛选与彩色卡片，未进行真实 GUI 测试。Alpha 2 新构建/发布尚未确认，不能声称通过。

DIB thumbnail fixture：本地 g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie 实际执行 PASS；DibThumbnail.h Git blob b60a6c4bfa3febedc67f827e984f4597ca4ef142，DibThumbnailTest.cpp 8189a1481c0140af4c3ee97e987c58840dcd7ebf。仅验证解码器，不证明 GUI。扩展 HistoryReader fixture 和 Alpha 2 Windows 构建未确认。

Alpha 2 发布已确认（tag 5cce68502bbaa17e3db35a5d07492eb5982d83bd），根据发布流程 Windows 编译和注册测试成功；不是用户 GUI 验收。Alpha 3 新增 PNG fixture、扩展 HistoryReader fixture 和实际集成进程可见 HWND startup smoke；均尚未执行确认。未宣称交互/性能通过。

Alpha 3 local C++17 regression (2026-12-01 Singapore): DIB fixture compiled with -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie and passed. Expanded HistoryReader fixture compiled with -Wall -Wextra and same sanitizers, SQLite 3.46.1, and passed (board filtering, original UTF-16LE content, DIB details, search/classification/pagination). One preexisting misleading-indentation compiler warning at queryPanel return; no sanitizer error. Exact tested blobs verified against 22cf822: DibThumbnail.h 5e531b9a7a496c2e49974c6bbae0686a3e145861, DibThumbnailTest.cpp 8189a1481c0140af4c3ee97e987c58840dcd7ebf, HistoryReader.h da8f19e9fee7e3e88406634a0ba8111e632d2725, HistoryReaderTest.cpp 0d9cac3f6bcf0a183e7f6b2062dfa00b24243e3b. Windows WIC/visible HWND test and Alpha 3 publication remain unconfirmed at this check.

Alpha 3 first run: https://github.com/davidkane0526/Daste/actions/runs/46459215142. native-tests job 141990503813 success (including PNG), upstream job 141990504273 success, integrated job 141990504054 compiled successfully but Verify actual integrated native panel startup failed (no visible HWND within 35 s); publication job skipped. Exact root cause remains unconfirmed. Retry keeps visible HWND gate and adds PID/class enumeration, 60 s bound and class-only diagnostics, separate top-level window and startup routing. New UI functionality is not yet Windows validated.

Alpha 3 UI retry local test: expanded HistoryReader fixture PASS, g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie, SQLite; favorite filtering, group intersection, original text detail, image data, literal search and pagination all passed. Verified exact Git blobs at 863ce8e: HistoryReader.h 6e170ef54d115b82a0764e82e6c01267c712e47e; HistoryReaderTest.cpp f9622c3cc151bdb2b8d46aa7c0ee6795f777b71b. Actual write-side group/favorite actions, appearance and GUI interactions NOT RUN locally. Retry workflow run 46462759258 was in_progress when checked; release not yet confirmed.

Alpha 4 local test: g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie PanelGeometryTest.cpp, exit 0. PanelGeometry.h Git blob bb877a715f05b371387ab8e1bd0227050471134a; PanelGeometryTest.cpp 2c33e73716dd09736770e3b7513aff1a74694dd8. Tested geometry/animation math only, not live Windows render, input or frame pacing. Alpha 3 retry 46462759258 native-tests PASS when checked; integrated/upstream jobs still in progress. New Windows run and release not confirmed.

Alpha 3 retry completed successfully: run 46462759258, integrated job 142003139511 recorded 0 Error(s) and `PASS: actual integrated DasteEmbeddedHistory window, PID=9016, client=983x386`; native-tests job 142003139330 recorded 19/19 PASS (1.67 s), upstream and publish jobs successful. Release v0.1.0-alpha.3 and Windows ZIP verified via GitHub API. Not a screenshot, paste action, pinboard write, visual fidelity or DPI acceptance test. Alpha 4 local geometry blobs verified against 2450511, Windows run 46464025620 in_progress when checked.

Alpha 4 run 46464025620: integrated job 142007656397 0 errors, visible HWND 983x386, native-tests job 142007656750 20/20 PASS in 1.74 s, upstream and publication success, Release ZIP verified. Alpha 5 local PanelTransitionTest compiled g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie; exit 0. Tested blobs a8ad7b7851c71cf836d8c8cedd681537ca718c56 (header), 1fb054764b61bf960cd9c365a371cce7c0be65f9 (test). New Windows UI and render signal NOT RUN at this point.

Screenshot workflow source added: separate disposable Windows runner downloads verified Alpha 4 release, disables clipboard capture and legacy receive, requires a fresh empty database before seeding six synthetic entries, captures only the native window with PrintWindow; rejects uniform/blank capture. No screenshot produced or reviewed yet. Visual review and full GUI acceptance remain NOT RUN.

Alpha 5: run 46466428381 succeeded, native-tests 142016253082 21/21 PASS, integrated 142016253937 0 errors and completed Direct2D render (983x386), publication successful. Alpha 4 screenshot run 46466816047 job 142017632252 captured actual 983x386 window with synthetic data; artifact 15400624258 (72759 bytes) confirmed, visual inspection not performed. Alpha 6 local PageSelectionTest compiled g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie, exit 0; tested blobs PageSelection.h ffde4c5d020fbd8adfd0543a0e2e186c0e863205 and PageSelectionTest.cpp 149b2c3ea5470a52e08c3a2f510ff4db3dcc2fba. Multi-clip OLE, batch write side, quick-paste target and UI interaction NOT RUN. Windows build and release pending.

Alpha 6 run 46573212424 completed successfully (all 4 jobs), release ZIP verified. Alpha 7 new source capture/table/reader and CardDrag integration are code changes only at submission; Windows build, actual capture, drag, UI and DB write-side tests pending. No source icon or exact authorship claim.

Alpha 7 local checks: CardDragTest.cpp built with g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie and executed successfully. Exact Git blob hashes verified: PanelGeometry.h bb877a715f05b371387ab8e1bd0227050471134a, CardDrag.h 5e58334faa78737a74689cb7a7228a748b626c9c, CardDragTest.cpp a0dfd97fc82627d214efaf190ffcd13f947cac34. SQLite 3.46.1 separate in-memory fixture passed the exact metadata table, INSERT OR IGNORE and deletion trigger semantics; NOT a live clipboard capture test. Added HistoryReader owner-label regression tests in follow-up source commit, not executed in original Alpha 7 run 46577287806. Pinned upstream staging anchor counts each verified once. Windows run in progress when checked; real drag interaction, owner attribution and application icons remain unvalidated.

Alpha 8 code adds bounded actual owner HICON capture, byte validator fixture and transparent DComp rendering with solid fallback; Windows capture, compositor path, actual blur and visual fidelity NOT RUN at submission. Prior Alpha 7 native and integrated jobs had succeeded when checked; upstream/publication was still in progress. No claims of real acrylic visual acceptance.

Alpha 8 local validation: g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie OwnerIconTest.cpp exit 0. Exact Git hashes: DibThumbnail.h 5e531b9a7a496c2e49974c6bbae0686a3e145861, OwnerIcon.h ecdd4074cd2b810fdf8e6d1fc704f829a9b3afbe, OwnerIconTest.cpp 07d549562f36787f3f95691b5c29725532d29468. Isolated SQLite icon table insertion, duplicate preservation and Main delete trigger tested PASS. Actual HICON capture, DComp path, Acrylic effect and visual review NOT RUN locally. Alpha 7 run 46577287806 all jobs succeeded; Alpha 8 Windows run 46578215560 active when queried.

Alpha 8 run 46578215560 completed all four jobs successfully. Alpha 9 implementation adds exact native-order/swap SQL fixture (including stale, other-group and sticky rejection), code classification and brand asset generator. Tests and Windows build NOT RUN at submission; real interactive and visual acceptance remains open. User requests one unified UI acceptance after feature completion; intermediate alpha packages are engineering previews, not acceptance requests.

Alpha 9 isolated SQLite 3.46.1 fixture executed exact global swap and order/filter query successfully; native C++ test and staged resource generation pending Windows run 46580691794. Alpha 10 source adds MSAA accessibility snapshot and guarded empty-board removal; actual screen reader, COM interop, group writes and Windows visual interaction NOT RUN at submission. Full UI acceptance not claimed.

Alpha 10 all four jobs succeeded (46581083321); Alpha 9 native/integrated/upstream passed, publication job failed (46580691794). New insertion/cross-page pickup tests not yet executed on Windows at commit. No final UI acceptance claimed.

Insertion helper compiled and run locally (g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie, SQLite 3.46.1, exit 0); verified exact header blob f535ac2e298a73738533cea06eae7dfcccbd27c7. Independent in-memory fixture verifies before/after, stale rank, group separation, sticky guard, tied target, exhausted precision, unchanged unrelated order. Windows run 46585799880 in progress at check. New actual-window interaction evidence workflow against immutable Alpha 10 baseline has not run at submission; uses real HWND messages, not hardware input. No paste/drag or Acrylic acceptance claim.

Pinboards native browser code and BoardGrid fixture added after the insertion validation run began; this revision has not been Windows compiled or interaction-tested. Earlier evidence run targets released Alpha 10, not this board-grid revision.

Actual baseline UI interaction run 46586023446 / job 142432000145 completed successfully: 11 PASS assertions (48/12 page counts, search, exact Unicode preview, Escape, Favorites and Settings round trips); actual screenshot 983×386 artifact 15456494229 (20180 bytes). UI screenshot has not been visually reviewed. This does not test physical focus, real paste or material. BoardGridTest.cpp C++17 ASan/UBSan exit 0 with identical PanelRect declaration, exact Git hashes of grid and test matched. Current integrated revision adds same real-window tests plus two synthetic pinboards and verifies membership/empty/return; Windows run not yet confirmed. Earlier insertion run 46585799880 native-tests 24/24 PASS; integrated builds pending at check.

Settings/localization revision submitted; no new Windows build or GUI test run for these changes yet. Retention and startup changes must be verified in isolated profiles; do not test against user history.

Previous 46586524191 build and actual seeded native history/Pinboards gate succeeded; publication skipped. New settings, localization, file-list and code-span fixture, and preview rendering not yet validated on Windows at submission. Startup/retention side effects require isolated confirmation tests, not real user data.

PreviewContentTest.cpp compiled and executed locally with g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie; exit 0. Exact Git hashes b2226c04adebb07e536c05e3397edbc4b37b4ef8 (header), faaac259472993fd1dae6d0772fcde3972ce5134 (test). Two misleading-indentation warnings in test fixture for unbraced loops, no sanitizer error. Prior run 46586524191 native-tests 25/25; integrated job 142433660476 logged actual completed rendering and 17 interaction PASS assertions including actual Pinboards membership and empty board, screenshot 983x386. Current Windows run 46587807102 not confirmed at check; actual settings changes, language and new preview visual tests remain pending.

Prior run 46587807102 success: 26/26 CTest, integrated actual render and 17 history/Pinboards interaction assertions. This new source revision has not been compiled or tested. No live hotkey, capture or database changes exercised.

New gate verifies real native messages, actual portable INI writes, actual client geometry and the original stored CF_HDROP paths in native EDIT. Fixture has 60 clips, two synthetic groups, one protected record, and no real files opened. Current build not yet confirmed at submission. Hotkey registration, actual capture changes and physical-input paste not exercised.

Run 46590486195 succeeded all required jobs; integrated job 142446836235 logged actual settings persistence and file list PASS in addition to baseline. New layout source and expanded layout fixtures not yet compiled or run on Windows at submission.

Layout fixtures verified locally with g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie, all three exit 0. Exact Git hashes: CardLayout.h aa963cfc26c5136e62277da5c96b7689a5170a32, PanelGeometry.h 75cba4dcca1b3f747daa66084c30ec65e2b23666, BoardGrid.h 593aa8815452b6fa5aa34f8594fcbcf21e664944; tests respectively 1460692da11a667f67b18acd18b07a798db84d2a, a1b54af4a449d6a87d81e52239fc8d56a4250d35, f8c2e57c8c36c315dd84750a0c6b95304594fc93. Current Windows gate extends actual history rendering properties and tests real geometry/persistence. No current Windows result at submission; no actual high-DPI monitor, high contrast or material visual acceptance claim.

Run 46592042090 completed successfully. Current visual-polish revision source submitted; no real Windows rendering test result yet. User's screenshots demonstrate acrylic effect and history capture on their installed preview, but not this new revision. No visual acceptance claimed.

Visual-polish follow-up fixes declaration order for GDI theme color, hides the placeholder on focused native edit (caret/IME safety), resets success state on invalid query and verifies actual clear-query icon and empty-result round trip. Previous layout run 46592042090 native-tests 26/26, integrated logs 44 PASS lines; new visual revision requires Windows compilation and screenshot review. No synthetic screenshot claim.

Run 46595464312 all required jobs succeeded (publication skipped). New visual-metrics fixture and light/dark/empty screenshot capture gate added; this revision not yet Windows tested. Screenshot path uses actual process HWND and synthetic history only, Acrylic intentionally disabled for deterministic capture. Icon fallback remains best effort and does not read executable files.

VisualMetricsTest local g++ C++17 -Wall -Wextra -Werror ASan/UBSan exit 0; exact Git blobs VisualMetrics.h 1c5984805c82882273c104bc7a61ff5c83b86689, VisualMetricsTest.cpp 06f7371ef0c02e8142e66dc7c4c6cdc92d7cafcc, PanelGeometry.h 75cba4dcca1b3f747daa66084c30ec65e2b23666. Aspect fit, owner suffix and byte labels validated. Run 46596829809 started at 20df009f15a36f2aa23360eb40318da49d5980b8. Later follow-up aligns image frame with fitted drawing and places real image/link/code/CJK/file fixtures on first screenshot page, not included in that running build. No visual review or live owner-icon acceptance claimed.

Run 46596829809 native-tests 142467916107 27/27 passed; integrated jobs not yet confirmed at check. New tint/hover helper tests and real profile persistence gate added, current source not yet Windows tested at submission. Screenshots still use opaque fallback intentionally; physical hover timing and true material effect not accepted.

Run 46597513693 successful: integrated log includes real Acrylic tint INI write, actual light/dark/empty 983x386 screenshots; artifact 15462966333. Actual screenshots have not been visually inspected. New NativeMenu/NativePrompt source and filter paint/cancel test not yet run at commit; original menu fallback preserves high contrast. Task Dialog remains OS styled, not a custom dark dialog. No test performs destructive confirmation.

Follow-up after run 46599061990 was triggered: clear stale menu-paint signal before each owner-drawn menu, preserve native WM_CANCELMODE while menu is active, include standalone menu dependencies, and recheck active database after history deletion confirmation. These small follow-up source changes are not part of the running build; consolidated next verification required.

Run 46599061990 integrated compile failed with C2672 (NativeMenu.h width LONG/int) and C2064 (toggleCapture prompt shadow); native-tests passed. Current revision fixes both and adds native naming dialog and preview polish; actual dialog tests cover empty/valid name enablement and cancellation only, not create/rename persistence. New build not checked at submission. No release requested.

Run 46600133158 succeeded all required jobs, integrated 142479008684 logs confirm actual menu paint/cancel and naming validation/cancellation, three screenshots. New HTML-only preview and typography source/tests not yet executed at commit. HTML extraction is limited to supported tags, not a full HTML parser; native font appearance requires visual review. No data mutation tested by HTML fixture.


RTF parser isolated Linux C++17 test PASS (remote blob SHA 8d4ecc6d73ff748563d97cea5a07ea5a7b28a945 matched exactly; ASan/UBSan, 9 fixture assertions and 20,000 deterministic randomized inputs). This does not validate RichEdit or full RTF safety. Added disposable Windows mixed-format fixture and class/text/cancel gate; Windows execution and actual original color/font/paragraph appearance NOT RUN.


Motion/material/pixel evidence: high-resolution vertical/horizontal wheel fixtures, real selected-card and settled-scroll render properties, settings/Pinboards/plain/RTF window PNGs, and material-enabled profile with actual DWM-vs-solid path JSON. PrintWindow never establishes actual desktop blur, so the evidence explicitly marks backdrop fidelity NOT VERIFIED. Actual Windows execution and per-pixel visual acceptance NOT RUN at commit. No full-desktop screenshots or host transparency changes.


Alpha 11 publication commit 12d0d86 was observed failed in repository browser. The exact run/job logs were not available through the current connector. Static source inspection identified a C# conditional int expression passed to a uint P/Invoke parameter in the new wheel helper; corrected both message literals to uint. Retry requested with all gates retained; exact original failure and new build outcome not yet verified.


Alpha 12 screenshot-feedback source changes: added shared icon lookup/NOCASE uniqueness/legacy fallback and shared-pointer fixtures, alpha reconstruction and DIB downsampling assertions, settings geometry fixtures, real menu capture when custom popup is available, and full-width preference test. Existing 32/64 px legacy tables are not mutated. Windows build, screen-reader/keyboard menu verification, physical drag, actual Acrylic and pixel acceptance are pending at submission; no fabricated PASS.

Follow-up: small popup PNGs use a separate 180 px minimum width (main panel still 300 px). Added message-driven top-edge drag and persisted-height restore fixture; Windows result pending. No release gate removed.

Windows run #31 (46634905771), source 9ce4fce: native-tests PASS, upstream MSBuild PASS, integrated MSBuild FAIL (C2672 std::min/std::max at EmbeddedHistory.h:969, mixed int/LONG in height drag). Corrected by casting the entire coordinate expression to int before clamp. New release attempt requested; integrated test and publication not yet verified.


Windows run #32 (46638538958), source c699eed: native-tests PASS; original and integrated Release x64 MSBuild PASS (integrated 0 errors, 109 warnings); native startup PASS; pagination, wheel, history search, Unicode/file preview, Favorites, Pinboards, language/cache/width settings, layout presets and message-driven height drag PASS. Failure at menu screenshot diversity gate (capture-ui-fixture.ps1:357), before later checks. Native menu now uses the same real paint implementation for WM_PAINT/WM_PRINT/WM_PRINTCLIENT; screenshot fixture retries client-only/full-content window capture and samples compact menus more densely, retains 16-color minimum, and verifies keyboard Escape destroys the popup. No fake screenshot or gate bypass. New build requested, results pending.

Alpha 13 live-token acceptance: strict parser test covers duplicate/unknown/range/type/size errors, BOM/reset and live layout/motion consumers. Integrated Windows fixture writes a valid changed snapshot, verifies actual render revision and card geometry without restarting, retains the last-good revision after invalid data, resets with `{}`, restores packaged config, and preserves history count. All prior tests retained. At submission these new tests are NOT RUN; publication requires success.


Alpha 14: registered pure manifest contract tests and Windows CNG SHA-256, tamper/schema rejection, atomic file install/rollback tests using a disposable directory. Existing native UI fixture disables external update checks for deterministic offline testing and retains all local hot-reload and visual gates. Remote HTTPS fetching and actual device application from a newly published immutable UI asset remain NOT RUN until a real channel release is available. No Windows executable auto-replacement is included.


Alpha 15 gates: retained all existing Windows tests, adjusted fixture hit coordinates to actual responsive settings geometry, added real synthetic clipboard capture in a disposable profile and verified committed-copy event, same-panel search result and stored text preview. Native focus wait is fail-closed; external caret paste must additionally be verified with a real external text editor, including Chrome and foreground-change cancellation. No physical focus test or Chrome icon/desktop blur PASS claimed. Build and live capture NOT RUN at submission.


Alpha 16: new single-row footer geometry assertions cover alignment and non-overlap, with 24 DIP returned to cards. Package pinned upstream language files and supplements; integrated Windows fixture opens native settings, enters the actual core Options property sheet and asserts its Simplified Chinese title, General page controls (startup, limit, retention, preview, privacy, language) and OK/Cancel. Complete all-tab and nested dialog review is still required. At submission these gates have not yet been run.


Alpha 17 fixture changes preserve previous checks, adapt settings/board coordinates, assert arbitrary 63% opacity input using real numeric dialog and persisted profile; debug runner disables startup writes and DB auto-discovery. Pure geometry and visual token assertions updated. Existing compatible DB adoption uses read-only schema gate; true pre-existing installed Ditto adoption, original Ditto reopening after Daste, external caret and each live material require further Windows tests. No PASS claimed at submission.


Alpha 18: test stable program pointer parsing, numeric ordering inputs and fixed release URL. Existing UI-bundle checksum/schema tests retained. New Windows fixture requires actual foreground ownership transfer to a separate process window, then verifies panel dismissal; existing owned menu/dialog fixtures retained. Publication updates the native pointer only after checking the real published binary asset, with a CAS on the existing pointer blob. End-to-end release discovery and actual focus loss are not yet verified at submission.


Alpha 18 run #39 (46684008631) failed before job creation; the inline native-pointer regex was split across YAML lines. Removed the inline script and added standalone numeric release index maintenance with asset filtering, monotonic native version checks, and an offline self-test. Existing build and runtime gates unchanged; new run pending.


Alpha 19 removes the native EDIT paint region and uses Direct2D for all visible search pixels. Fixture retains existing query, clear and page transition checks and asserts the actual Win32 GetWindowRgn returns NULLREGION. Real visual and IME acceptance pending. No prior gates removed.


Alpha 20: add separate sticky and ordinary queries, same read snapshot, pin selection capacity 248 while keeping the maximum batch size of 48, pure geometry/SQL/selection tests, and disposable real-sticky Windows fixture verifying 48 ordinary records plus fixed pin, its ID and rendered X property after scrolling and both page transitions. Screenshot evidence and Windows results pending. No original gate removed.


Alpha 20 build repair: corrected a compile-time template deduction defect in the DirectWrite search hit test (DWORD vs UINT32), verified an isolated reproduction of the original failed expression and the corrected bounded arithmetic with a local C++ compiler. Added portable hit-position regression assertions. Original Windows push run logs were not available through the connector; full Windows rebuild remains pending. All prior gates retained.


Alpha 21: bundled native updater self-test under Windows PowerShell 5.1 is required before publication. Tests exercise managed path allowlist, checksum parsing, forced replacement failure/rollback, preservation of Ditto.db and Ditto.Settings in disposable directories. Real two-version end-to-end update, actual shutdown/restart and download remain pending. No prior build gates removed.


Alpha 22 adds region-empty AND outside-client tests for search and preview, plus actual external multiline textbox caret placement, verified HWND binding, real double-click paste, and exact resulting text. The test exercises real SendInput into a separate process (PowerShell fixture); it is not merely an HWND state check. RTF native parser is kept but visual preview is text-only in this iteration. No Windows run result claimed at submission. Prior gates retained, except RTF paint assertion now checks the offscreen parser text and absence of a native paint region rather than original rich styling.


Alpha 23: click native quick favorite and pin controls in real HWND fixture, verify identity and row counts, then re-pin via filtered history. Real paste gate additionally activates a real Ctrl+grave registered global hotkey in a running Daste process, validates the captured target and checks inserted external text. DasteLastPasteResult profile records 1=input submitted, 2=invalid target, 3=clipboard changed, 4=focus or release timeout, 5=input submission failed (no clipboard content). Existing test gates preserved. Actual Windows run and visual acceptance pending.


Alpha 24: grouped settings geometry and click fixture adapted for sidebar and compact layouts. Native update UI and hidden helper IPC implemented; actual two-version update acceptance remains pending. Existing updater offline self-test preserved. Native normal launch never silently falls back to legacy history; explicit diagnostic mode remains. No build result claimed at submission.


Alpha 24 retains the existing Windows build, updater self-test and real caret gates. Added capture of the in-panel update center and adapted settings tab and row hit testing. No live download/install is initiated by the UI fixture. The old Ditto process may still own a conflicting global hotkey; Daste does not steal it. Native UI initialization failure reports an error rather than displaying the legacy UI. The source filename Ditto.exe remains unchanged for the existing updater contract.


Alpha 25: updated Windows fixture for left-aligned settings, independent scale, compact search expansion, automatic height, 360 DIP preset, newest ordinary selection in presence of pins, and HWND identity across real hotkey reopening. Unit assertions for height and search geometry. All existing gates retained. Real Windows performance, registration recovery and animation measurements pending.

### Alpha 104 — short interaction endurance and idle cache lifetime
Alpha 103 run 47812029813 passed all required jobs including Windows PowerShell updater self-test. Alpha 104 cancels hidden search commit/watch/history refresh timers, rejects hidden/closing search commits, explicitly resets query/default history on reactivation, and trims disposable bitmap/title/body caches once after ten genuinely hidden seconds. Renderer, material companion, page, native HWND and editing data remain; no background polling or forced working-set eviction. Real external caret fixture now exercises ten same-process hotkey/escape cycles, fresh frames and default history, logs GDI/USER objects, handle count and private bytes, checks bounded post-warmup handle growth (16 GDI/USER, 64 process handles), verifies actual idle cache trim, hidden search suppression and same-HWND reconstruction. Existing input composition and real paste tests retained. CI pending; short runner endurance is not a 72-hour test, private byte log is not a memory target pass, and actual physical Chinese IME, multi-monitor, long-run CPU/GPU and hardware acceptance remain NOT RUN.

### Alpha 105 — V1.0 RC1
Alpha 104 run 47816223001 passed all required jobs. Ten hotkey cycles: GDI 37 throughout, USER 53→50, handles 380–382, private bytes 14364672→14385152; actual cache idle trim/reopen passed. These are short runner observations, not a long-run memory or CPU/GPU pass. RC1 native version 105 requests existing immutable prerelease pipeline with no removed gates. All prior native/UI regression gates, source/exe SHA, online install/offline reinstall, verified portable and installed update archive rollback and payload checks remain. Publication and actual user-machine acceptance pending. Refer to RELEASE_ALPHA105.md for manual acceptance and safe recovery scope.

### Alpha 106 — hidden capture and paint audit
Alpha 105 RC1 published via passing run 47818857034. Hidden clipboard commits previously armed a 90ms history refresh timer even though the handler refused hidden work; completed in-flight requests could also schedule reveal animations while hidden. Route refresh scheduling through visible/non-iconic/non-closing guard, retain dirty flag, suppress hidden reveal and paint, keep core clipboard persistence, hotkey, network preferences, renderer/material ownership unchanged. The actual disposable capture fixture checks a unique synthetic clip committed while parked, zero new refresh arms/page generations/paint counts over 500ms, same-HWND reload on hotkey, exact payload preview and guarded cleanup. This is not a measured idle CPU/GPU percentage or 72-hour pass. Windows CI run 47824195987 passed all three required jobs.


### Alpha 106 — verified build result
Windows Actions run 47824195987 passed native-tests, upstream Release x64 build and integrated Daste Release x64 build. This confirms compile/unit gates for Alpha 106, not a physical-machine idle CPU/GPU target or 72-hour endurance result.

### Alpha 107 — cancellable search and 100k history scale
Implementation committed in 7a97f8cd713d2c4a586e8d7d09fbf488139b109a. Windows Actions run 47829029684 passed: 44/44 CTest cases, upstream and integrated Release x64 builds, integrated panel startup and real history/Pinboards interaction. The 100k scale fixture passed in 2.70 s total test time, including pagination, no-match and cancellation checks; this is not the isolated query latency or a user-machine P95. LatestQuery cancellation is propagated to SQLite's progress handler and thumbnail decode boundaries. Empty browse short-circuits literal substring matching. A 100,000-row synthetic DB fixture checks three-page substring search, ordering, no-match scans, pre-cancel interruption and reader reuse. Timings are reported without a hardware-specific threshold. Actual 10k/100k user database P95 and Windows machine benchmark remain NOT RUN.

### Alpha 108 — redundant target work
Compare the actual live Direct2D target pixel dimensions before calling HWND Resize or AcrylicLayer::resize (DXGI ResizeBuffers and HDR intermediate reconstruction). Compare current target DPI before SetDpi. Preserve existing target transition, actual resize, device-loss, material, HDR and theme paths. New integrated fixture posts five WM_SIZE messages with actual client dimensions in solid and material-enabled profiles; requires unchanged target generation/resize and DPI calls, increased skip counters and successful history paint. Existing real height drag additionally proves resize is not disabled. Counters are operation counts, not GPU time; actual frame-time/VRAM/GPU measurements and physical HDR acceptance remain open. CI pending.


### Alpha 122 — clipboard capture boundary (first increment)

Portable `clipboard_capture_port` tests must pass under C++17 on the root test target and the independent Linux/macOS portable-core target. Cover a valid generation, zero-generation rejection, ownerless but valid observations, stale generation, stale owner, unavailable, explicit permission denial, unsupported, cancellation and unexpected failure. The diagnostic timestamp must not participate in identity comparisons.

The integrated Windows build must compile the staged `Win32ClipboardCapturePort` through Ditto `CopyThread.cpp`. Preserve the existing `CClip::LoadFromClipboard` and OLE path. Existing live clipboard fixture remains mandatory. Manual acceptance still required on a physical Windows machine: repeated rapid copies, clipboard replacement during a delayed-rendering read, empty/unavailable clipboard, configured excluded applications, source-app metadata, Unicode/RTF/HTML/image clipboard content, original-format paste and plain-text paste. Confirm no duplicate, stale or partially captured entry is committed. CI completion is not physical-device acceptance.


### Alpha 122 — shared multi-format payload model (second increment)

Run `clipboard_payload_model` in both the root CMake test suite (C++17) and standalone portable-core matrix. Verify stable descriptors for Unicode text, ANSI text, RTF, HTML, PNG, DIB and DIBV5; accepted encoding combinations; preservation of ANSI code-page metadata; rejection of invalid metadata, unsupported IDs, empty/null buffers and duplicate formats; copy-in isolation; move-in ownership; remove/clear accounting; and exact 16 MiB aggregate bounds. Confirm `valid()` remains true after every accepted mutation.

This is a data-contract gate, not proof of native clipboard capture. The existing Ditto `CClip::LoadFromClipboard`, OLE serialization, database persistence, sync wire format and paste behavior must remain unchanged in this increment. The subsequent Win32 adapter must test HGLOBAL and IStream paths, oversized streams, cancellation, clipboard generation changes during delayed rendering, and original-format paste before the Alpha 122 release gate can pass.


### Alpha 122 — DCP1 shared payload wire codec (third increment)

Run the existing `clip_payload` test against the shared `ClipboardPayload` type. Verify round-trip preservation for Unicode text, ANSI text with code page, RTF, HTML, PNG, DIB and DIBV5. Verify the `DCP1` magic/version, network-byte-order lengths, and rejection of every truncated prefix, bad magic, zero/excessive count, unknown format ID, unknown encoding, invalid code-page metadata, zero-length item, duplicate format, trailing data and input above 16 MiB. Encoding must reject a payload whose envelope overhead would exceed the wire limit. This is not live synchronization acceptance; the production delivery path remains unchanged until peer compatibility and security gates are separately implemented.


### Alpha 122 — atomic capture coordinator (fourth increment)

Run `clipboard_capture_coordinator` in both the root C++17 test suite and standalone Linux/macOS portable-core suite. Verify successful capture returns owned formats; cancellation before observation avoids calling the port; cancellation during reading discards the payload; stale token changes during reading are rejected by final validation; permission denial, unavailable, unsupported/no formats, too-large and invalid-token states map to the correct typed outcome; and a reader that reports success with an empty/invalid payload cannot commit. Every non-captured result must contain an empty payload. The Win32 reader must additionally revalidate during each long HGLOBAL/IStream operation.


### Alpha 122 — Win32 clipboard medium reader (fifth increment)

Run `windows_clipboard_payload_reader` on Windows. Verify the seven supported native formats map to stable IDs and correct encodings; CF_TEXT uses CF_LOCALE when available and otherwise records an unknown source code page (0); never assume the host ACP. Verify HGLOBAL copy ownership, IStream reads across multiple 64 KiB chunks, and rejection of null/unsupported media, permission denial, cancellation, stale generation, duplicate formats and data exceeding the remaining 16 MiB budget. The helper must not release the caller-owned STGMEDIUM. Subsequent IDataObject integration must verify format enumeration, delayed rendering, per-chunk revalidation, and release of each returned medium exactly once.


### Alpha 122 — bridge from Ditto's loaded CClip formats (seventh increment)

Verify CopyThread calls Ditto's existing CClip::LoadFromClipboard once. The portable snapshot must be copied only from the resulting CClipFormats and tied to the same clipboard sequence token captured before loading. Verify Unicode, ANSI with CF_LOCALE, RTF, HTML, PNG, DIB and DIBV5 snapshot bytes; unknown ANSI locale must be code page 0, never assumed host ACP. Verify snapshot owns bytes after source HGLOBAL changes/releases. A stale token, cancellation, unsupported-only payload, or 16 MiB overflow must leave the portable snapshot empty without dropping or altering the original CClip. Verify custom formats remain in CClip, original DB persistence and paste remain unchanged, and no second OleGetClipboard/GetData enumeration occurs.


### Alpha 123 — offline persistent multi-format outbox

CTest payload_outbox_fixture uses actual v1–v5 SQLite migration scripts and a dedicated on-disk fixture, closing and reopening the connection between claims. It checks denied consent/privacy/remote origin, untrusted peer pin, invalid and duplicate payload/event, event rollback on forced insert failure, legacy queue isolation, retry and recovery, exact envelope bytes after restart, final-receipt matching, no resurrection, monotonic origin sequence, revocation cleanup and aggregate byte quota. Register in root and standalone portable CMake; CI pending. Fixture does not certify an actual user DB, authenticated remote ACK, production handoff, byte-level resume or power-loss durability.


### Alpha 123 increment 2 — multi-peer fan-out

- [ ] C++17 compile of DCP1 codec and payload outbox in the root Windows test target.
- [ ] One event/envelope fans out to two or more independently trusted peers atomically.
- [ ] Per-peer ACK isolation; first ACK retains blob, final ACK removes it.
- [ ] Revoking one peer retains other peers' pending delivery; final revoke clears orphan blob.
- [ ] Unique-envelope byte/item quota does not multiply by peer count.
- [ ] All-or-nothing rollback when one peer is untrusted or one outbox insert fails.
- [ ] Retry and recovery clocks are independent per peer across DB reopen.
- [ ] Legacy text outbox cannot claim or acknowledge DCP1 events.
- [ ] Real user DB migration, capture-thread handoff and network remain NOT RUN / disabled.


### Alpha 123 increment 3 — post-commit capture coordinator

- [ ] Refuse to queue before local Ditto DB commit.
- [ ] Refuse when global sync opt-in or privacy policy is false.
- [ ] Refuse remote-origin content and missing/invalid local clip ID or payload.
- [ ] Require every target peer to be explicitly approved and trusted.
- [ ] Atomically persist local clip UUID mapping, event, shared DCP1 blob and per-peer rows.
- [ ] Reject a second create event for the same local clip ID/object ID.
- [ ] C++17 compile in the root Windows test target.
- [ ] Production MainFrmThread caller, persistent sidecar, trusted-peer enrollment and live network remain NOT RUN / disabled.


### Alpha 123 increment 4 — DPAPI payload protection

- [ ] PayloadOutbox construction requires a PayloadProtector; no implicit plaintext path.
- [ ] DCP1 is protected before storage and unprotected/validated before claim.
- [ ] Protected size bounded to 16 MiB + 4 KiB; quota counts ciphertext bytes.
- [ ] Portable fixtures use a test-only deterministic protector and verify restart round-trip.
- [ ] Windows DPAPI test verifies protect/unprotect, tamper rejection, empty and oversize rejection.
- [ ] Production store uses WindowsPayloadProtector; no plaintext production fallback.
- [ ] This does not encrypt original Ditto history DB or provide E2E transport security.


### Alpha 123 increment 5 — isolated Windows sidecar

- [ ] Open a dedicated LocalAppData sync DB; never reuse the Ditto Main/Data path.
- [ ] Reject same-path, remote-volume, reparse-point and unknown unversioned DB cases.
- [ ] Create/upgrade sidecar schema through v5 and fail closed on future/obsolete layouts.
- [ ] Verify quick_check, foreign_key_check and composite multi-peer primary key.
- [ ] Use WAL, synchronous FULL, foreign_keys, secure_delete and trusted_schema OFF.
- [ ] Round-trip DPAPI-protected payload across close/reopen.
- [ ] MainFrmThread capture hook and user-visible opt-in remain NOT RUN / disabled.


### Alpha 123 increment 6 — persistent identity and consent (Windows native)

- [ ] New sidecar starts at schema v6 and has exactly one default preference row.
- [ ] Both sync and receive-to-clipboard default to disabled.
- [ ] Local ID is generated once and remains identical after closing/reopening the sidecar.
- [ ] Device display name can be changed and survives reopening.
- [ ] Enabling sync or receive-to-clipboard without explicit confirmation is rejected.
- [ ] Disabling sync also clears receive-to-clipboard.
- [ ] Valid multi-peer v5 sidecar migration preserves existing payload and peer delivery rows.
- [ ] Experimental single-peer v5 sidecar and unknown databases fail closed.
- [ ] No change to Ditto Main/Data schema and no network/capture startup.


### Alpha 123 increment 7 — Secure Sync UI identity binding

- [ ] Opening Secure Sync initializes/reads the dedicated sidecar on a background worker.
- [ ] The UI thread never opens or retains the sidecar SQLite connection.
- [ ] A 32-character persistent local device ID is reported to the UI.
- [ ] The local device name can be edited and is persisted in the sidecar.
- [ ] Sync and receive-to-clipboard status both remain off by default.
- [ ] No listener, capture queue or clipboard replacement starts from opening settings.
- [ ] Results are discarded if the active history database path changes during the task.
- [ ] The Windows UI fixture verifies identity load, default-off consent and name persistence.

## 后端替换回归入口

- `native_history_store` 覆盖过期边界、绑定快捷键保护、旧 v2 只读、Ditto 使用记录与别名迁移、原生快照 ID 重映射。
- `native_backend_composition` 验证 Native 脚本能力声明和拒绝行为。
- `windows_clipboard_data_object` 必须验证混合 Unicode 与 IStorage 捕获只保存在本机、不能加入同步、严格快照拒绝。注入对象与 Windows 实际剪贴板分开验收。应用验收被跳过时记为 NOT RUN。

## 应用规则验收

- 独立核心测试覆盖表达式语法、预算耗尽、未知来源、缺失文本和默认行为。原生历史测试检查排除时没有入库、通知或同步，部分捕获去重与备份恢复保持标记。
- 浏览器保留原始仅复制流程，新增独立配置的自动粘贴流程。真实复制命中排除项后，再捕获普通富文本。使用位置快捷键后，由 Daste 发送 Shift+Insert，目标页面必须收到真实组合键并保留表格、中文、链接、列表。历史库只应包含未被排除的一条。

原生搜索回归见 NativeHistoryStoreTest。覆盖超出标题长度的中文、原始格式和编码载荷、分页、组合筛选、置顶、无效表达式及 SQL 特殊字符。Windows 手测时对大库连续切换正文和模式，确认只显示最后一次请求，输入法组合期间不提交，恢复普通搜索后保留关键词。

图像拼接验证包括 BackendReplacementTest 的数据库读取、方向、像素、白边、重复 ID、混合文本拒绝和超限场景。WindowsClipboardDataObjectTest 在隔离桌面从系统剪贴板回读两种方向的 CF_DIB。手动验收需在画图和 Office 中多选不同尺寸 PNG、DIB，检查位置、尺寸、透明背景、反向、仅复制，以及切换窗口或复制新内容后取消。

连续捕获测试保留 250 毫秒间隔的三条真实复制，第二条延迟渲染。NativeHistoryStoreTest 另用受控慢写入，让第一笔提交等待第二次剪贴板读取，验证所有权、重入去重、按序通知和精确快捷键复用。Windows 实测仍要求三轮全部成功，提交前不可报告已保存。


## 条目拖放验收（2026-12-25，本机 Release 构建，随 Alpha 232 发布）

| 项目 | 状态 | 实际结果 |
| --- | --- | --- |
| 拖放单元测试 `windows_card_drag` | PASS | 200 次完整循环：GDI 42→42、USER 2→2、句柄 337→337、私有内存 +2080 KB |
| 真实进程面板内拖动，隐藏桌面，窗口消息驱动 | PASS | 预热后 900 次，每次都出现磁贴，结束无残留；GDI 160 不变、USER 114→112、句柄 1110→1064；私有内存预热后 129.0 MB，之后在 130.7–133.3 MB 间波动，末次 132.7 MB |
| 同条件只点击不拖动的对照 | PASS | 私有内存 121.4→120.7 MB；拖动的常驻开销约 10 MB，不随次数累积 |
| 目标控件识别（原生 Edit 含光标位置、RichEdit、WPF TextBox；按钮、标签、空白窗口不误判） | PASS | 隐藏桌面中的真实控件，只验证识别，不含实际写入 |
| 全量 ctest（98 项） | 分次通过 | 最新代码同一轮 95 项通过。`windows_clipboard_data_object` 因系统剪贴板带隐私标记而失败，在独立窗口站（空剪贴板）重跑通过。`native_backend_composition`、`standalone_native_package` 因正在运行的 Daste 占用宿主租约而失败；最后一次修改 `Win32DropInput.h` 之前，停用该实例时两项均通过，之后未重跑 |
| 真实鼠标拖到独立测试进程的接受拖放控件（文本、文件） | PASS | 文本与文件路径均正确；分步跟踪确认剪贴板序号不变（2449→2449） |
| 真实鼠标拖到拒绝拖放的控件，经剪贴板粘贴 | PASS | 原生 Edit 按指针位置插入（`HELE2E-ALPHALO WORLD`）；WPF TextBox 经 UI Automation 写入；落在同窗口按钮上时写入原选定输入框，按钮点击 0 次；非输入窗口不写入 |
| WinForms RichTextBox | PASS（走粘贴） | 该控件只接受 MOVE，而 Daste 只提供 COPY，因此被拒绝后改用粘贴，文字正确。测试脚本原断言“此步剪贴板不变”为 FAIL，原因是断言有误 |
| 真实鼠标 30 次拖动资源（半数投递到其他进程） | PASS | GDI 133→133、USER 85→84、句柄 1018→1010、私有内存 126136→128432→128996 KB；无残留磁贴 |
| 拖到 Word、浏览器、VS Code、资源管理器、聊天软件 | NOT RUN | 以上均为测试窗口，未在这些软件中验证 |
| 多显示器、混合 DPI、高权限窗口、RDP | NOT RUN | |

## 纵向侧边面板验收（2026-12-26，本机 Release 构建，随 Alpha 237 发布）

运行方式：`--isolated-peer` 独立目录、合成数据、采集白名单为空的真实 `Daste.exe` 窗口，窗口消息驱动，150% 缩放单显示器。为不抢占使用者的前台窗口，界面检查使用的测试副本只关闭了“失去焦点后自动收起”，其余源码相同。

| 项目 | 状态 | 实际结果 |
| --- | --- | --- |
| 单元测试矩阵（95 项） | PASS | 最终源码同一轮 95 项全部通过 |
| `standalone_native_package` | PASS | 仓库源码构建的程序自检通过 |
| 停靠位置和尺寸 | PASS | 右侧、左侧均占满工作区高度，边距 8 DIP；320、380、480 DIP 宽度正确 |
| 设置中切换左侧、右侧、底部 | PASS | 立即生效并写入配置 |
| 滑入动画 | PASS | 右侧从屏幕边缘方向滑入并停在目标位置；左侧动画 NOT RUN |
| 列表、置顶组、舒适与紧凑、浅色与深色 | PASS | 截图检查，无重叠 |
| ↑/↓、Home/End、滚轮 | PASS | 选择与滚动位置正确 |
| 图片、文本、代码预览，预览中点选另一条 | PASS | 面板向内扩展，关闭后恢复宽度；预览中收起再打开，宽度正确 |
| 搜索输入 | PASS | 输入后结果和计数更新；输入法组合态 NOT RUN |
| 收藏、置顶、拖动置顶排序、置顶溢出 | PASS | 与数据库内容一致 |
| 拖动内侧边缘调宽 | PASS | 到 480 DIP 上限停止并保存 |
| 底部布局 | PASS | 历史列表、预览、布局设置截图检查；完整底部交互回归 NOT RUN |
| 真实焦点下的粘贴、失焦自动收起、Ctrl+1–9 粘贴 | NOT RUN | |
| 在侧边面板内编辑并保存、拖到其他程序 | NOT RUN | |
| 多显示器、运行中切换 DPI、高对比度、屏幕阅读器 | NOT RUN | |

上表在 Alpha 233 源码上执行。合并到 Alpha 236 beta 源码后重跑的项目：

| 项目 | 状态 | 实际结果 |
| --- | --- | --- |
| 单元测试矩阵（100 项）、`standalone_native_package` | PASS | 全部重新编译后通过 |
| 右侧列表、↑/↓、图片预览 | PASS | 软件绘制，截图检查 |
| 隐藏约一分钟、绘制设备释放后重新打开 | PASS | 右侧停靠，滑入并停在原位，内容完整 |
| 布局设置（含“绘制方式”），右侧、左侧、底部切换 | PASS | 显卡绘制，立即生效并写入配置 |
| 上表其余界面项目 | NOT RUN | 合并后未重跑 |

### 菜单透明度（随 Alpha 238 发布，2026-12-27）

测试副本关闭了菜单的失焦收起，便于截图。

| 项目 | 状态 | 实际结果 |
| --- | --- | --- |
| 右键菜单，浅色和深色，白、黑、花色背景 | PASS | 截图对比 237：更通透，文字清楚；浅色菜单压在纯黑背景上偏灰 |
| 单元测试（97 项） | PASS | `windows_clipboard_data_object`、`daste_hotkey`、`native_backend_composition` 未在本地跑，由发布流程执行 |
| 子菜单（转换后粘贴），浅色和深色，白、黑、花色背景 | PASS | 发布后截图检查：和右键菜单一样通透，文字清楚 |
| 托盘菜单，浅色和深色，花色、白色背景和面板 | PASS | 发布后截图检查：通透，文字清楚；没有单独压在纯黑背景上 |
| 深色菜单选中项的图标 | FAIL（238），PASS（239） | 237 和 238 选中时图标几乎看不见：高亮底板画在图标上面。239 先画底板再画图标，截图检查右键菜单和子菜单，深色和浅色都清楚 |
| “转换后粘贴”子菜单的中文名称 | PASS（239） | 238 有三项是英文；239 截图检查八项都是中文，并有单元测试 |
| HDR、高对比度 | NOT RUN | |

### 浮起效果（DKMaterial 1.4.0）、体积和内存（2026-12-27）

测试副本另外关闭了菜单的失焦收起，便于截图。

| 项目 | 状态 | 实际结果 |
| --- | --- | --- |
| 单元测试（97 项） | PASS | 同一轮通过；`windows_clipboard_data_object`、`daste_hotkey`、`native_backend_composition` 因使用者的 Daste 正在运行而未跑，由发布流程执行 |
| 菜单，浅色和深色，开和关 | PASS | 截图检查；开时为描边加阴影且无立体边，关时恢复原样 |
| 对话框，浅色和深色 | PASS | 截图检查 |
| 在设置菜单里点选“浮起效果” | NOT RUN | 开关状态通过配置键验证 |
| 主程序体积 | PASS | 4,811,264 字节（同法构建的 236 为 4,779,008），上限 5,000,000 |
| 私有内存，打开 / 菜单 / 隐藏 70 秒（MB，一轮） | PASS | 236 底部 69.8 / 79.7 / 50.0；237 底部 71.7 / 82.1 / 44.9；237 右侧 68.3 / 76.2 / 45.2 |

## Physical HDR / cross-network follow-up
Use docs/PHYSICAL_ACCEPTANCE.md and scripts/Collect-DasteAcceptance.ps1 for numeric, privacy-preserving live evidence plus the manual data equality checks. Status remains NOT RUN until actual devices are tested.
