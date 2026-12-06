# Alpha 76 — initial performance baseline and render reuse
- Cache up to 128 DirectWrite card title/metadata layouts. Invalidate with page/resource/typography changes. No clipboard body or disk cache.
- Avoid synchronous full preview redraws on unchanged geometry or move-only updates. Native selection/editing and material remain.
- Add actual WM_PAINT elapsed microsecond diagnostics and layout cache counters; real Windows fixture requests a repaint and verifies cache reuse and capacity.
- Track next-phase roadmap in docs/NEXT_PHASE.md. No claimed latency or FPS improvement until measured. Native HDR and cross-platform work are later stages.
