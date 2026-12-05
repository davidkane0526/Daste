# Alpha 72 — smooth modal controls

- Live glass buttons and slider geometry use cached CompositionShapeVisuals beneath native controls, with opaque inset hit targets preserving native clicks and keyboard behavior. Shapes blend directly with the actual material rather than the color key. Solid dialogs use antialiased GDI+ paths; accessibility fallback remains native.
- Increase shared glass popup radius from 14 to 16 DIP without adding another boundary. Close glyph uses antialiased round-cap strokes. No change to clipboard storage or material parameters.
- Verify that all four real control HWNDs enter the GPU rendering path in the Windows desktop fixture. Existing corner pixel, interaction and readability tests remain. Actual slider/button edge pixels and visual quality still require display acceptance.
