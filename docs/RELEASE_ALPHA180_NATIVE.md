# Daste Native Alpha 180 — compatibility recovery candidate

Baseline: Ditto commit a80fd3536bc407cac8cce43b5682022282ace983. Alpha 174 was published after CI #424 passed. This candidate remains native Win32/Direct2D with private Desktop Acrylic and separate history, not a Rust rewrite.

| Stage | Upstream reference inspected | Implemented in this increment | Remaining difference |
|---|---|---|---|
| 175 | ClipboardViewer.cpp ValidActiveWnd/OnDrawClipboard; CopyThread.cpp OnClipboardChange; Clip.cpp LoadFromClipboard/GetAvailableTypes | stable snapshot before slow icon extraction, ownerless foreground fallback local-only, per-format retry retained | ownerless uncertain attribution, owner process access restrictions; user wildcard patterns other than all apps; rapid overwrites and Office delayed rendering require real app tests |
| 176 | Clip.cpp FindDuplicate/GenerateCRC/AddToDB; OptionsGeneral.cpp | format-order-independent exact-byte dedup, actual last capture ID | Ditto optional CRC normalization for RTF and padded text not yet equivalent; exact bytes preserved; complete retention semantics and backup restoration outstanding |
| 177 | ClipIds.cpp Render/GetTypes/AggregateData; ProcessPaste.cpp DoPaste | common Unicode and same-encoding CF_HDROP aggregation, explicit fallback prompt | RTF/HTML aggregation, ANSI-to-Unicode conversion, mixed encodings, restore clipboard after paste, complete script/paste options outstanding |
| 178 | HotKeys.cpp, DittoCopyBuffer.cpp, OptionsTypes.cpp, OptionsGeneral.cpp | Explorer taskbar recovery; native shortcuts retained | copy buffers, copy-and-save, script hooks, wildcard filters, advanced settings not completely ported |
| 179 | above fixed upstream sources, current native adapters | explicit gap list and regression checks | not complete Ditto feature parity |
| 180 | actual pinned Ditto executable, actual native listener | six synthetic format byte comparison, native capture and paste tests, portable, Acrylic and installer gates | actual upstream comparison CI not yet verified; real Office/Explorer and two-device tests outstanding |

The comparison job builds the pinned upstream from source and runs it in a fresh disposable portable profile with all types enabled. The same external producer writes Unicode, RTF, HTML, HDROP, DIB and custom bytes on both CI desktops. It compares actual legacy SQLite bytes with native listener bytes, not only a reconstructed reference algorithm. It does not claim comparison of every Ditto format, UI or paste path. The release gate refuses publication if this job fails. Historical source remains for reference; no runtime vendor dependency is reintroduced. Automatic sync continues to use stricter permissions than local history.

Installation: preserve native database and settings; close older clipboard manager before installing. Acrylic remains bundled. No actual Alpha 180 Release is claimed until publication succeeds.
