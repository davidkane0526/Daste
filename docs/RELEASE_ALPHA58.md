# Alpha 58 — selectable pinned style and refined depth motion

Layout now offers a persistent Pinned card style switch: Classic tiles or Depth stack (default). Switching is live, retains selected clip IDs and ordinary history, and does not change the database. Reset layout restores Depth stack. Classic uses original full-width non-overlapping geometry and normal quick actions. Both modes retain the visible-pin safety limit and overflow menu.

Depth motion uses an analytic critically damped spring with continuous position and velocity across interruption, a bounded settling interval of 440 ms, stable depth crossover, softer contact shadows and subtle edge definition. Rendering remains 2.5D, with no added runtime dependency. Reduced motion and the existing material policy are preserved.

Unit tests cover both geometries and interrupted motion. Windows interaction tests switch styles through the real layout UI, verify geometry and settings persistence across restart, and restore depth mode. Visual inspection and actual frame timing still require acceptance.
