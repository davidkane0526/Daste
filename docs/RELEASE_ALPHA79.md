# Alpha 79 — performance instrumentation and cache reuse

- Cache bounded on-screen plain card summaries by exact text and layout dimensions (64 entries, at most 1024 UTF-16 code units each); unchanged drawing color/position and clipping. Clear on page/typography/device invalidation. Rich code highlighting remains unchanged.
- Read board metadata once per combined pinned/ordinary snapshot, reserve combined view row capacity; preserve query result semantics and existing per-request read-only connection lifecycle.
- Record cold panel creation / warm hidden panel reuse to first successful visible present, worker page/detail elapsed time (including DB open and view conversion), paint timing, bounded bitmap payload and GDI/USER object counts. These are instrumentation, not display scan-out, end-to-end hotkey input latency, actual GPU VRAM or total process memory. No claim of speedup before measurements.
- Full existing release gates plus real repeated summary-cache hits, bounded cache sizes and warm/cold first-present markers. GPU/CPU profiling on real hardware and remaining editor recovery/IME/visual acceptance stay tracked.
