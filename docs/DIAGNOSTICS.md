# 本地诊断日志与崩溃转储

所有文件只写在本机 `%LOCALAPPDATA%\Daste\Diagnostics`，不会自动上传。托盘菜单“关于”可以打开这个目录。

## 目录里的文件

| 文件 | 内容 |
| --- | --- |
| `Daste-<UTC时间>-<PID>.log` | 每个进程一份日志。超过 4 MiB 时续写到 `…-p2.log`、`…-p3.log`，每个进程最多 8 段。 |
| `Daste-<UTC时间>-<PID>.dmp` | 该进程崩溃时写的小型转储（线程、模块、句柄，不含整块内存）。 |
| `reviewed-sessions.txt` | 已经检查过的旧会话名单，避免重复报告。 |
| `debug-logging` | 用户自己建的空文件；存在时记录 DEBUG 级别。 |

启动时轮转：保留最新 24 个日志段且总量不超过 48 MiB，保留最新 6 个转储。

## 日志格式与级别

```
2026-12-19T06:31:01.123Z INFO  pid=4567 tid=4568 host_running code=0x00000000 msg=0x0
```

级别：`DEBUG`（默认不写，设环境变量 `DASTE_LOG_LEVEL=debug` 或建 `debug-logging` 文件后开启）、`INFO`、`WARN`、`ERROR`、`FATAL`。日志只记录状态、数量、错误码和模块名，不记录剪贴板内容、密钥、配对码、对端地址或路径。

主要事件：启动环境（Windows 版本、CPU、内存、显示器数、命令行开关名）、宿主模式、捕获线程启停与恢复、同步各连接的状态变化（`sync_state`）、睡眠/唤醒、注销/关机、分辨率和 DPI 变化、渲染失败、退出原因（`process_return` 表示正常结束）。DEBUG 额外记录每次捕获入库的条目编号和面板显示/隐藏。

## 能捕获的崩溃

崩溃时写 `FATAL` 行：`unhandled_exception`（异常码、类型、是否主线程、最后处理的窗口消息）、`fault_location`（模块+偏移）、访问冲突地址、C++ 异常类型、`minidump_written`，以及最多 48 帧 `stack_frame`（模块+偏移，可用 CI 保存的 PDB 解析）。报告由启动时预先创建的专用线程写出，所以栈溢出也能记下。

覆盖范围：

- 任意线程上未处理的 SEH 异常（访问冲突、栈溢出等）。
- 主线程 `std::terminate`。
- 任意线程的 `abort()`。工作线程上逃逸的 C++ 异常会走默认 terminate→abort（MSVC 的 terminate 处理函数是按线程设置的），以前因此会被 CRT 直接快速终止、日志空白，现在会记为 `abort_called`。
- CRT 无效参数、纯虚函数调用。
- 堆损坏（0xC0000374，未处理异常过滤器收不到，由向量化处理程序捕获）。
- 其他模块替换了进程的异常过滤器时，会恢复并记一条 `exception_filter_restored`。

进程内无法捕获的：`__fastfail`/栈缓冲区溢出检查（0xC0000409）、被外部结束、断电。下次启动会发现上次会话既没有 `process_return` 也没有崩溃记录，写入 `previous_session_ended_unexpectedly`，并从 Windows 应用程序事件日志复制同一 PID 的“Application Error 1000 / Application Hang 1002”记录（`windows_error_report`：异常码、出错模块、版本、偏移）。

如需快速终止类崩溃的完整转储，可由管理员自行开启 Windows 错误报告本地转储（Daste 不会自动修改 HKLM）：

```
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\Daste.exe" /v DumpFolder /t REG_EXPAND_SZ /d "%LOCALAPPDATA%\Daste\Diagnostics\WER" /f
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\Daste.exe" /v DumpCount /t REG_DWORD /d 3 /f
```

## 报告问题时发送

崩溃后先重新打开 Daste 一次（让它检查上次会话），然后发送：

1. 崩溃那次的 `.log`（含 `FATAL` 或被下一份日志的 `previous_session_*` 指向的那份）；
2. 重新打开后新生成的 `.log`（含 `previous_session_*` 和 `windows_error_report`）；
3. 同名 `.dmp`（如有）。转储可能含少量内存中的隐私数据，发送前自行判断。

## 自动验证

安装包冒烟测试（`cmake/TestNativePackage.cmake`）在隔离目录里人为触发六种崩溃并检查日志与转储：主线程 SEH、工作线程访问冲突、主线程 terminate、工作线程逃逸的 C++ 异常、工作线程 abort、工作线程栈溢出。
