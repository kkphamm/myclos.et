# Fabric presets and solver checks

- Scope this branch to cloth materials, the clangd cache and the tether debug setting.
- HW4 structural and shear edges are assembled by the spring lambda in
  `pattern.cpp`; `draftPanels`, `draftTrousers` and `extendBand` supply braces.
- Use the existing two-apart bending braces and give them material-specific
  forces and a stable position correction. Preserve special garment cuts.
- Put HW4 ks, density, damping, strain and friction presets on catalog `Item`s.
  Imported tees get cotton jersey. A process-start override compares one pattern.
- Keep the fixed substeps and damped Verlet in `cloth.cpp`'s `Simulation::step`.
  Evaluate Lecture 25 strain normalization and spring-axis damping against fit.
- Adapt the existing five Provot-style constraint passes for the material caps.
  Tune bending and stretch together before adding any projection passes.
- Body contact uses `projectCloth`, edge and triangle samples, and the step's
  velocity correction. Preserve these unless the fit guard calls for a fix.
- HW4 self-collision maps to the spatial hash in `Simulation::selfContact`.
- Run all five tests and compare full fit checks and detail 1/2 benchmarks.
- Keep the mesh default at detail 2. Record scope, numbers, exact capture
  commands and the demo procedure in the draft PR description.
- Leave UI, assets, reports and evidence to the teammates who own them.
