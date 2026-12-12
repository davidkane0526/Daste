# Independent Ditto parity review — two perspectives

Baselines: Daste 27e85df9279bd80b79d3f3e8ecff8ac7e758c363; Ditto a80fd3536bc407cac8cce43b5682022282ace983. Previous successful Daste run 48912834014. Scope is Windows standalone, not the retained integrated fallback. This is a complete inventory of top-level Ditto C++ source/header/resource paths, plus targeted implementation review and action-surface cross-check. **Inventory is not a line-by-line audit of all 839 tree entries**, nested libraries or every setting. Absence below means no equivalent established; not a claim from filename matching alone. No new product feature or compatibility policy is introduced in this review.

## Pass A — implementation boundary

| Ditto code at fixed ref | Daste implementation | Finding and remaining test |
|---|---|---|
| ClipboardViewer, CopyThread, Clip, OptionsTypes, AddType | Win32NativeCaptureSession, NativeCapturePipeline, Win32LocalNamedClipboardReader, NativeEngineCompatibility | Capture, application allow/exclude glob, byte-backed named formats, delayed rendering and source icon tested. Tolerant local capture may omit unsupported formats; inspect partial-record UI and persistence. Ditto format allowlist and capture retry/ignore behavior require full setting comparison. |
| ClipIds::Render/GetTypes/AggregateData, CF_*Aggregator, HTMLFormatAggregator, RichTextAggregator | PayloadClipboardLoader, RichClipboardCompose, MultiFileDrop | Text/file/HTML and bounded RTF available. Confirm partial-format intersection, ANSI codepage, HTML relative URLs, RTF styles/tables/fields/OLE and mixed clip policies in real targets. Multiple PNG/DIB images have no corresponding aggregation branch. |
| ImageFormatAggregator::AddClip/GetHGlobal, OleClipSource::DoImmediateRender | PayloadClipboardLoader | Missing horizontal/vertical image composition (confirmed by absence of image aggregation in loader). |
| OleClipSource, ProcessPaste, ClipboardSaveRestore, DittoCopyBuffer | Win32ClipboardPayloadWriter, Win32ClipboardSnapshot, NativePanelMain::runShortcut | Actual global/local paste and five copy/cut/paste buffers passed. GDI, IStream, indexed virtual file streams tested; TYMED_ISTORAGE, TYMED_FILE, arbitrary DVASPECT, ptd and non-file indexed formats are not supported by current reader/writer contract. A strict snapshot must refuse incomplete capture. |
| MainTableFunctions, Clip, Crc32Dynamic, DeleteClipData, DatabaseUtilities | NativeHistoryStore, NativeHistoryRepository | Preserve groups, favorites, pins, backups, ID mapping. Native named comparison and legacy CRC are different mechanisms; full CRC/duplicate/retention semantics and large real DB migration remain unverified. |
| Clip_ImportExport::ExportToSqliteDB/ImportFromSqliteDB, ClipIds::Export | NativeHistoryStore::importDitto/mergeNativeSnapshot | Whole-history read-only import and merge are not proof of per-clip .dto import/export. No native equivalent established. |
| RegExFilterHelper::TextMatchFilters, Options | NativeCaptureAdmission, NativeHistoryRepository | Upstream has process-specific regex on copied content. Native application-name filtering is not this. Native query uses instr(lower(title),lower(?2)); advanced syntax, full payload query, Unicode case-fold and content regex behavior need parity. |
| ChaiScriptOnCopy, DittoChaiScript, ScriptEditor, DittoAddins::CallPrePasteFunction | NativeBackend::clipboardLoader; EmbeddedHistory::cardMenu | Native script argument throws; script menu excludes native scope. No native add-in lifecycle established. |
| Client/Server/SendSocket/RecieveSocket/FileSend/FileRecieve/OptionFriends | Native sync service / WindowsPeerConnection | Daste protocol replaces old transport; legacy Ditto interoperability intentionally absent. File transfer, friend slots, remote file retrieval not equivalent by default. |
| OptionsGeneral/QuickPaste/KeyBoard/Utilities/Stats/Types, Options | NativeSettingsStore, EmbeddedHistory::nativeSettingSupported | Whitelist migration preserves existing keys. Several legacy pages intentionally unavailable in native scope; settings aliases and actual semantics need individual mapping. |
| QPasteWnd/QListCtrl/GroupTree/ClipEditThread/EditWnd | EmbeddedHistory, NativeHistoryRepository | UI redesigned; core preview/edit/pin/group flows exist. Native edit limits and noneditable named records are real restrictions; no claim of feature-for-feature UI parity. |
| CP_Main, MainFrm, NTray, SystemTray, UAC_Helper, PowerManager | NativePanelMain, Win32NativeAppHost, Win32NativeShell | Standalone no vendor checkout; actual tray/Explorer tested. Elevated target paste, external command line contract, system fallback, sleep/resume need separate tests. |
| Rendering / dialogs / accessibility / logging utilities | DK/UI, NativeMenu, native settings | Redesign, not line-by-line port. Actual hardware DPI, HDR, screen reader, IME and long-run behavior remain open. |

## Pass B — action / observable behavior (independent of source directory names)

Read pinned ActionEnums.h and ActionEnums.cpp, native cardMenu, nativeSettingSupported, NativeBackend and PayloadClipboardLoader. Grouped by user-facing operation, including actions that are not necessarily used by the owner.

| Action family in Ditto | Native result |
|---|---|
| SHOWDESCRIPTION/NEXTDESCRIPTION/PREVDESCRIPTION, SHOWMENU/SYSTEM_MENU, NEWGROUP, NEWGROUPSELECTION, SHOWGROUPS, CLOSEWINDOW/FORCE_CLOSE_WINDOW, selection navigation, cancel filter, home/back group | Core preview/group/navigation/context actions exist; exact shortcuts, next/previous description, persistent window and system menu semantics not established. |
| NEWCLIP/EDITCLIP/CLIP_PROPERTIES, DELETE_SELECTED/DELETE_CLIP_DATA/DELETE_ALL_NON_USED_CLIPS | Preview edit/properties/delete/retention present; arbitrary new clip, per-format deletion and delete-unused semantics need exact verification. |
| PASTE_SELECTED/PASTE_SELECTED_PLAIN_TEXT/COPY_SELECTION, PASTE_POSITION_1..10 and plain variants, SAVE_CURRENT_CLIPBOARD, GLOBAl_HOTKEYS | Core actions and native global/local record/buffer chords exercised in prior CI; ten-position plain variants and complete configurable local action bindings need verification. |
| MOVE_CLIP_TO_GROUP, MOVE_CLIP_UP/DOWN/TOP/LAST, MAKE_TOP_STICKY/MAKE_LAST_STICKY/REMOVE_STICKY/REPLACE_TOP_STICKY_CLIP, SHOW_STARRED_CLIPS | Groups/favorites/reorder/pin available; replace-top and scoped sticky behavior not proven equivalent. |
| PASTE_MULTI_IMAGE_HORIZONTAL/VERTICAL, PASTE_AS_IMAGE | Image composition missing in loader; paste-as-image conversion not established. |
| PASTE_UPPER_CASE/LOWER_CASE/CAPITALiZE/SENTENCE_CASE, REMOVE/ADD LINE FEEDS, TYPOGLYCEMIA, ADD_CURRENT_TIME, TRIM_WHITE_SPACE, SLUGIFY, INVERT_CASE, CAMEL_CASE, ASCII_TEXT_ONLY, POSIXIFY_PATHS | Preview transformation exists in part; not equivalent to entire Ditto paste-time transformation set. Check actual paste semantics, no claim of absence for every action. |
| PASTE_SCRIPT, plug-ins | Confirmed unsupported in native backend. |
| COMPARE_SELECTED_CLIPS/SELECT_LEFT_SIDE_COMPARE/SELECT_RIGHT_SITE_AND_DO_COMPARE, EXPORT_TO_TEXT_FILE/QR_CODE/GOOGLE_TRANSLATE/BITMAP_FILE/WEB_SEARCH, GENERATE_GUID, EMAILTO_*/GMAIL, IMPORT_CLIP | No matching full native card menu action family established; review other paths before marking each missing. |
| SEND_TO_FRIEND_1..15, PROMPT_SEND_TO_FRIEND, SAVE_CF_HDROP_FILE_DATA, SET_DRAG_FILE_NAME | Native device send is different; old friend slots, file-data embedding, drag filenames need behavior comparison. |
| FILTER_ON_SELECTED_CLIP/APPLY_LAST_SEARCH/TOGGLE_SEARCH_METHOD, REFRESH_LIST, CONFIG_SHOW_FIRST_TEN_TEXT/SHOW_CLIP_WAS_PASTED, TOGGLE_LAST_GROUP_TOGGLE/TOGGLE_DESCRIPTION_WORD_WRAP | Core search/list available; individual old option and key behavior unverified. |
| ELEVATE_PRIVlEGES, SHOW_IN_TASKBAR, TOGGLEFILELOGGING/TOGGLEOUTPUTDEBUGSTRING, TRANSPARENCY_* | Native host/material differs; exact old toggles and elevated paste unverified. |

### Highest-priority open compatibility work
1. Make partial local capture visible and preserve unsupported-format evidence; implement or explicitly reject structured OLE storage (not equivalent to arbitrary HGLOBAL).
2. Implement image aggregation if full Ditto parity is required, and test actual Office/browser single and multi-clip paste. Complex native formats are not proven by synthetic IDataObject fixtures.
3. Verify search/filters and per-clip export/import; reconcile each legacy option and action with user requirements before porting niche features.
4. Do not reinstate legacy network or scripting execution automatically. Treat these as explicit design decisions.

## Application acceptance evidence policy

Actual browser copy and paste must use the installed browser, OS clipboard, Daste database, different ignored clipboard sentinel, normal global position hotkey and browser target DOM. Actual Word/Excel must use installed Office COM applications, not synthetic HTML/RTF. Missing/unlicensed Office must be reported as blocked, never passed. Structured storage probe uses a real IStorage and OleSetClipboard but synthetic provider; it documents a gap, not Office interoperability. Record exact application, format inventory, hashes, target semantics and failure. Keep all previous gates and frozen release intact.

## Upstream source inventory

### Capture / clipboard / OLE (32 files)

`AddType.cpp`, `AddType.h`, `Clip.cpp`, `Clip.h`, `ClipCompare.cpp`, `ClipCompare.h`, `ClipEditThread.cpp`, `ClipEditThread.h`, `ClipFormatQListCtrl.cpp`, `ClipFormatQListCtrl.h`, `ClipIds.cpp`, `ClipIds.h`, `Clip_ImportExport.cpp`, `Clip_ImportExport.h`, `ClipboardSaveRestore.cpp`, `ClipboardSaveRestore.h`, `ClipboardViewer.cpp`, `ClipboardViewer.h`, `ConvertRTFToText.cpp`, `ConvertRTFToText.h`, `CopyProperties.cpp`, `CopyProperties.h`, `CopyThread.cpp`, `CopyThread.h`, `OleClipSource.cpp`, `OleClipSource.h`, `OptionsTypes.cpp`, `OptionsTypes.h`, `RegExFilterHelper.cpp`, `RegExFilterHelper.h`, `WildCardMatch.cpp`, `WildCardMatch.h`

### Paste / format aggregation / targets (25 files)

`CF_HDropAggregator.cpp`, `CF_HDropAggregator.h`, `CF_TextAggregator.cpp`, `CF_TextAggregator.h`, `CF_UnicodeTextAggregator.cpp`, `CF_UnicodeTextAggregator.h`, `DittoCopyBuffer.cpp`, `DittoCopyBuffer.h`, `ExternalWindowTracker.cpp`, `ExternalWindowTracker.h`, `HTMLFormatAggregator.cpp`, `HTMLFormatAggregator.h`, `IClipAggregator.h`, `ImageFormatAggregator.cpp`, `ImageFormatAggregator.h`, `OptionsCopyBuffers.cpp`, `OptionsCopyBuffers.h`, `ProcessPaste.cpp`, `ProcessPaste.h`, `RichTextAggregator.cpp`, `RichTextAggregator.h`, `SendKeys.cpp`, `SendKeys.h`, `SpecialPasteOptions.cpp`, `SpecialPasteOptions.h`

### History / groups / import / DB (26 files)

`Crc32Dynamic.cpp`, `Crc32Dynamic.h`, `DatabaseUtilities.cpp`, `DatabaseUtilities.h`, `DeleteClipData.cpp`, `DeleteClipData.h`, `FormatSQL.cpp`, `FormatSQL.h`, `GroupCombo.cpp`, `GroupCombo.h`, `GroupName.cpp`, `GroupName.h`, `GroupStatic.cpp`, `GroupStatic.h`, `GroupTree.cpp`, `GroupTree.h`, `MainTableFunctions.cpp`, `MainTableFunctions.h`, `Md5.cpp`, `Md5.h`, `MoveToGroupDlg.cpp`, `MoveToGroupDlg.h`, `NoDbFrameWnd.cpp`, `NoDbFrameWnd.h`, `SelectDB.cpp`, `SelectDB.h`

### Actions / shortcuts / panels (24 files)

`Accels.cpp`, `Accels.h`, `ActionEnums.cpp`, `ActionEnums.h`, `GlobalClips.cpp`, `GlobalClips.h`, `HotKeys.cpp`, `HotKeys.h`, `OptionsKeyBoard.cpp`, `OptionsKeyBoard.h`, `OptionsQuickPaste.cpp`, `OptionsQuickPaste.h`, `QListCtrl.cpp`, `QListCtrl.h`, `QPasteWnd.cpp`, `QPasteWnd.h`, `QPasteWndThread.cpp`, `QPasteWndThread.h`, `QuickPaste.cpp`, `QuickPaste.h`, `QuickPasteKeyboard.cpp`, `QuickPasteKeyboard.h`, `SearchEditBox.cpp`, `SearchEditBox.h`

### Network / file transfer / friends (31 files)

`AutoSendToClientThread.cpp`, `AutoSendToClientThread.h`, `Client.cpp`, `Client.h`, `CustomFriendsHelper.cpp`, `CustomFriendsHelper.h`, `FileRecieve.cpp`, `FileRecieve.h`, `FileSend.cpp`, `FileSend.h`, `FileTransferProgressDlg.cpp`, `FileTransferProgressDlg.h`, `FriendDetails.cpp`, `FriendDetails.h`, `FriendPromptDlg.cpp`, `FriendPromptDlg.h`, `OptionFriends.cpp`, `OptionFriends.h`, `RecieveFile.cpp`, `RecieveFile.h`, `RecieveSocket.cpp`, `RecieveSocket.h`, `SendMail.cpp`, `SendMail.h`, `SendSocket.cpp`, `SendSocket.h`, `Server.cpp`, `Server.h`, `ServerDefines.h`, `ShowTaskBarIcon.cpp`, `ShowTaskBarIcon.h`

### Scripting / extensibility (12 files)

`ChaiScriptOnCopy.cpp`, `ChaiScriptOnCopy.h`, `ChaiScriptXml.cpp`, `ChaiScriptXml.h`, `DittoAddin.cpp`, `DittoAddin.h`, `DittoAddins.cpp`, `DittoAddins.h`, `DittoChaiScript.cpp`, `DittoChaiScript.h`, `ScriptEditor.cpp`, `ScriptEditor.h`

### Host / tray / lifecycle / config (45 files)

`About.cpp`, `About.h`, `AdvGeneral.cpp`, `AdvGeneral.h`, `CP_Main.cpp`, `CP_Main.h`, `CP_Main_i.h`, `EventThread.cpp`, `EventThread.h`, `MainFrm.cpp`, `MainFrm.h`, `MainFrmThread.cpp`, `MainFrmThread.h`, `MessagePumpThread.cpp`, `MessagePumpThread.h`, `MultiLanguage.cpp`, `MultiLanguage.h`, `NTray.cpp`, `NTray.h`, `Options.cpp`, `Options.h`, `OptionsGeneral.cpp`, `OptionsGeneral.h`, `OptionsSheet.cpp`, `OptionsSheet.h`, `OptionsStats.cpp`, `OptionsStats.h`, `OptionsUtilities.cpp`, `OptionsUtilities.h`, `Path.cpp`, `Path.h`, `PerfTimer.cpp`, `PerfTimer.h`, `PowerManager.cpp`, `PowerManager.h`, `StdAfx.cpp`, `StdAfx.h`, `SystemTray.cpp`, `SystemTray.h`, `TrayWnd.cpp`, `TrayWnd.h`, `UAC_Helper.cpp`, `UAC_Helper.h`, `UAC_Thread.cpp`, `UAC_Thread.h`

### Rendering / controls / utilities (84 files)

`AlphaBlend.cpp`, `AlphaBlend.h`, `BitmapHelper.cpp`, `BitmapHelper.h`, `CGdiPlusBitmap.h`, `CreateQRCodeImage.cpp`, `CreateQRCodeImage.h`, `DPI.cpp`, `DPI.h`, `DialogResizer.cpp`, `DialogResizer.h`, `DimWnd.cpp`, `DimWnd.h`, `DittoDropTarget.cpp`, `DittoDropTarget.h`, `DittoPopupWindow.cpp`, `DittoPopupWindow.h`, `DittoRulerRichEditCtrl.cpp`, `DittoRulerRichEditCtrl.h`, `DittoWindow.cpp`, `DittoWindow.h`, `DrawHTML.h`, `EditFrameWnd.cpp`, `EditFrameWnd.h`, `EditWithButton.cpp`, `EditWithButton.h`, `EditWnd.cpp`, `EditWnd.h`, `FormattedTextDraw.cpp`, `FormattedTextDraw.h`, `GdiImageDrawer.cpp`, `GdiImageDrawer.h`, `GdipButton.cpp`, `GdipButton.h`, `HListBox.cpp`, `HListBox.h`, `HyperLink.cpp`, `HyperLink.h`, `ICU_String.cpp`, `ICU_String.h`, `ImageHelper.cpp`, `ImageHelper.h`, `ImageViewer.cpp`, `ImageViewer.h`, `MagneticWnd.cpp`, `MagneticWnd.h`, `Misc.cpp`, `Misc.h`, `ModernScrollBar.cpp`, `ModernScrollBar.h`, `MyDropTarget.cpp`, `MyDropTarget.h`, `NumberEdit.cpp`, `NumberEdit.h`, `Popup.cpp`, `Popup.h`, `ProgressWnd.cpp`, `ProgressWnd.h`, `QRCodeViewer.cpp`, `QRCodeViewer.h`, `RichEditCtrlEx.cpp`, `RichEditCtrlEx.h`, `SaveAnimation.cpp`, `SaveAnimation.h`, `ScrollHelper.cpp`, `ScrollHelper.h`, `SimpleBrowser.cpp`, `SimpleBrowser.h`, `Slugify.h`, `SnapWindow.cpp`, `SnapWindow.h`, `SymbolEdit.cpp`, `SymbolEdit.h`, `TabCtrl.cpp`, `TabCtrl.h`, `Theme.cpp`, `Theme.h`, `ToolTipEx.cpp`, `ToolTipEx.h`, `UnicodeMacros.h`, `WndEx.cpp`, `WndEx.h`, `httplib.h`, `memdc.h`

Nested directories, projects, resources and dependencies must still be individually inspected for full line-by-line audit. The source inventory is a coverage map, not evidence that all functions have been ported.
