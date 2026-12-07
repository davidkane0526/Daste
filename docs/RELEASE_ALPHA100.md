# Daste Beta 4 preview — Alpha 100 (Windows x64)

Native update version 100. Experimental prerelease for user acceptance, not stable V1.0. Includes Alpha 89–99 development since version 88. Source, actual build, tests, setup/install and update-package checks must all pass before publication. No prior tag is replaced.

## HDR and material
- Settings → Display and HDR reports the panel's active monitor, advanced color state, output color space, bit depth and SDR reference white.
- Experimental HDR is off by default and session-only. Choose Alpha Transparency (mode 7) or Persistent live Acrylic (mode 8), then enable the experiment. Confirm the actual FP16 scRGB state rather than just the request. Requires known active HDR10 topology, advanced color enabled, ≥10-bit output and valid white level 80–800 nit. Missing/unsupported/failed capability uses SDR. No change to Windows display settings.
- Existing premultiplied BGRA8 UI is converted on GPU to linear scRGB FP16; RGB alone scales to the Windows reference white. This is calibrated SDR UI in an HDR composition target, not HDR photo/video decoding or a claim of wider UI gamut. Mode 8 background remains OS compositor-managed; system materials, optical Liquid Glass, popups and native edit surfaces remain SDR.
- Monitor/white-level changes re-evaluate the output. Failed FP16 generation remains blocked until a capability change or explicit off/on. Same live background companion is synchronized across activation changes. Physical visual/focus compatibility is not established by CI.

## Secure sync foundation
- Local text model, device identity/draft preparation, strict authenticated TLS loopback, offline independent fixture databases, receipts/replay/recovery and conflict foundations. No live production sync service, network listener or automatic clipboard transfer. Do not assume two-device synchronization is available.
- Existing local history, original Ditto migration backup and explicit AI request controls remain. Do not delete the original database when evaluating.

## Manual acceptance (NOT RUN)
1. Back up existing Daste data; install or extract to a separate test location if desired. Verify version 100 and open/close/hotkey/paste. Check original database and existing protected clips.
2. On an HDR-capable Windows display, enable Windows HDR manually. Compare SDR default with experimental FP16 for both supported materials, at several Windows SDR content brightness settings. Check white/gray/skin tones and image previews, text legibility, AA corners, no opaque rectangles or clipped pixels.
3. Move the visible panel between SDR and HDR displays of different DPI, unplug/reconnect external display, toggle Windows HDR and SDR content brightness. Verify actual renderer state, sane palette and successful fallback; no frozen/black window, stale material or data loss.
4. Use multiple ordinary applications and switch focus repeatedly with persistent material. Confirm the background still updates when the panel is visible but inactive; test popups, IME, preview selection/editing and keyboard interaction. Verify no material recreation on ordinary focus changes.
5. Test sleep/resume, display reconnect, GPU driver reset only in a controlled test environment; confirm application responsiveness and local history. Do not infer GPU-reset or physical HDR success from simulated state tests.
6. Verify portable and installed update from the previous release with a backed-up test profile; verify SHA256SUMS and native version, rollback if required. Test both online and offline installers. CI covers installer smoke and update-package verification, not every real upgrade environment.

Please report GPU, Windows build, monitor model/HDR setting, selected material, exact action, expected/observed state and screenshot (avoid private clipboard text). Physical HDR, mixed-display, focus stability and visual review remain open until tested.
