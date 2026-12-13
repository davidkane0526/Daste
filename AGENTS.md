# Daste 开发代理规范

## 项目原则

Daste 是唯一在维护和发布的产品，独立运行。依赖 Ditto 的兼容构建和 vendor/Ditto 子模块已退役（见 docs/LICENSE_AUDIT.md），不要恢复；旧 Ditto 数据库只通过导入迁移。Windows-only C++20 新增代码，Win32/MFC + Direct2D/DirectWrite 原生 UI、SQLite、Winsock/Schannel。参考 Paste 的交互，不使用专有素材。请先阅读 README 和 docs 下的 ARCHITECTURE、UI_SPEC、SYNC_PROTOCOL、DATABASE_SCHEMA、ROADMAP、ACCEPTANCE_TEST。文档是规划，不是已完成功能。

- 保留 git 历史、上游版权说明和 GPL-3.0 许可证。新功能只接入 Daste。保留旧配置键、数据库身份和历史测试所需的兼容标识。
- 不引入 Electron/WebView2/Qt/.NET 等大型 UI runtime；不做网页 Demo 代替真实原生窗口。
- 新 UI 通过 service/adapter 调用核心，不直接操作数据库；业务代码不得依赖 UI 控件。尽量少改上游 src。
- 单进程、事件驱动，后台无无意义轮询或连续 GPU 渲染；主线程禁止耗时 DB 查询、图片解码、网络传输。COM/OLE、SQLite 与窗口线程遵守线程所有权。
- 多设备同步默认本地优先；不得共享 SQLite 文件。明文或未认证连接不得承载剪贴板数据。必须有授权配对、加密、幂等、限制、排除规则及撤销；不得自动转发形成循环。不得记录剪贴板明文、密钥或配对码到日志。
- 不把 mock、静态检查、编译通过当作真实 Windows 功能验证。测试未执行就标 NOT RUN；禁止虚构通过结果、性能、release。
- 保留数据迁移备份和旧 UI 回退能力。不能未经明确要求清空数据库、删除上游功能、强推或重写历史。
- 默认以现有 main 分支为开发基线，不擅自建立分支或配置持续编译工作流；构建发布按实际用户要求执行。
- 按 P0 -> P1 -> P2 交付，先解决焦点、原格式粘贴和同步安全，再做高级功能。修改接口/schema/协议时同步更新对应文档和测试。
