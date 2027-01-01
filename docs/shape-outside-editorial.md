# Shape-Outside Editorial

Four native single-pass OBS effects ported from the Three.js `TorusKnotGeometry`
+ CSS `shape-outside` + `dharmachakra` SVG editorial study: two procedural
sources and two signal-driven live video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Coral Knot & Exclusion Field | `source.so_coral_knot.effect` | Sphere-traced (2,3) torus knot SDF with GGX specular and ray-miss shape-outside text-ribbon deflection |
| Source | Dharmachakra Gear Interference | `source.knot_dharmachakra_wheel.effect` | 8-fold polar SDF wheel with spring-damped impulse rotation, 1:3 outer gear and snapshot contour echoes |
| Filter | Editorial Contour Repulsion | `filter.knot_contour_repulsion.effect` | Sobel silhouette extraction wrapping deflected white editorial ribbons around the subject in aquamarine/coral duotone |
| Filter | Glossy Coral Specular Relief | `filter.knot_coral_relief.effect` | 3x3 Scharr normal reconstruction with GGX microfacet specular shading in coral enamel and aquamarine glaze |
