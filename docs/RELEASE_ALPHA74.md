# Alpha 74 — selectable previews and refined pinned stack

- Visible native read-only text/RichEdit supports partial selection and copy. F2 enables editing, Ctrl+S saves as a separate record; overwrite requires confirmation, supported formats and matching CRC. Database mutations use a transaction. Unknown, truncated, image and file payloads are not overwritten. Safe RTF streams retain formatting; HTML-only edits save plain text as new. Native editor uses a solid theme background rather than simulated transparent text. Unsaved editing prevents focus-dismiss; Escape requests discard confirmation.
- Refine pin depth scale, reduce skew and rear-card body clutter; existing hit-test and fixed viewport remain. The classic tile layout is unchanged.
- UI fixture checks visible native previews, partial selection, new edited clip and original coexistence. Overwrite and real visual acceptance still need verification.
