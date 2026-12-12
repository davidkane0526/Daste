# Daste Native Alpha 185 — compatibility increment

## 2026-12-12 native candidate update

The advanced capture page now shows the continuous Windows clipboard listener while capture is enabled. Overwrite edits can retain their previous description. The 0–5000 ms delay applies to explicit buffer and group copies after observing a new clipboard generation. It does not delay normal clipboard history. Optional single-card drag out writes a local text, RTF, PNG or BMP copy to `%LOCALAPPDATA%\DasteNative\Exports`. These copies can remain even if a drop is cancelled. File lists are excluded. Clip properties list saved formats for incomplete captures when the archive has format names.

Daste is distributed under GPL version 3. See LICENSE.txt. The project originated with [Ditto](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983) by the Ditto authors and contributors. This modified Windows candidate uses a standalone native backend. The historical notes below describe the original Alpha 185 baseline.

For the corresponding Daste source and build scripts, use the full revision from source-commit.txt at [Daste on GitHub](https://github.com/davidkane0526/Daste). The source URL is `https://github.com/davidkane0526/Daste/tree/<revision>`. Keep the license and notices with redistributed copies. Check third-party runtime redistribution terms separately.

Baseline: verified Alpha 180 and pinned Ditto a80fd3536bc407cac8cce43b5682022282ace983. This is an independent Windows x64 candidate with the existing private Desktop Acrylic SDK.

181 — local application glob rules (ASCII executable basenames, * and ?), independent of the exact-name network permissions; native direct clipboard fallback enumerates known byte-backed and registered formats with privacy/virtual-handle exclusions; real delayed-rendering test. Manual saves bind the request to a specific clipboard generation rather than accidentally saving a later copy. Rapid clipboard replacement before Windows supplies a readable snapshot is still unrecoverable; real Office and browser testing remains necessary.

182 — eleven actual upstream-vs-native byte comparisons: CF_UNICODETEXT, CF_TEXT, CF_OEMTEXT, CF_LOCALE, RTF, HTML, CF_HDROP, CF_DIB, PNG, CF_SYLK and registered custom data; native actual round-trip remains required. ANSI virtual descriptor validation accepts non-ASCII bytes. Typed GDI/virtual-file tests remain native-only because upstream does not persist every handle-backed representation equivalently. No claim of complete format parity.

183 — bounded CF_HTML fragment composition with recalculated byte offsets, simple ANSI RTF with a restricted set of formatting controls and isolated groups, Windows ANSI plain-text conversion using saved locale/codepage when available. Common Unicode and file-drop composition remains. RichTextAggregator.cpp and HTMLFormatAggregator.cpp are the reference; complex RTF font/color/style/list tables, mixed-encoding file drop, general clipboard restore, image aggregation and paste delays are still incomplete. Explicit unsupported responses remain.

184 — read-only native backup recovery merges history records and named data transactionally, remaps parents and IDs, preserves existing history, denies repeated physical source imports, never adopts old trust, identity, settings or receipt ledgers; source icon cache can be recovered. This is recovery-by-merge, not full database replacement. Ditto CRC normalization and complete retention equivalence remain open.

185 — five persistent local copy buffers, separate slot hotkeys store the current clipboard (not Ctrl+C or Cut injection) and paste the stored history record. Explicit deletion clears the slot; retention protects buffered records. Copy-and-save from selection, Cut, restoration of previous clipboard after buffer paste, old scripting engine and remaining advanced settings are not ported. This is not complete Ditto buffer parity.

CI requires portable/native tests, installed Acrylic controller, verified previous-version upgrade, and the actual upstream comparison before publication. No formal release claimed until all jobs pass. No new branch or workflow; no Rust rewrite. Preserve existing user database on upgrades; portable package remains available.
