# Daste UI 热重载（Alpha 13 起）

配置路径：程序目录下 `ui/Daste.ui.json`。保存后，打开的 Daste 面板自动应用有效配置，无需重启或重编译。配置文件夹在面板打开时被 Windows 目录事件监听；关闭面板时监听停止。Ctrl+Shift+F5 可手动重载（搜索框也支持）。新打开面板会重新读取配置。无联网、无脚本执行、不修改剪贴板数据库。

## 示例

```json
{
  "version": 1,
  "card.radius": 18,
  "card.gap": 16,
  "card.inset": 20,
  "light.bg": "#F3F3F3",
  "dark.card": "#252932",
  "font.body": 15,
  "menu.rowHeight": 36,
  "motion.scrollMs": 220,
  "material.tint": 63
}
```

实际文件是扁平 JSON 对象，键名区分大小写；整数（不要使用小数、布尔值或注释）、#RRGGBB 字符串。最多 8192 字节。重复键、未知键、非法数值、无效 JSON 全部拒绝，保留上一次有效配置。启动时无有效文件则使用内置默认值。省略字段即使用默认值，`{}` 可恢复全部默认。建议先复制备份，使用编辑器原子保存。删除或临时缺失文件不会在运行中丢弃上一次有效配置。

| 参数 | 默认 | 范围 / 含义 |
|---|---:|---|
| card.inset | 16 | 10–28 DIP |
| card.gap | 12 | 6–24 DIP |
| card.radius | 13 | 4–22 DIP |
| card.shadow | 1 | 0/1 |
| card.strokeTenths | 8 | 5–15，十分之一 DIP |
| card.selectionTenths | 18 | 10–30，十分之一 DIP |
| toolbar.radius | 9 | 3–16 DIP |
| search.radius | 10 | 4–16 DIP |
| footer.keyRadius | 5 | 2–9 DIP |
| settings.radius | 10 | 4–16 DIP |
| settings.maxWidth | 1800 | 640–2000 DIP |
| settings.rowHeight | 58 | 52–58 DIP |
| settings.rowGap | 19 | 8–19 DIP |
| font.body | 14 | 12–16 DIP |
| font.label | 12 | 10–13 DIP |
| font.heading | 17 | 15–19 DIP |
| font.medium | 13 | 11–14 DIP |
| font.edit | 15 | 12–15 DIP |
| font.code | 14 | 12–16 DIP |
| menu.font | 13 | 11–15 DIP |
| menu.rowHeight | 32 | 28–40 DIP |
| menu.radius | 6 | 3–12 DIP |
| menu.highlightRadius | 4 | 2–9 DIP |
| motion.scrollMs | 150 | 60–500 ms |
| motion.revealMs | 160 | 60–500 ms |
| motion.hoverMs | 120 | 60–500 ms |
| motion.openMs | 200 | 60–500 ms |
| motion.closeMs | 150 | 60–500 ms |
| motion.travel | 32 | 0–64 DIP |
| material.tint | -1 | -1 使用设置页偏好；40–90 覆盖染色强度 |

颜色键支持 `light.` 和 `dark.` 前缀，后缀包括 bg、toolbar、active、foreground、muted、line、card、ink、cardMuted、selection、search。完整默认值见发行包 JSON。高对比度覆盖自定义颜色；系统减少动画和禁用透明度仍然有效。面板宽高、卡片宽度继续由用户设置管理。菜单打开、正在拖拽、输入法组字或窗口过渡时暂缓应用。已打开的菜单不在交互中改变尺寸；下一次打开采用新参数。字体只支持字号，不接受外部字体路径。尚未抽离全部布局、图标、富文本编辑、命令和交互逻辑；这些仍需修改 C++ 并重新编译。

## 验收

Windows fixture 通过真实窗口属性核对重载前后的渲染版本与间距、半径，检查非法配置不污染有效状态、恢复默认、保留历史。实际截图和 Windows 运行结果以 Actions 为准。不得将代码提交视为通过。


Alpha 14 adds an optional remote UI channel. See [GitHub UI update](UI_REMOTE_UPDATE.md). Remote update replaces the local config after saving the last valid configuration as `Daste.previous.json`; turn off automatic UI updates before making a local customization you want to preserve.

Alpha 15 uses up to three settings columns, depending on available width. The native channel is separated from Alpha 14; existing Alpha 14 installations do not receive incompatible UI bundles.

Alpha 17 accepts 0–100 opacity integers; direct user opacity in Settings takes priority over remote visual tokens. Alpha transparency uses whole-window alpha (10% minimum visible); DWM backdrops apply the chosen overlay opacity, not an OS-guaranteed blur strength.
