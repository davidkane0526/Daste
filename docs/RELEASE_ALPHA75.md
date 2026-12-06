# Alpha 75 — integrated preview/editor surface

- Native preview editor now uses its own owned color-key text surface like the search editor, avoiding GDI pixels blending against the panel's redirected alpha. Both read-only and edit mode show the existing panel material through blank text background. RichEdit document default background follows the key instead of hard-coded white; explicit source rich-text formatting remains. High contrast and failed layered composition use a solid accessible fallback.
- Hide standard scrollbars; wheel and native navigation scroll the text. Forward clicks on transparent whitespace to the real editor for native capture and partial selection. Synchronize host geometry and visibility with the panel. Keep existing saving and selection logic.
- Updated Windows fixture resolves the actual editor handle and verifies transparent surface remains active in edit mode. Real screenshot quality and physical pointer dragging still require acceptance.
