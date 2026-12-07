# Cloth fit and rendering handoff

## Current state

The shared garment renderer now weights cloth normals by the angles of their triangles. This reduces the lighting discontinuity between differently sized triangles. The shadow pass also offsets steep cloth triangles to reduce self-shadow speckling. The latest pattern work rounds the tee undersleeve, most tank armholes, and the trouser seat and pressed crease.

The walking demo and closet changes from upstream are included. The Random Ribbed Tank remains in the simulation catalog and the fabric report under product ID `427391`, but upstream hides it in the closet and opens with the AIRism Cotton Tank.

Two changes in `a50dc72` are still experimental. The tee collar now uses even angular spacing, which preserves the drafted ellipse. The tank armhole guide fades in near the bust ring. The collar comparison showed mixed results. The tank guide change produced an identical drape and wind report on the size-M ribbed tank. Neither change resolved the issues below.

## Remaining issues

### Crease from the crew neck into the shoulder (resolved)

Resolved: keeps the even-angle collar sampling, gives the shoulder bridge more depth at the neckline and uses fewer bridge rows. This removes the measured self-overlaps on 455365 and 422992 and the dark notch at the collar-shoulder join.


The beige SUPIMA tee, product `455365`, shows a sharp crease and small dark marks where the collar joins the shoulder at an oblique camera angle. Similar marks are visible on other tees. Earlier shadow tests removed speckling but left the underlying shape. The collar resampling experiment made some views smoother and made the line more visible in another view.

Start with the collar draft and shoulder bridge in [pattern.cpp](src/simulation/pattern.cpp) and the shoulder anchors in [cloth.cpp](src/simulation/cloth.cpp). Compare the first collar segment and the adjacent bridge triangles at rest and after settling. Check the exact triangle intersections before treating a dark patch as a lighting error. Keep the existing sleeve curve and arm lift behavior as controls.

### Ribbed tank fold below the bust

On the feminine Classic form in size M, the fabric doubles back just above the bust measurement ring. With mesh detail 2, the front-center vertices rise through row 37, then drop about 5 mm across the next two rows before rising again. At that point the rest pattern is deepening rapidly into the guided upper panel. The hard guide taper experiment left the result unchanged. A previous stronger change near the strap made the fold worse or prevented settling, so the ribbed cut kept its original strap geometry.

Inspect the transition around `measureRow` in [pattern.cpp](src/simulation/pattern.cpp). Compare the vertical tape and front-panel depth before and after settling. Keep circumference at the measured bust row and the published back length as controls. Check front and side renders, body intersections, and wind together. The ribbed texture makes the fold more visible.

## Reproduce

Build the macOS Release app at the default mesh detail of 2. Use the fabric report to reproduce the ribbed tank even though it is hidden in the closet.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
app=build/mycloset.app/Contents/MacOS/mycloset
"$app" --fabric-report build/handoff-ribbed 427391
"$app" --fabric-report build/handoff-crew 422992
ctest --test-dir build --output-on-failure -R 'garment_(body_(surface|edits)|walk)'
```

For the exact beige tee, select SUPIMA Cotton T-Shirt in the fitting room, choose size M on the masculine Classic form, zoom in, and orbit around the shoulder. To reproduce that view in an automated capture, add `455365` to the local sample list in [capture.cpp](src/viewer/capture.cpp) and render a close-up at a yaw around 0.8 radians.

Before the upstream integration, the static body-surface and walking checks passed on the general mesh changes. The body-edit failure reproduced on the unchanged checkout with the same sampled collision rows and the same collision when lowering the U Crew Neck tee's arms. The comparison captures and diagnostic outputs are local under `build/mesh-fairing` and `build/crease-fix`. The fabric report writes new copies into the directory you give it.
