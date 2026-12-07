#pragma once
#include "closet.hpp"

namespace closet {

enum class Cut { Tank, Tee, OversizedTee, Skirt, Trousers, WideTrousers, Joggers, Sweatshirt };
enum class Fabric {
    CottonJersey, HeavyJersey, FineJersey, AirismCotton, RibKnit, SmoothKnit,
    PerformanceKnit, MicroMesh, Denim, DenimJersey, StretchWoven, CottonTwill,
    CrispWoven, LinenBlend, LinenTwill, Silky
};

enum class Yarn { Jersey, Rib, Mesh, Plain, Twill, Linen, Smooth, LinenTwill, Denim, DenimJersey };

struct FabricPreset {
    const char* name;
    float ksStretch, ksShear, ksBend; // Lengthwise stretch and bending relative to structural stiffness.
    float density, damping, strainLimit, friction;
    float crossStretch, crossStrain; // Across-grain multipliers, relative to lengthwise.
    Yarn yarn;
    float yarnCyclesPerMeter, yarnContrast, roughness, sheen;
};

// Relative proxies for the existing solver, not physical units. Stretch and bend
// are independent, following the measured-material approach of Wang et al. (2011).
inline constexpr FabricPreset fabricPresets[] = {
    {"CottonJersey",    .88f,.76f,.22f,1.00f,.39f,.080f,.50f,.90f,1.20f,Yarn::Jersey, 360.f,.065f,.82f,.14f},
    {"HeavyJersey",     .95f,.82f,.34f,1.17f,.40f,.065f,.51f,.93f,1.18f,Yarn::Jersey, 305.f,.072f,.85f,.14f},
    {"FineJersey",      .86f,.74f,.18f, .94f,.39f,.080f,.49f,.90f,1.18f,Yarn::Jersey, 475.f,.035f,.75f,.13f},
    {"AirismCotton",    .89f,.77f,.26f,1.04f,.39f,.078f,.49f,.93f,1.16f,Yarn::Jersey, 440.f,.036f,.72f,.10f},
    {"RibKnit",         .77f,.70f,.10f, .98f,.39f,.090f,.51f,.80f,1.34f,Yarn::Rib,    220.f,.120f,.85f,.16f},
    {"SmoothKnit",      .75f,.70f,.075f,.79f,.38f,.085f,.46f,.88f,1.22f,Yarn::Smooth, 475.f,.024f,.68f,.09f},
    {"PerformanceKnit", .76f,.69f,.090f,.75f,.37f,.090f,.47f,.91f,1.17f,Yarn::Jersey, 420.f,.042f,.69f,.09f},
    {"MicroMesh",       .71f,.66f,.060f,.72f,.37f,.093f,.46f,.84f,1.24f,Yarn::Mesh,   340.f,.072f,.73f,.08f},
    {"Denim",          1.06f,.94f,.32f,1.31f,.41f,.025f,.54f,.99f,1.12f,Yarn::Denim,  295.f,.120f,.88f,.12f},
    {"DenimJersey",     .89f,.76f,.18f,1.06f,.39f,.078f,.51f,.88f,1.23f,Yarn::DenimJersey,  345.f,.080f,.84f,.12f},
    {"StretchWoven",    .95f,.84f,.18f,1.10f,.40f,.050f,.51f,.97f,1.14f,Yarn::Plain,  435.f,.047f,.78f,.08f},
    {"CottonTwill",    1.00f,.87f,.25f,1.16f,.40f,.043f,.52f,.97f,1.12f,Yarn::Twill,  385.f,.072f,.85f,.10f},
    {"CrispWoven",      .97f,.80f,.18f, .96f,.39f,.046f,.50f,.97f,1.10f,Yarn::Plain,  420.f,.048f,.85f,.09f},
    {"LinenBlend",      .94f,.76f,.13f, .95f,.39f,.051f,.50f,.97f,1.10f,Yarn::Linen,  310.f,.095f,.88f,.08f},
    {"LinenTwill",      .97f,.81f,.19f,1.03f,.40f,.048f,.51f,.97f,1.10f,Yarn::LinenTwill,330.f,.093f,.87f,.09f},
    {"Silky",           .56f,.47f,.014f,.56f,.30f,.065f,.44f,.98f,1.05f,Yarn::Smooth, 520.f,.018f,.29f,.30f},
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
    bool hidden=false; // kept for tests and reports, left out of the closet and garment lists
    constexpr bool tee() const { return cut==Cut::Tee || cut==Cut::OversizedTee; }
    constexpr bool sleeved() const { return tee() || cut==Cut::Sweatshirt; }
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
constexpr GarmentSize pantsCm(float waist,float hips,float thigh,float hem,float inseam,float outseam=0) {
    return {outseam,0,waist,hips,0,0,0,inseam,thigh,hem};
}
constexpr GarmentSize pantsInches(float waist,float hips,float thigh,float hem,float inseam,float outseam=0) {
    return pantsCm(waist*2.54f,hips*2.54f,thigh*2.54f,hem*2.54f,inseam*2.54f,outseam*2.54f);
}

// Use the closest preset to each listing's fabric and construction. Plain jersey uses the default.
inline constexpr std::array<Item,25> builtInItems = {{
    {"Random Ribbed Tank Top", "Off White", Cut::Tank, false, {237/255.f,229/255.f,217/255.f},
     "427391", "https://www.uniqlo.com/us/en/products/E427391-000/00?colorDisplayCode=01&sizeDisplayCode=003",
     {chartInches(22.75f,14.25f), chartInches(23.5f,15.5f), chartInches(24.25f,16.75f)}, false, false, Fabric::RibKnit, true},
    {"AIRism Seamless Tank Top", "Blue", Cut::Tank, false, {81/255.f,87/255.f,110/255.f},
     "433735", "https://www.uniqlo.com/us/en/products/E433735-000/00?colorDisplayCode=68",
     {chartInches(28.5f,17.25f), chartInches(29.25f,18.5f), chartInches(30,19.75f)}, false, false, Fabric::SmoothKnit},
    {"Ultra Stretch Narrow Skirt", "Black", Cut::Skirt, false, {38/255.f,38/255.f,40/255.f},
     "474947", "https://www.uniqlo.com/us/en/products/E474947-000/00?colorDisplayCode=09&sizeDisplayCode=003",
     {chartInches(33.5f,0,28.5f,37.5f,13.5f), chartInches(33.5f,0,30,39,13.5f), chartInches(34.25f,0,32.5f,41.25f,13.5f)}, false, false, Fabric::StretchWoven},
    {"Mermaid Long Skirt", "Green", Cut::Skirt, true, {56/255.f,98/255.f,79/255.f},
     "445974", "https://www.uniqlo.com/us/en/products/E445974-000/00",
     {chartInches(33.75f,0,26,44), chartInches(33.75f,0,28.25f,46.25f), chartInches(34.75f,0,30.75f,48.5f)}, false, false, Fabric::CrispWoven},
    {"AIRism Cotton Tank Top", "Black", Cut::Tank, false, {46/255.f,42/255.f,46/255.f},
     "434168", "https://www.uniqlo.com/us/en/products/E434168-000/00?cgid=men-airism-airism-cotton&dwvar_434168_color=COL09",
     {chartInches(26,17.75f), chartInches(27.25f,19), chartInches(28.25f,20.5f)}, true, false, Fabric::AirismCotton},
    {"DRY-EX Tank Top", "Yellow", Cut::Tank, false, {213/255.f,228/255.f,85/255.f},
     "437410", "https://www.uniqlo.com/us/en/products/E437410-000/00?bx_replen=true",
     {chartInches(26.75f,19.25f), chartInches(28,20.5f), chartInches(29.25f,22)}, true, false, Fabric::PerformanceKnit},
    {"DRY-EX Crew Neck T-Shirt", "Purple", Cut::Tee, false, {128/255.f,66/255.f,110/255.f},
     "433399", "https://www.uniqlo.com/us/en/products/E433399-000/00?colorDisplayCode=76",
     {teeInches(26.75f,17,19.25f,17.25f), teeInches(28,17.5f,20.5f,18), teeInches(29.25f,18.25f,22,18.75f)}, true, false, Fabric::PerformanceKnit},
    {"U AIRism Oversized T-Shirt", "Wine", Cut::OversizedTee, false, {106/255.f,52/255.f,65/255.f},
     "441601", "https://www.uniqlo.com/us/en/products/E441601-000/00?cgid=men-essentials&dwvar_441601_color=COL19",
     {teeInches(27,20.75f,21.75f,20.75f), teeInches(28.25f,21.25f,23,21.75f), teeInches(29.25f,22,24.5f,22.5f)}, true, false, Fabric::AirismCotton},
    {"Smart Ankle Pants", "Beige", Cut::Trousers, false, {171/255.f,155/255.f,147/255.f},
     "452112", "https://www.uniqlo.com/us/en/products/E452112-000/00?colorDisplayCode=32&sizeDisplayCode=004",
     {pantsInches(30.75f,38.5f,12.75f,7,27.25f), pantsInches(33,41,13.5f,7.25f,28.25f), pantsInches(35.5f,43.25f,14.25f,7.75f,29)}, true, false, Fabric::StretchWoven},
    {"Wide Tapered Pants", "Pink", Cut::WideTrousers, false, {219/255.f,183/255.f,171/255.f},
     "471934", "https://www.uniqlo.com/us/en/products/E471934-000/00?colorDisplayCode=12&sizeDisplayCode=004",
     {pantsInches(30.25f,42.75f,14.25f,7,26), pantsInches(32.75f,45,14.75f,7,26.75f), pantsInches(35,47.5f,15.5f,7.5f,27.5f)}, true, false, Fabric::CrispWoven},
    {"Cargo Jogger Pants", "Black", Cut::Joggers, false, {46/255.f,45/255.f,51/255.f},
     "462318", "https://www.uniqlo.com/us/en/products/E462318-000/00?colorDisplayCode=09&sizeDisplayCode=006",
     {pantsInches(30,39.75f,13.25f,5,27.75f), pantsInches(32.25f,42.25f,14,5.5f,28.5f), pantsInches(34.75f,44.5f,14.5f,5.75f,29.25f)}, true, false, Fabric::CottonTwill},
    {"ONE PIECE UT Graphic T-Shirt", "White", Cut::Tee, false, {.95f,.95f,.95f},
     "488247", "https://www.uniqlo.com/us/en/products/E488247-000/00?colorDisplayCode=00&sizeDisplayCode=003",
     {teeCm(68,45,52,44),teeCm(71,46.5f,55,46),teeCm(74,48.5f,59,48)}, true, true, Fabric::CottonJersey},
    {"U AIRism Cotton Oversized Crew Neck T-Shirt", "Brown", Cut::OversizedTee, false, {121/255.f,94/255.f,79/255.f},
     "433635", "https://www.uniqlo.com/us/en/products/E433635-000/00?colorDisplayCode=34",
     {teeInches(24.5f,18.5f,21.75f,18),teeInches(25.5f,19,23,18.5f),teeInches(26.25f,19.75f,24.25f,19)}, false, true, Fabric::AirismCotton},
    {"AIRism Micro Mesh Tank Top", "White", Cut::Tank, false, {.95f,.95f,.95f},
     "434431", "https://www.uniqlo.com/us/en/products/E434431-000/00?colorDisplayCode=00",
     {chartInches(26.5f,17.25f),chartInches(27.75f,18.25f),chartInches(29,20)}, false, true, Fabric::MicroMesh},
    {"U Crew Neck Short-Sleeve T-Shirt", "Light Orange", Cut::Tee, false, {229/255.f,176/255.f,145/255.f},
     "435193", "https://www.uniqlo.com/us/en/products/E435193-001/00?colorDisplayCode=21",
     {teeInches(24.25f,14.25f,17,13.5f),teeInches(25,14.75f,18,14),teeInches(26,15.25f,19.25f,14.5f)}, false, true, Fabric::HeavyJersey},
    {"Easy Wide Pants", "Gray", Cut::WideTrousers, false, {118/255.f,116/255.f,122/255.f},
     "470923", "https://www.uniqlo.com/us/en/products/E470923-000/00?colorDisplayCode=04",
     {pantsInches(28.25f,39.25f,13.5f,12.75f,29.25f),pantsInches(30,41,14.25f,13.25f,29.25f),pantsInches(32.25f,43,14.75f,13.5f,30)}, false, false, Fabric::StretchWoven},
    {"Linen Blend Relaxed Straight Pants", "Green", Cut::Trousers, false, {119/255.f,133/255.f,113/255.f},
     "436604", "https://www.uniqlo.com/us/en/products/E436604-000/00?colorDisplayCode=54",
     {pantsInches(27,39,13,8.75f,28.25f),pantsInches(29.25f,41.25f,13.75f,9,28.25f),pantsInches(31.75f,43.75f,14.5f,9.5f,29.25f)}, false, false, Fabric::LinenBlend},
    {"Denim Jersey Shorts", "Blue", Cut::WideTrousers, false, {61/255.f,83/255.f,116/255.f},
     "435870", "https://www.uniqlo.com/us/en/products/E435870-000/00?colorDisplayCode=68",
     {pantsInches(26.75f,41.25f,14.25f,14.25f,4.25f,15.75f),
      pantsInches(29.25f,43.5f,15.25f,15,4.25f,16.25f),
      pantsInches(31.5f,45.75f,16,15.75f,4.25f,16.75f)}, false, false, Fabric::DenimJersey},
    {"SUPIMA Cotton T-Shirt", "Beige", Cut::Tee, false, {205/255.f,184/255.f,157/255.f},
     "455365", "https://www.uniqlo.com/us/en/products/E455365-001/00?colorDisplayCode=31",
     {teeCm(68,43,51.5f,42),teeCm(71,44.5f,54.5f,44),teeCm(74,46.5f,58.5f,46)}, true, true, Fabric::FineJersey},
    {"Dry Color Crew Neck Short-Sleeve T-Shirt", "Purple", Cut::Tee, false, {137/255.f,113/255.f,146/255.f},
     "461557", "https://www.uniqlo.com/us/en/products/E461557-000/00?colorDisplayCode=74",
     {teeCm(69,44,51,41.5f),teeCm(72,45.5f,54,43.5f),teeCm(75,47.5f,58,45.5f)}, true, true, Fabric::FineJersey},
    {"U Crew Neck Short-Sleeve T-Shirt", "Blue", Cut::Tee, false, {66/255.f,101/255.f,137/255.f},
     "422992", "https://www.uniqlo.com/us/en/products/E422992-001/00?colorDisplayCode=67",
     {teeCm(69,46.5f,53,45),teeCm(72,48,56,47),teeCm(75,50,60,49)}, true, true, Fabric::HeavyJersey},
    {"Jorts | 13-inch", "Blue", Cut::WideTrousers, false, {148/255.f,185/255.f,208/255.f},
     "484209", "https://www.uniqlo.com/us/en/products/E484209-000/00?colorDisplayCode=63",
     {pantsCm(81,109,36,0,33.5f),pantsCm(87,115,38,0,35),pantsCm(93,120.5f,39.5f,0,35)}, true, false, Fabric::Denim},
    {"Chino Shorts | 8.5-inch", "Beige", Cut::WideTrousers, false, {193/255.f,174/255.f,146/255.f},
     "482944", "https://www.uniqlo.com/us/en/products/E482944-000/00?colorDisplayCode=32",
     {pantsCm(81,101,33.5f,28,21),pantsCm(87,107,35.5f,29,21.5f),pantsCm(93,113,37,30,22.5f)}, true, false, Fabric::CottonTwill},
    {"Linen Blend Shorts | 9.5-inch", "Natural", Cut::WideTrousers, false, {213/255.f,200/255.f,178/255.f},
     "482958", "https://www.uniqlo.com/us/en/products/E482958-000/00?colorDisplayCode=30",
     {pantsCm(76,102.5f,34.5f,27.5f,23.5f),pantsCm(82,108.5f,36,28.5f,24),pantsCm(88,114.5f,38,29.5f,24.5f)}, true, false, Fabric::LinenBlend},
    {"Champion UC Berkeley Powerblend Crew", "Navy", Cut::Sweatshirt, false, {30/255.f,39/255.f,62/255.f},
     "101540172", "https://berkeley.spirit.bncollege.com/en/cal-bears-mens-champion-navy-uc-berkeley-powerblend-crew/t-34368106+p-781101056044400+z-9-3237457760",
     // shortcut: use S600 body dimensions and estimate the sleeve tapes until this edition has a finished chart.
     {teeInches(27,19.25f,20,32),teeInches(28,21.25f,22,32.75f),teeInches(29,22.75f,24,33.25f)}, true, false, Fabric::HeavyJersey}
}};

class Catalog {
public:
    std::size_t size() const;
    const Item& at(std::size_t index) const;
    const Item& operator[](std::size_t index) const { return at(index); }
};
inline const Catalog items;
}
