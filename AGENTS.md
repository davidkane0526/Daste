# Daste 开发代理规范

## 项目原则

本项目以 Ditto 为底层，Windows-only C++20 新增代码，Win32/MFC + Direct2D/DirectWrite 原生 UI、SQLite、Winsock/Schannel。参考 Paste 的交互，不使用专有素材。请先阅读 README 和 docs 下的 ARCHITECTURE、UI_SPEC、SYNC_PROTOCOL、DATABASE_SCHEMA、ROADMAP、ACCEPTANCE_TEST。文档是规划，不是已完成功能。

- 先固定 Ditto 上游 commit，原版编译验证及性能基准；保留上游历史、版权、GPL-3.0 许可证。不要重复实现成熟捕获、OLE、粘贴、去重功能。
- 不引入 Electron/WebView2/Qt/.NET 等大型 UI runtime；不做网页 Demo 代替真实原生窗口。
- 新 UI 通过 service/adapter 调用核心，不直接操作数据库；业务代码不得依赖 UI 控件。尽量少改上游 src。
- 单进程、事件驱动，后台无无意义轮询或连续 GPU 渲染；主线程禁止耗时 DB 查询、图片解码、网络传输。COM/OLE、SQLite 与窗口线程遵守线程所有权。
- 多设备同步默认本地优先；不得共享 SQLite 文件。明文或未认证连接不得承载剪贴板数据。必须有授权配对、加密、幂等、限制、排除规则及撤销；不得自动转发形成循环。不得记录剪贴板明文、密钥或配对码到日志。
- 不把 mock、静态检查、编译通过当作真实 Windows 功能验证。测试未执行就标 NOT RUN；禁止虚构通过结果、性能、release。
- 保留数据迁移备份和旧 UI 回退能力。不能未经明确要求清空数据库、删除上游功能、强推或重写历史。
- 默认以现有 main 分支为开发基线，不擅自建立分支或配置持续编译工作流；构建发布按实际用户要求执行。
- 按 P0 -> P1 -> P2 交付，先解决焦点、原格式粘贴和同步安全，再做高级功能。修改接口/schema/协议时同步更新对应文档和测试。

## 第一个开发任务

导入锁定版本的 Ditto，记录上游 SHA 和构建依赖；构建 Release x64，运行原始捕获/粘贴测试；记录空闲/展开资源。然后建立 DK/Adapters 与 DK/UI/Renderer 的最小骨架，用实际 Win32 HWND + Direct2D 渲染验证。仓库已有固定子模块、原生探针和若干独立模块；实际实现与验收状态以 ROADMAP.md 和 ACCEPTANCE_TEST.md 为准，不假设任何 Windows 可执行文件已存在。
