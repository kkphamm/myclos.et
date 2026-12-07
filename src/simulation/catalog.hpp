#pragma once
#include "closet.hpp"

namespace closet {

enum class Cut { Tank, Tee, OversizedTee, Skirt, Trousers, WideTrousers, Joggers };
enum class Fabric { CottonJersey, RibKnit, PolyBlendAiry, Denim, StretchWoven, Silky, CottonPolyKnit, CrispWoven };

struct FabricPreset {
    float ksStretch, ksShear, ksBend; // HW4 bending stiffness is a fraction of structural ks.
    float density, damping, strainLimit, friction;
    float sheen;
};

// Hand-tuned HW4 parameters with relative stretch/bend ordering informed by Wang et al. (2011).
// Damping and friction are fractions at the 120 Hz reference step, and density is relative to jersey.
inline constexpr FabricPreset fabricPresets[] = {
    {.88f,.76f,.20f,1.00f,.39f,.080f,.50f,.24f}, // CottonJersey
    {.74f,.70f,.10f, .96f,.39f,.100f,.51f,.23f}, // RibKnit
    {.72f,.68f,.065f, .82f,.37f,.100f,.47f,.24f}, // PolyBlendAiry
    {1.06f,.94f,.32f,1.26f,.41f,.025f,.54f,.05f}, // Denim
    {.95f,.84f,.18f,1.10f,.40f,.050f,.51f,.22f}, // StretchWoven
    {.56f,.47f,.014f, .56f,.30f,.065f,.44f,.95f}, // Silky
    {.80f,.72f,.13f, .91f,.38f,.090f,.48f,.24f}, // CottonPolyKnit: AIRism Cotton, Dry Color (cotton/poly jersey)
    {1.00f,.90f,.26f,1.05f,.40f,.030f,.52f,.12f}, // CrispWoven: cotton-poly/nylon/linen wovens without stretch
};

constexpr const FabricPreset& fabricPreset(Fabric fabric) {
    return fabricPresets[static_cast<std::size_t>(fabric)];
}

struct GarmentSize {
    float lengthCm, chestFlatCm, waistCircCm, hipCircCm, slitLengthCm;
    float shoulderCm{}, sleeveFromBackCm{}, inseamCm{}, thighFlatCm{}, hemFlatCm{};
};

struct Item {
    const char* name;
    const char* colorName;
    Cut cut;
    bool flaredHem;
    Vec3 color;
    const char* productId;
    const char* url;
    std::array<GarmentSize,3> sizes; // S, M, L
    bool mens=false;
    bool lengthFromCenterBack=false;
    Fabric fabric=Fabric::CottonJersey;
    constexpr bool tee() const { return cut==Cut::Tee || cut==Cut::OversizedTee; }
    constexpr bool pants() const { return cut==Cut::Trousers || cut==Cut::WideTrousers || cut==Cut::Joggers; }
    constexpr float supportFraction() const {
        if(cut==Cut::WideTrousers || cut==Cut::Skirt) return .610f;
        if(cut==Cut::Trousers) return .595f;
        return cut==Cut::Joggers?.586f:.83f;
    }
    constexpr bool bottom() const { return cut==Cut::Skirt || pants(); }
    constexpr bool elasticWaist() const { return cut==Cut::Skirt || cut==Cut::Joggers; }
};

// US finished-product charts are in inches. Zero indicates an unpublished dimension.
constexpr GarmentSize chartInches(float length, float chest, float waist=0, float hips=0, float slit=0) {
    return {2.54f*length,2.54f*chest,2.54f*waist,2.54f*hips,2.54f*slit};
}

constexpr GarmentSize teeInches(float length,float shoulder,float chest,float sleeveFromBack) {
    auto size=chartInches(length,chest);
    size.shoulderCm=shoulder*2.54f;
    size.sleeveFromBackCm=sleeveFromBack*2.54f;
    return size;
}
constexpr GarmentSize teeCm(float length,float shoulder,float chest,float sleeveFromBack) {
    return {length,chest,0,0,0,shoulder,sleeveFromBack};
}
constexpr GarmentSize pantsCm(float waist,float hips,float thigh,float hem,float inseam) {
    return {0,0,waist,hips,0,0,0,inseam,thigh,hem};
}
constexpr GarmentSize pantsInches(float waist,float hips,float thigh,float hem,float inseam) {
    return pantsCm(waist*2.54f,hips*2.54f,thigh*2.54f,hem*2.54f,inseam*2.54f);
}

// Presets come from each listing's UNIQLO composition, grouped broadly:
// 100% cotton knit -> CottonJersey; cotton/spandex rib -> RibKnit; cotton/poly knit -> CottonPolyKnit;
// poly or nylon performance knit -> PolyBlendAiry; cotton-rich woven with spandex/rayon -> StretchWoven;
// cotton blends woven without stretch -> CrispWoven; 100% cotton twill -> Denim; rayon-rich -> Silky.
inline constexpr std::array<Item,24> builtInItems = {{
    {"Random Ribbed Tank Top", "Off White", Cut::Tank, false, {237/255.f,229/255.f,217/255.f},
     "427391", "https://www.uniqlo.com/us/en/products/E427391-000/00?colorDisplayCode=01&sizeDisplayCode=003",
     {chartInches(22.75f,14.25f), chartInches(23.5f,15.5f), chartInches(24.25f,16.75f)}, false, false, Fabric::RibKnit},
    {"AIRism Seamless Tank Top", "Blue", Cut::Tank, false, {81/255.f,87/255.f,110/255.f},
     "433735", "https://www.uniqlo.com/us/en/products/E433735-000/00?colorDisplayCode=68",
     {chartInches(28.5f,17.25f), chartInches(29.25f,18.5f), chartInches(30,19.75f)}, false, false, Fabric::PolyBlendAiry},
    {"Ultra Stretch Narrow Skirt", "Black", Cut::Skirt, false, {38/255.f,38/255.f,40/255.f},
     "474947", "https://www.uniqlo.com/us/en/products/E474947-000/00?colorDisplayCode=09&sizeDisplayCode=003",
     {chartInches(33.5f,0,28.5f,37.5f,13.5f), chartInches(33.5f,0,30,39,13.5f), chartInches(34.25f,0,32.5f,41.25f,13.5f)}, false, false, Fabric::StretchWoven},
    {"Mermaid Long Skirt", "Green", Cut::Skirt, true, {56/255.f,98/255.f,79/255.f},
     "445974", "https://www.uniqlo.com/us/en/products/E445974-000/00",
     {chartInches(33.75f,0,26,44), chartInches(33.75f,0,28.25f,46.25f), chartInches(34.75f,0,30.75f,48.5f)}, false, false, Fabric::CrispWoven},
    {"AIRism Cotton Tank Top", "Black", Cut::Tank, false, {46/255.f,42/255.f,46/255.f},
     "434168", "https://www.uniqlo.com/us/en/products/E434168-000/00?cgid=men-airism-airism-cotton&dwvar_434168_color=COL09",
     {chartInches(26,17.75f), chartInches(27.25f,19), chartInches(28.25f,20.5f)}, true, false, Fabric::CottonPolyKnit},
    {"DRY-EX Tank Top", "Yellow", Cut::Tank, false, {213/255.f,228/255.f,85/255.f},
     "437410", "https://www.uniqlo.com/us/en/products/E437410-000/00?bx_replen=true",
     {chartInches(26.75f,19.25f), chartInches(28,20.5f), chartInches(29.25f,22)}, true, false, Fabric::PolyBlendAiry},
    {"DRY-EX Crew Neck T-Shirt", "Purple", Cut::Tee, false, {128/255.f,66/255.f,110/255.f},
     "433399", "https://www.uniqlo.com/us/en/products/E433399-000/00?colorDisplayCode=76",
     {teeInches(26.75f,17,19.25f,17.25f), teeInches(28,17.5f,20.5f,18), teeInches(29.25f,18.25f,22,18.75f)}, true, false, Fabric::PolyBlendAiry},
    {"U AIRism Oversized T-Shirt", "Wine", Cut::OversizedTee, false, {106/255.f,52/255.f,65/255.f},
     "441601", "https://www.uniqlo.com/us/en/products/E441601-000/00?cgid=men-essentials&dwvar_441601_color=COL19",
     {teeInches(27,20.75f,21.75f,20.75f), teeInches(28.25f,21.25f,23,21.75f), teeInches(29.25f,22,24.5f,22.5f)}, true, false, Fabric::CottonPolyKnit},
    {"Smart Ankle Pants", "Beige", Cut::Trousers, false, {171/255.f,155/255.f,147/255.f},
     "452112", "https://www.uniqlo.com/us/en/products/E452112-000/00?colorDisplayCode=32&sizeDisplayCode=004",
     {pantsInches(30.75f,38.5f,12.75f,7,27.25f), pantsInches(33,41,13.5f,7.25f,28.25f), pantsInches(35.5f,43.25f,14.25f,7.75f,29)}, true, false, Fabric::StretchWoven},
    {"Wide Tapered Pants", "Pink", Cut::WideTrousers, false, {219/255.f,183/255.f,171/255.f},
     "471934", "https://www.uniqlo.com/us/en/products/E471934-000/00?colorDisplayCode=12&sizeDisplayCode=004",
     {pantsInches(30.25f,42.75f,14.25f,7,26), pantsInches(32.75f,45,14.75f,7,26.75f), pantsInches(35,47.5f,15.5f,7.5f,27.5f)}, true, false, Fabric::CrispWoven},
    {"Cargo Jogger Pants", "Black", Cut::Joggers, false, {46/255.f,45/255.f,51/255.f},
     "462318", "https://www.uniqlo.com/us/en/products/E462318-000/00?colorDisplayCode=09&sizeDisplayCode=006",
     {pantsInches(30,39.75f,13.25f,5,27.75f), pantsInches(32.25f,42.25f,14,5.5f,28.5f), pantsInches(34.75f,44.5f,14.5f,5.75f,29.25f)}, true, false, Fabric::StretchWoven},
    {"ONE PIECE UT Graphic T-Shirt", "White", Cut::Tee, false, {.95f,.95f,.95f},
     "488247", "https://www.uniqlo.com/us/en/products/E488247-000/00?colorDisplayCode=00&sizeDisplayCode=003",
     {teeCm(68,45,52,44),teeCm(71,46.5f,55,46),teeCm(74,48.5f,59,48)}, true, true},
    {"U AIRism Cotton Oversized Crew Neck T-Shirt", "Brown", Cut::OversizedTee, false, {121/255.f,94/255.f,79/255.f},
     "433635", "https://www.uniqlo.com/us/en/products/E433635-000/00?colorDisplayCode=34",
     {teeInches(24.5f,18.5f,21.75f,18),teeInches(25.5f,19,23,18.5f),teeInches(26.25f,19.75f,24.25f,19)}, false, true, Fabric::CottonPolyKnit},
    {"AIRism Micro Mesh Tank Top", "White", Cut::Tank, false, {.95f,.95f,.95f},
     "434431", "https://www.uniqlo.com/us/en/products/E434431-000/00?colorDisplayCode=00",
     {chartInches(26.5f,17.25f),chartInches(27.75f,18.25f),chartInches(29,20)}, false, true, Fabric::PolyBlendAiry},
    {"U Crew Neck Short-Sleeve T-Shirt", "Light Orange", Cut::Tee, false, {229/255.f,176/255.f,145/255.f},
     "435193", "https://www.uniqlo.com/us/en/products/E435193-001/00?colorDisplayCode=21",
     {teeInches(24.25f,14.25f,17,13.5f),teeInches(25,14.75f,18,14),teeInches(26,15.25f,19.25f,14.5f)}, false, true},
    {"Easy Wide Pants", "Gray", Cut::WideTrousers, false, {118/255.f,116/255.f,122/255.f},
     "470923", "https://www.uniqlo.com/us/en/products/E470923-000/00?colorDisplayCode=04",
     {pantsInches(28.25f,39.25f,13.5f,12.75f,29.25f),pantsInches(30,41,14.25f,13.25f,29.25f),pantsInches(32.25f,43,14.75f,13.5f,30)}, false, false, Fabric::Silky},
    {"Linen Blend Relaxed Straight Pants", "Green", Cut::Trousers, false, {119/255.f,133/255.f,113/255.f},
     "436604", "https://www.uniqlo.com/us/en/products/E436604-000/00?colorDisplayCode=54",
     {pantsInches(27,39,13,8.75f,28.25f),pantsInches(29.25f,41.25f,13.75f,9,28.25f),pantsInches(31.75f,43.75f,14.5f,9.5f,29.25f)}, false, false, Fabric::Silky},
    {"Denim Jersey Shorts", "Blue", Cut::WideTrousers, false, {61/255.f,83/255.f,116/255.f},
     "435870", "https://www.uniqlo.com/us/en/products/E435870-000/00?colorDisplayCode=68",
     {pantsInches(26.75f,41.25f,14.25f,14.25f,4.25f),pantsInches(29.25f,43.5f,15.25f,15,4.25f),pantsInches(31.5f,45.75f,16,15.75f,4.25f)}},
    {"SUPIMA Cotton T-Shirt", "Beige", Cut::Tee, false, {205/255.f,184/255.f,157/255.f},
     "455365", "https://www.uniqlo.com/us/en/products/E455365-001/00?colorDisplayCode=31",
     {teeCm(68,43,51.5f,42),teeCm(71,44.5f,54.5f,44),teeCm(74,46.5f,58.5f,46)}, true, true},
    {"Dry Color Crew Neck Short-Sleeve T-Shirt", "Purple", Cut::Tee, false, {137/255.f,113/255.f,146/255.f},
     "461557", "https://www.uniqlo.com/us/en/products/E461557-000/00?colorDisplayCode=74",
     {teeCm(69,44,51,41.5f),teeCm(72,45.5f,54,43.5f),teeCm(75,47.5f,58,45.5f)}, true, true, Fabric::CottonPolyKnit},
    {"U Crew Neck Short-Sleeve T-Shirt", "Blue", Cut::Tee, false, {66/255.f,101/255.f,137/255.f},
     "422992", "https://www.uniqlo.com/us/en/products/E422992-001/00?colorDisplayCode=67",
     {teeCm(69,46.5f,53,45),teeCm(72,48,56,47),teeCm(75,50,60,49)}, true, true},
    {"Jorts | 13-inch", "Blue", Cut::WideTrousers, false, {148/255.f,185/255.f,208/255.f},
     "484209", "https://www.uniqlo.com/us/en/products/E484209-000/00?colorDisplayCode=63",
     {pantsCm(81,109,36,0,33.5f),pantsCm(87,115,38,0,35),pantsCm(93,120.5f,39.5f,0,35)}, true, false, Fabric::Denim},
    {"Chino Shorts | 8.5-inch", "Beige", Cut::WideTrousers, false, {193/255.f,174/255.f,146/255.f},
     "482944", "https://www.uniqlo.com/us/en/products/E482944-000/00?colorDisplayCode=32",
     {pantsCm(81,101,33.5f,28,21),pantsCm(87,107,35.5f,29,21.5f),pantsCm(93,113,37,30,22.5f)}, true, false, Fabric::Denim},
    {"Linen Blend Shorts | 9.5-inch", "Natural", Cut::WideTrousers, false, {213/255.f,200/255.f,178/255.f},
     "482958", "https://www.uniqlo.com/us/en/products/E482958-000/00?colorDisplayCode=30",
     {pantsCm(76,102.5f,34.5f,27.5f,23.5f),pantsCm(82,108.5f,36,28.5f,24),pantsCm(88,114.5f,38,29.5f,24.5f)}, true, false, Fabric::CrispWoven}
}};

class Catalog {
public:
    std::size_t size() const;
    const Item& at(std::size_t index) const;
    const Item& operator[](std::size_t index) const { return at(index); }
};
inline const Catalog items;
}
