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
  - **PARTIAL** — 上游 SHA 与 GPL 已锁定，子模块已提交；原版 Release x64 未编译，NOT RUN。
- [ ] 原生 Direct2D 窗口、底部虚拟横向卡片。
  - **PARTIAL** — Win32 + Direct2D HWND 探针和虚拟卡片源码；Linux 布局单测 PASS；Windows/DXGI 未验证。
- [ ] Ditto 服务封装、热键、焦点恢复、文本/图片/HTML/RTF 格式回归。
  - **PARTIAL** — DTO、服务契约及基于锁定版 Main schema 的只读查询已实现；SQLite fixture PASS；真实 Ditto 集成、热键、焦点、格式回归 NOT RUN。
- [ ] 搜索、删除、复制、自动粘贴、错误反馈。
  - **PARTIAL** — 已实现只读历史分页、字面量搜索、参数边界及异常反馈；Linux SQLite fixture PASS。UI 接入、删除、复制、自动粘贴及真实 Windows 验证仍未实现。
- [ ] 两设备 LAN 和 Tailscale 同步、显式配对、认证加密、去重、断线补传、隐私排除、大小限制。
  - **PARTIAL** — 有界协议头及实验性事件/outbox 持久化表约束、重启保留 fixture PASS；生产事务写入、传输、配对、ACK、隐私门禁未实现；双机 NOT RUN。
- [ ] 性能基线及最小实际测试记录。
  - **PARTIAL** — 既有布局/协议头单测及新增历史查询、SQL 迁移 fixture 共四项记录 PASS；性能基线与实际 Windows 测试 NOT RUN。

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
  - **NOT STARTED** — 设备管理、撤销和隐私设置未实现；NOT RUN。
- [ ] 设置 UI、安装版/便携版、持续稳定性和性能验收。
  - **NOT STARTED** — 设置 UI、安装/便携、72h 测试未实现或未运行。

## P2 可选

- [ ] Paste Stack 顺序粘贴。
  - **NOT STARTED** — 顺序粘贴未实现；NOT RUN。
- [ ] OCR、正则高级搜索、跨设备显式文件传输。
  - **NOT STARTED** — OCR、正则、文件传输未实现；NOT RUN。
- [ ] 可选自建中转（端到端加密）、本地数据库加密。
  - **NOT STARTED** — 中转和 DB 加密未实现；NOT RUN。
- [ ] 可选本地 MCP（显式授权、最小范围、默认关闭）、脚本插件。
  - **NOT STARTED** — MCP、脚本插件未实现；NOT RUN。

优先直接构建真实原生 UI，不先做 Web Demo。每阶段保留可运行基线，避免重复实现上游功能。无真实 Windows 硬件或双设备时只能标记相应测试未运行。

## 阶段实施记录（2026-11-30）

| Phase | 实现状态 | 实际结果 / 下一门禁 |
| --- | --- | --- |
| 0 | PARTIAL | Git 子模块固定 Ditto、GPL、构建脚本已提交；Windows 原版构建、捕获、粘贴、资源测试 NOT RUN |
| 1 | PARTIAL | Win32/D2D HWND/DirectWrite 探针源码；DPI 与 target recreate 路径；DXGI、WIC、实际 Windows 测试 NOT RUN |
| 2 | PARTIAL | 卡片布局、导航及固定深色样例；布局单测 PASS；搜索、真实预览、主题与原生交互未完整 |
| 3 | PARTIAL | 模型/服务接口、只读 SQLite 查询、实验性 SQL 迁移；两个新增 fixture PASS；真实 Ditto DB、捕获、粘贴、焦点及 UI 集成未接入 |
| 4 | PARTIAL | 协议头边界及持久化表 fixture PASS；生产队列、TLS、配对、LAN/Tailscale 未实现；不启用网络 |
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
