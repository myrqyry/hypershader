# Coral Knot Editorial

Four native single-pass OBS effects ported from the Three.js TorusKnot and
CSS `shape-outside` editorial experiment: two generative knot/wheel sources
and two signal-driven contour-repulsion and specular-relief video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Coral Knot & Exclusion Field | `source.knot_coral_exclusion.effect` | Sphere-traced (2,3) torus knot SDF with GGX coral enamel and ray-miss shape-outside text deflection |
| Source | Dharmachakra Scroll-Gear Wheel | `source.knot_dharmachakra_wheel.effect` | 8-fold polar SDF wheel with counter-rotating 1:3 gear ring and spring-damped contour echoes |
| Filter | Editorial Contour Repulsion | `filter.knot_contour_repulsion.effect` | Sobel silhouette extraction wrapping deflected white text ribbons over aquamarine with coral duotone |
| Filter | Glossy Coral Specular Relief | `filter.knot_coral_relief.effect` | 3x3 Scharr normal reconstruction with GGX coral enamel specular highlights and moccasin rims |
