# Beta 4 HDR rendering implementation
## Alpha 96 — read-only display diagnostics
Alpha 95 CI passed (47758876651). Alpha 96 adds Windows active-path mapping to the panel HMONITOR via GDI source, advanced color state, SDR reference white via DisplayConfigGetDeviceInfo, and DXGI Output6 current color space / bit depth. Advanced Color is not identical to HDR; report PQ separately. Cloned/ambiguous topology and missing data remain unknown; no guessing, no display setting mutation. Refresh on entering diagnostics, manual refresh, monitor move and display/settings notifications while page active. No per-frame enumeration or periodic polling. Native Chinese/English settings page reports that current Daste composition remains SDR BGRA8. C++17-compatible portable policy and real Windows read-only API smoke fixture plus native UI navigation fixture. Headless CI cannot prove HDR monitor output; physical tests remain mandatory.
## Planned increments
- 97: opt-in FP16 scRGB composition target, color-space negotiation and safe rollback; preserve premultiplied alpha and current material.
- 98: linearized palette, bitmap and gradient handling, actual SDR reference white compensation without alpha scaling.
- 99: display changes, device-loss/fallback, mixed SDR/HDR and persistent glass compatibility.
- 100: real hardware acceptance and package/release gates. No native HDR claims before confirmed output.
References:
- https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range
- https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-displayconfig_sdr_white_level
- https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-querydisplayconfig

### Alpha 96 UI regression investigation
Run 47761653076: native tests and Windows builds passed, existing live numeric popup visual test failed at adjacent material change before reaching HDR settings coverage. First recorded reference 0xEFCD66 and margin 0xB868F0 are inconsistent with the newly requested uniform red fixture, suggesting stale compositor sampling; not proof of a renderer defect or confirmed cause. The fixture now verifies actual source color, requires all original change/neighbor thresholds on every transition (including the first), requires three consecutive coherent observations, and logs old/new values. No production renderer changes, no forced app repaint or skipped acceptance. Rerun pending.
