# Fitting models

Both figures come from Dan Ulrich's realistic female and male bodies in Blender Studio's [Human Base Meshes v1.4.1 bundle](https://download.blender.org/demo/asset-bundles/human-base-meshes/), released under CC0. The exporter subdivides and simplifies each source mesh. The feminine figure has a small forearm shortening that keeps the pose and hand shape. The eyes are included for rendering. The body skin supplies the cloth collision field, shoulder contacts, and measurement sections.

Height adjusts vertical proportions while preserving the width and depth of the figure. The crown and eyes translate with height so the face keeps its proportions. Chest, waist, and hip edits blend across adjacent sections using a continuous curve through the requested measurements. Shoulder width moves the arms laterally as a unit and blends across the collar. The hands retain their source shape when torso or shoulder dimensions change.

Classic, Compact, and Tall keep their existing measurements. Chest, waist, and hip tapes exclude the arms. Switching models preserves manually edited measurements. The [measurement test](../tests/form_measurements.cpp) checks the six presets and edited bodies, including preservation of the authored hand geometry.

To regenerate the bundled meshes, extract the Blender Studio archive and pass its `.blend` file to the exporter. The archive's SHA-256 is `811f43accbb31a88266d932f8f5563b2d13586fca0ba2693aad1f5fe582b3515`.

```sh
uv run --python 3.13 --with 'bpy==5.3.0' --with 'numpy==2.5.5' --with 'scipy==1.18.1' --with 'fast-simplification==0.2.0' python tools/pack_studio_display.py /path/to/human_base_meshes_bundle.blend
```
