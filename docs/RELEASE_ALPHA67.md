# Alpha 67 — live glass geometry synchronization

- Prepare the companion at final physical size before the first panel show.
- Track committed HWND position changes independently of repaint and keep the companion directly beneath its foreground, including movement during the slide animation and the final settle.
- Resize the effect geometry before moving the companion, cache unchanged layout dimensions, preserve the existing compositor generation and click-through behavior.
- Windows regression exercises four move-only positions without pointer movement, waits or explicit repaint and compares all four window bounds. Existing pixel, focus, modal and native interaction tests remain mandatory. First-frame compositor pixels still require real desktop visual acceptance.
