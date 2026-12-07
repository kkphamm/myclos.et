# Garment fabric references

The catalog profiles use relative solver settings for lengthwise stretch, crosswise stretch, shear, bend, mass, damping, and friction. The heavy cotton crew neck uses a straighter draft below the published chest measurement. Longer bend braces resist broad folds across its yoke and body. The catalog still determines each garment's cut and size.

Wang, Ramamoorthi, and O'Brien's measurements describe the elasticity of ten fabrics in different directions. Their gray cotton-poly interlock weighed 187 g/m². The 11 oz black denim weighed 324 g/m², and its fitted low-curvature bending coefficient was higher along all three measured directions. Those samples anchor the relative ordering of the smooth cotton blend, heavy woven denim, and softer knits. Directional stretch and shear follow the researchers' approach. The current spring solver uses tuned proxies because its spring constants and relative mass have different meanings from the paper's fitted shell coefficients. No exact retail swatches were measured. [Paper, demonstration, textures, and raw data](https://jamesobrien.com/papers/Wang-DDE-2011-08/index.html) · [Measured material parameters](https://graphics.berkeley.edu/papers/Wang-DDE-2011-08/material_parameters.pdf)

The shader uses projected rest coordinates to keep the yarn detail on the cloth. It filters the pattern by projected pixel size. The denim profiles add dye variation and seam wear in those same coordinates, with a stronger wash on the woven jorts. Roughness controls the key light highlight and fiber sheen controls the grazing reflection. The shader uses real-time approximations of the appearance effects described in the rendering references. [Ply-based woven fabric appearance](https://projects.shuangz.com/practical_cloth-sa20/) · [Fiber sheen](https://tizianzeltner.com/projects/Zeltner2022Practical/sheen.pdf)

## Catalog assignments

Product pages describe the fabric and finish where available. Some archived listings have incomplete descriptions. In those cases the profile uses the product name and images in the [measurement catalog](CATALOG.md).

| Garment | Profile | Reference used |
| --- | --- | --- |
| Random Ribbed Tank Top | Rib knit | Visible vertical ribs and a fitted cut. [427391](https://image.uniqlo.com/UQ/ST3/WesternCommon/imagesgoods/427391/item/goods_01_427391_3x4.jpg) |
| AIRism Seamless Tank Top | Smooth knit | Fine, smooth stretch knit proxy. [433735](https://www.uniqlo.com/us/en/products/E433735-000/00?colorDisplayCode=68) |
| Ultra Stretch Narrow Skirt | Stretch woven | Cotton blend with spandex, a smooth surface, and a walking slit. The weave is a proxy. [474947](https://www.uniqlo.com/us/en/products/E474947-000/00?colorDisplayCode=09) |
| Mermaid Long Skirt | Crisp woven | Lightweight cotton-poly shell with a crisp feel and a flared hem. The profile approximates the lined garment as a single layer. [445974](https://www.uniqlo.com/us/en/products/E445974-000/00?colorDisplayCode=09) |
| AIRism Cotton Tank Top | AIRism cotton | Smooth cotton-facing knit. [434168](https://www.uniqlo.com/us/en/products/E434168-000/00?colorDisplayCode=09) |
| DRY-EX Tank Top | Performance knit | Lightweight quick-dry knit proxy. [437410](https://www.uniqlo.com/us/en/products/E437410-000/00) |
| DRY-EX Crew Neck T-Shirt | Performance knit | Lightweight jersey face, with ventilation zones approximated by one fabric. [433399](https://www.uniqlo.com/us/en/products/E433399-000/00?colorDisplayCode=76) |
| U AIRism Cotton Oversized Crew Neck T-Shirt, men's | AIRism cotton | Smooth cotton-poly blend on a relaxed, dropped-shoulder cut. [441601](https://www.uniqlo.com/us/en/products/E441601-000/00?colorDisplayCode=19) |
| Smart Ankle Pants | Stretch woven | Two-way stretch cotton twill with a pressed crease. [452112](https://www.uniqlo.com/us/en/products/E452112-000/00?colorDisplayCode=32&sizeDisplayCode=004) |
| Wide Tapered Pants | Crisp woven | Lightweight cotton-nylon blend with a crisp finish. [471934](https://www.uniqlo.com/us/en/products/E471934-000/00?colorDisplayCode=09) |
| Cargo Jogger Pants | Cotton twill | Stretch cotton dobby with a fine plain-weave approximation for the surface. [462318](https://www.uniqlo.com/uk/en/products/E462318-000/00) |
| ONE PIECE UT Graphic T-Shirt | Cotton jersey | Standard cotton jersey proxy with the existing chest print. [488247](https://www.uniqlo.com/us/en/products/E488247-000/00?colorDisplayCode=00) |
| U AIRism Cotton Oversized Crew Neck T-Shirt, women's | AIRism cotton | Smooth cotton-blend knit on an oversized cut. [433635](https://www.uniqlo.com/us/en/products/E433635-000/00?colorDisplayCode=00) |
| AIRism Micro Mesh Tank Top | Micro mesh | Fine mesh suggested by the product name and the AIRism garment range. [434431](https://www.uniqlo.com/us/en/products/E434431-000/00?colorDisplayCode=00) · [AIRism fabric close-ups](https://image.uniqlo.com/UQ/ST3/us/imagesother/home/2020SSCatalog.pdf#page=12) |
| U Crew Neck Short-Sleeve T-Shirt, women's | Heavy jersey | Structured U-series cotton jersey proxy. [435193](https://www.uniqlo.com/us/en/products/E435193-001/00?colorDisplayCode=21) |
| Easy Wide Pants | Stretch woven | Smooth two-way stretch fabric in 67% polyester, 29% rayon, and 4% spandex. [470923](https://www.uniqlo.com/us/en/products/E470923-000/00?colorDisplayCode=04&sizeDisplayCode=002) |
| Linen Blend Relaxed Straight Pants | Linen blend | Rayon-linen-poly blend with a fluid drape and irregular yarn detail. [436604](https://www.uniqlo.com/us/en/products/E436604-000/00?colorDisplayCode=54) |
| Denim Jersey Shorts | Denim jersey | 96% cotton and 4% spandex, with dark indigo, fine grain, and lightly worn seams. [435870](https://www.uniqlo.com/us/en/products/E435870-000/00?colorDisplayCode=68) |
| SUPIMA Cotton T-Shirt | Fine jersey | Smooth cotton jersey with a fine knit scale. [455365](https://www.uniqlo.com/us/en/products/E455365-001/00?colorDisplayCode=31) |
| Dry Color Crew Neck Short-Sleeve T-Shirt | Fine jersey | Cotton-facing quick-dry blend with fine jersey as the closest profile. [461557](https://www.uniqlo.com/it/en/products/E461557-000/00) |
| U Crew Neck Short-Sleeve T-Shirt, men's | Heavy jersey | Thick-yarn heavyweight cotton jersey and a structured silhouette. [422992](https://www.uniqlo.com/us/en/products/E422992-000/02?colorDisplayCode=39) |
| Jorts, 13-inch | Denim | Woven cotton denim with low stretch, a lighter wash, and visible hem stitching. [484209](https://www.uniqlo.com/us/en/products/E484209-000/00?colorDisplayCode=63) |
| Chino Shorts, 8.5-inch | Cotton twill | Mid-weight cotton woven with a structured leg. [482944](https://www.uniqlo.com/us/en/products/E482944-000/00) |
| Linen Blend Shorts, 9.5-inch | Linen twill | Cotton-linen twill with irregular yarn detail and more body than the rayon-linen pants. [482958](https://www.uniqlo.com/us/en/products/E482958-000/00?colorDisplayCode=30) |

## Reproduce the comparison

Build the Release app and run the fabric report. It captures ten size-M garments on their Classic fitting forms, with fixed lighting and cameras. It writes front, side, detail, and wind frames at steps 20 and 120. The CSV measures displacement against a calm simulation advanced from the same settled state. The wind strength and direction match the existing layered-outfit test.

```sh
app=build/mycloset.app/Contents/MacOS/mycloset
mkdir -p build/fabric-comparison/after
"$app" --fabric-report build/fabric-comparison/after/fabric > build/fabric-comparison/after/fabric.csv

for profile in HeavyJersey PerformanceKnit Silky; do
  dir="build/fabric-comparison/controlled/$profile"
  mkdir -p "$dir"
  MYCLOSET_FABRIC_OVERRIDE="$profile" "$app" --fabric-report "$dir" 422992 > "$dir/metrics.csv"
done
```

The override uses one blue U Crew Neck pattern and keeps the size, avatar, rest positions, and cameras fixed. Only the simulation and shading profile changes.

To reproduce the before captures, extract commit `dfcb3d6` into a fresh directory. Copy the current `src/main.cpp`, `src/viewer/capture.cpp`, and `src/viewer/capture.hpp` into that directory to add the report command. Build that checkout in Release with mesh detail 2. Run the same report command with its executable and an empty output directory.

### Controlled tee result

The report produced the following results for the blue size-M crew neck on the masculine Classic form. Wind displacement is averaged over vertices and simulated time. These values describe simulated material response to a common load.

| Override | Steps to settle | RMS displacement | Peak displacement |
| --- | ---: | ---: | ---: |
| Heavy jersey | 106 | 23.2 mm | 72.4 mm |
| Performance knit | 165 | 33.7 mm | 141.1 mm |
| Satin control | 162 | 43.6 mm | 181.8 mm |
