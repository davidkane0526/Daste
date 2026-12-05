# Alpha 65 — inline numeric values

Polishes the five persistent-glass values and the three native Acrylic values. Unfocused numeric edits draw only right-aligned text over the existing background, with aligned muted units. Default focus stays on Apply, avoiding the initial blue selected edit. Focused editing uses the native edit/caret/selection and a small readable surface; tab navigation and accessibility remain native. Live preview clamps values without rewriting active input on every keypress; leaving the field normalizes the value. High contrast retains ordinary native controls.

Tests require real pixel response inside the idle numeric field, visible numeric text, initial non-edit focus, actual keyboard Tab navigation, live updates and existing save/reload regressions. No changes to the material engine, other dialogs or database. Native selection highlight may still be shown when the user deliberately selects text during editing; visual acceptance remains required.
