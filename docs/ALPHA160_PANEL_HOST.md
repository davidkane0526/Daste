# Alpha 160 — injected panel host
The existing panel now includes only PanelHostServices, not DittoBackend,
DittoPanelOptions, or upstream GroupName. The staged legacy composition
binds DittoPanelHost before any UI action. Host-only options, fallback
paste target, tray/resource icons, database reopen, legacy editor, hotkey
diagnostics and MFC exception cleanup live behind the host contract.
Native profiles use the same backend panel, literal search, native payload
loader and native sync sidecar. Unsupported legacy settings are explicitly
read-only/unavailable; the panel never dereferences a missing legacy port.
The independent executable and acceptance/startup gates are the remaining
host integration work. CI must validate this refactor before release.
