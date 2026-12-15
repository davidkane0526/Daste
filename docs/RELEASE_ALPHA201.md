# Daste Alpha 201 — smoother native motion

Windows x64 prerelease, based on Alpha 200.

- Panel animations share one native frame clock paced by the display's composition rate, including high refresh rates. Nothing is rendered or scheduled while the panel is idle or hidden.
- Card hover glow cross-fades between cards instead of jumping.
- Favorite, pin and move-to-board refresh in place: cards slide to their new positions and newly shown cards fade in. The favorite star responds immediately and reverts if the change fails.
- The search field outline grows on focus while the text box stays in place, keeping IME composition and candidate windows unaffected.
- Image previews grow from the card's image into the preview area; native HDR output resumes when the motion settles.
- The styled context menu fades its contents in briefly on the Acrylic material path.
- Window show/hide keeps the previous curves and window-level travel, now frame-paced.
- Turning off animations in Daste, disabling Windows animation effects or using high contrast makes all of these instant.
- Includes Alpha 200 flat Favorites layout.

Real-device visual review on high-refresh, HDR and Acrylic displays has not been performed yet. The automatic update channel is promoted separately after release assets are published.
