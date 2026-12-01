#ifndef CONSTELLATIONS_H
#define CONSTELLATIONS_H

#include <stdint.h>

typedef struct {
    float x0, y0, x1, y1;
} StarEdge;

typedef struct {
    const StarEdge *edges;
    int count;
    float scale;
} RealConstellationDef;

typedef struct {
    const StarEdge *edges;
    int count;
    float scale;
    uint8_t sr, sg, sb; /* Star core RGB */
    uint8_t lr, lg, lb; /* Line RGB */
    uint8_t gr, gg, gb; /* Glow halo RGB */
} RefConstellationDef;

/* ==================== 43 REAL ASTRONOMICAL CONSTELLATIONS ==================== */
static const StarEdge k_real_big_dipper[] = {
    {0, 8, 12, 6}, {12, 6, 22, 11}, {22, 11, 32, 14},
    {32, 14, 34, 24}, {34, 24, 48, 22}, {48, 22, 46, 11}, {46, 11, 32, 14}
};
static const StarEdge k_real_cassiopeia[] = {
    {0, 4, 10, 16}, {10, 16, 22, 7}, {22, 7, 34, 18}, {34, 18, 44, 5}
};
static const StarEdge k_real_orion[] = {
    {4, 0, 26, 2}, {4, 0, 10, 18}, {26, 2, 20, 18},
    {10, 18, 15, 17}, {15, 17, 20, 18},
    {10, 18, 6, 34}, {20, 18, 25, 34}, {6, 34, 25, 34}
};
static const StarEdge k_real_ursa_minor[] = {
    {4, 2, 14, 7}, {14, 7, 22, 14}, {22, 14, 30, 16},
    {30, 16, 39, 13}, {39, 13, 40, 23}, {40, 23, 30, 23}, {30, 23, 30, 16}
};
static const StarEdge k_real_draco[] = {
    {2, 22, 12, 25}, {12, 25, 18, 16}, {18, 16, 28, 18},
    {28, 18, 34, 9}, {34, 9, 44, 12}, {44, 12, 42, 4}, {42, 4, 35, 3}, {35, 3, 34, 9}
};
static const StarEdge k_real_cygnus[] = {
    {22, 0, 22, 14}, {22, 14, 22, 30}, {6, 12, 22, 14}, {22, 14, 38, 12},
    {2, 18, 6, 12}, {38, 12, 42, 18}
};
static const StarEdge k_real_lyra[] = {
    {6, 4, 14, 10}, {14, 10, 24, 12}, {24, 12, 20, 26}, {20, 26, 10, 24}, {10, 24, 14, 10}
};
static const StarEdge k_real_aquila[] = {
    {22, 2, 22, 14}, {22, 14, 22, 28}, {6, 16, 22, 12}, {22, 12, 38, 16}, {16, 24, 28, 24}
};
static const StarEdge k_real_scorpius[] = {
    {4, 4, 12, 10}, {4, 12, 12, 10}, {6, 20, 12, 10}, {12, 10, 21, 14},
    {21, 14, 24, 25}, {24, 25, 32, 30}, {32, 30, 40, 26}, {40, 26, 38, 18}, {38, 18, 33, 20}
};
static const StarEdge k_real_sagittarius[] = {
    {14, 12, 24, 4}, {24, 4, 34, 12}, {14, 12, 34, 12}, {14, 12, 12, 26},
    {34, 12, 36, 26}, {12, 26, 36, 26}, {14, 12, 4, 18}, {4, 18, 12, 26},
    {34, 12, 44, 16}, {44, 16, 36, 26}
};
static const StarEdge k_real_leo[] = {
    {8, 10, 14, 4}, {14, 4, 20, 8}, {20, 8, 16, 16}, {16, 16, 14, 26},
    {14, 26, 34, 24}, {34, 24, 42, 16}, {42, 16, 16, 16}
};
static const StarEdge k_real_taurus[] = {
    {4, 4, 18, 14}, {4, 24, 18, 14}, {18, 14, 28, 10}, {18, 14, 28, 20},
    {28, 10, 40, 4}, {28, 20, 42, 24}
};
static const StarEdge k_real_gemini[] = {
    {10, 2, 28, 2}, {10, 2, 12, 15}, {28, 2, 26, 15}, {12, 15, 26, 15},
    {12, 15, 8, 30}, {12, 15, 16, 30}, {26, 15, 22, 30}, {26, 15, 32, 30}
};
static const StarEdge k_real_aries[] = {
    {4, 8, 18, 10}, {18, 10, 32, 16}, {32, 16, 38, 23}
};
static const StarEdge k_real_cancer[] = {
    {18, 2, 18, 14}, {18, 14, 8, 26}, {18, 14, 30, 26}, {6, 12, 18, 14}
};
static const StarEdge k_real_virgo[] = {
    {6, 6, 18, 14}, {18, 14, 30, 6}, {18, 14, 18, 28}, {6, 22, 18, 14}, {18, 28, 32, 24}
};
static const StarEdge k_real_libra[] = {
    {18, 2, 6, 14}, {18, 2, 30, 14}, {6, 14, 18, 24}, {30, 14, 18, 24}, {6, 14, 30, 14}, {8, 28, 18, 24}, {28, 28, 18, 24}
};
static const StarEdge k_real_capricornus[] = {
    {4, 10, 22, 14}, {22, 14, 40, 8}, {4, 10, 20, 28}, {20, 28, 40, 8}
};
static const StarEdge k_real_aquarius[] = {
    {12, 6, 20, 14}, {20, 14, 28, 6}, {20, 14, 20, 24},
    {8, 18, 20, 14}, {20, 24, 14, 30}, {20, 24, 28, 30}
};
static const StarEdge k_real_pisces[] = {
    {22, 26, 10, 16}, {10, 16, 6, 8}, {6, 8, 12, 4}, {12, 4, 16, 10}, {16, 10, 10, 16},
    {22, 26, 34, 16}, {34, 16, 40, 12}, {40, 12, 38, 6}, {38, 6, 32, 10}, {32, 10, 34, 16}
};
static const StarEdge k_real_andromeda[] = {
    {4, 14, 16, 12}, {16, 12, 28, 8}, {28, 8, 42, 4},
    {16, 12, 24, 22}, {24, 22, 38, 20}, {16, 12, 14, 2}
};
static const StarEdge k_real_perseus[] = {
    {18, 2, 22, 12}, {22, 12, 24, 24}, {24, 24, 34, 30},
    {22, 12, 10, 18}, {10, 18, 4, 26}, {22, 12, 34, 8}
};
static const StarEdge k_real_pegasus[] = {
    {10, 8, 30, 8}, {30, 8, 30, 24}, {30, 24, 10, 24}, {10, 24, 10, 8},
    {10, 8, 2, 2}, {30, 8, 42, 4}, {10, 24, 4, 30}
};
static const StarEdge k_real_cepheus[] = {
    {18, 2, 8, 14}, {18, 2, 30, 12}, {8, 14, 30, 12}, {8, 14, 10, 28}, {30, 12, 28, 28}, {10, 28, 28, 28}
};
static const StarEdge k_real_auriga[] = {
    {18, 2, 6, 12}, {18, 2, 32, 10}, {6, 12, 8, 26}, {32, 10, 30, 24}, {8, 26, 20, 30}, {30, 24, 20, 30}
};
static const StarEdge k_real_bootes[] = {
    {18, 2, 10, 10}, {18, 2, 28, 10}, {10, 10, 18, 24}, {28, 10, 18, 24},
    {18, 24, 10, 32}, {18, 24, 26, 32}
};
static const StarEdge k_real_corona_borealis[] = {
    {4, 10, 8, 20}, {8, 20, 16, 25}, {16, 25, 24, 24}, {24, 24, 32, 19}, {32, 19, 36, 10}
};
static const StarEdge k_real_hercules[] = {
    {12, 10, 26, 10}, {26, 10, 24, 20}, {24, 20, 14, 20}, {14, 20, 12, 10},
    {12, 10, 4, 2}, {26, 10, 36, 4}, {14, 20, 8, 30}, {24, 20, 32, 30}
};
static const StarEdge k_real_ophiuchus[] = {
    {20, 2, 10, 12}, {20, 2, 30, 12}, {10, 12, 12, 26}, {30, 12, 28, 26}, {12, 26, 28, 26},
    {2, 20, 12, 26}, {28, 26, 40, 20}
};
static const StarEdge k_real_canis_major[] = {
    {14, 8, 22, 4}, {14, 8, 26, 14}, {26, 14, 20, 24}, {20, 24, 8, 28},
    {26, 14, 38, 18}, {20, 24, 28, 32}, {14, 8, 4, 12}
};
static const StarEdge k_real_canis_minor[] = {
    {10, 16, 32, 10}, {32, 10, 36, 16}
};
static const StarEdge k_real_crux[] = {
    {16, 2, 16, 28}, {6, 12, 26, 14}, {20, 20, 23, 22}
};
static const StarEdge k_real_centaurus[] = {
    {12, 4, 22, 12}, {22, 12, 34, 8}, {22, 12, 14, 22}, {22, 12, 32, 22},
    {14, 22, 6, 30}, {32, 22, 40, 30}, {2, 26, 6, 30}
};
static const StarEdge k_real_carina[] = {
    {6, 8, 16, 18}, {16, 18, 28, 22}, {28, 22, 38, 14}, {38, 14, 26, 6}
};
static const StarEdge k_real_vela[] = {
    {10, 6, 26, 4}, {26, 4, 34, 16}, {34, 16, 20, 24}, {20, 24, 6, 16}, {6, 16, 10, 6}
};
static const StarEdge k_real_piscis_austrinus[] = {
    {4, 14, 16, 8}, {16, 8, 32, 12}, {32, 12, 40, 18}, {40, 18, 28, 22}, {28, 22, 12, 18}, {12, 18, 4, 14}
};
static const StarEdge k_real_cetus[] = {
    {28, 8, 38, 6}, {38, 6, 42, 14}, {42, 14, 34, 18}, {34, 18, 28, 8},
    {28, 8, 16, 16}, {16, 16, 6, 14}, {6, 14, 4, 24}, {4, 24, 14, 26}, {14, 26, 16, 16}
};
static const StarEdge k_real_eridanus[] = {
    {6, 4, 18, 6}, {18, 6, 14, 14}, {14, 14, 28, 16}, {28, 16, 22, 24}, {22, 24, 38, 28}
};
static const StarEdge k_real_hydra[] = {
    {4, 10, 10, 6}, {10, 6, 14, 12}, {14, 12, 8, 16}, {8, 16, 4, 10},
    {14, 12, 22, 20}, {22, 20, 34, 18}, {34, 18, 44, 26}
};
static const StarEdge k_real_triangulum[] = {
    {4, 14, 32, 6}, {32, 6, 30, 22}, {30, 22, 4, 14}
};
static const StarEdge k_real_delphinus[] = {
    {18, 4, 28, 10}, {28, 10, 20, 18}, {20, 18, 10, 10}, {10, 10, 18, 4}, {10, 10, 4, 24}
};
static const StarEdge k_real_sagitta[] = {
    {6, 18, 34, 10}, {26, 6, 34, 10}, {28, 18, 34, 10}, {2, 24, 6, 18}, {10, 24, 6, 18}
};
static const StarEdge k_real_corvus[] = {
    {10, 8, 24, 6}, {24, 6, 26, 20}, {26, 20, 8, 22}, {8, 22, 10, 8}, {26, 20, 34, 26}
};

#define REAL_CONST(arr, sc) { (arr), (int)(sizeof(arr) / sizeof((arr)[0])), (sc) }
static const RealConstellationDef k_real_constellations[] = {
    REAL_CONST(k_real_big_dipper, 1.00f),
    REAL_CONST(k_real_cassiopeia, 0.95f),
    REAL_CONST(k_real_orion, 1.00f),
    REAL_CONST(k_real_ursa_minor, 0.95f),
    REAL_CONST(k_real_draco, 0.95f),
    REAL_CONST(k_real_cygnus, 1.00f),
    REAL_CONST(k_real_lyra, 1.00f),
    REAL_CONST(k_real_aquila, 1.00f),
    REAL_CONST(k_real_scorpius, 0.95f),
    REAL_CONST(k_real_sagittarius, 0.95f),
    REAL_CONST(k_real_leo, 0.95f),
    REAL_CONST(k_real_taurus, 1.00f),
    REAL_CONST(k_real_gemini, 1.00f),
    REAL_CONST(k_real_aries, 1.00f),
    REAL_CONST(k_real_cancer, 1.00f),
    REAL_CONST(k_real_virgo, 1.00f),
    REAL_CONST(k_real_libra, 1.00f),
    REAL_CONST(k_real_capricornus, 1.00f),
    REAL_CONST(k_real_aquarius, 1.00f),
    REAL_CONST(k_real_pisces, 0.95f),
    REAL_CONST(k_real_andromeda, 0.95f),
    REAL_CONST(k_real_perseus, 1.00f),
    REAL_CONST(k_real_pegasus, 0.95f),
    REAL_CONST(k_real_cepheus, 1.00f),
    REAL_CONST(k_real_auriga, 1.00f),
    REAL_CONST(k_real_bootes, 1.00f),
    REAL_CONST(k_real_corona_borealis, 1.00f),
    REAL_CONST(k_real_hercules, 1.00f),
    REAL_CONST(k_real_ophiuchus, 1.00f),
    REAL_CONST(k_real_canis_major, 1.00f),
    REAL_CONST(k_real_canis_minor, 1.00f),
    REAL_CONST(k_real_crux, 1.00f),
    REAL_CONST(k_real_centaurus, 0.95f),
    REAL_CONST(k_real_carina, 1.00f),
    REAL_CONST(k_real_vela, 1.00f),
    REAL_CONST(k_real_piscis_austrinus, 0.95f),
    REAL_CONST(k_real_cetus, 0.95f),
    REAL_CONST(k_real_eridanus, 1.00f),
    REAL_CONST(k_real_hydra, 0.95f),
    REAL_CONST(k_real_triangulum, 1.00f),
    REAL_CONST(k_real_delphinus, 1.00f),
    REAL_CONST(k_real_sagitta, 1.00f),
    REAL_CONST(k_real_corvus, 1.00f)
};
#define REAL_CONSTELLATION_COUNT ((int)(sizeof(k_real_constellations) / sizeof(k_real_constellations[0])))

/* ==================== 14 GLOWING REFERENCE CONSTELLATIONS ==================== */
/* 1. Hatsune Miku twin-tails silhouette */
static const StarEdge k_ref_miku[] = {
    {14, 2, 22, 2}, {14, 2, 13, 11}, {22, 2, 23, 11}, {13, 11, 23, 11},
    {13, 4, 5, 14}, {5, 14, 2, 32}, {2, 32, 8, 30}, {8, 30, 12, 12},
    {23, 4, 31, 14}, {31, 14, 34, 32}, {34, 32, 28, 30}, {28, 30, 24, 12}
};
/* 2. Kasane Teto twin-drill curls silhouette */
static const StarEdge k_ref_teto[] = {
    {15, 2, 23, 2}, {15, 2, 14, 11}, {23, 2, 24, 11}, {14, 11, 24, 11},
    {14, 4, 6, 8}, {6, 8, 9, 14}, {9, 14, 3, 20}, {3, 20, 7, 26}, {7, 26, 12, 14},
    {24, 4, 32, 8}, {32, 8, 29, 14}, {29, 14, 35, 20}, {35, 20, 31, 26}, {31, 26, 26, 14}
};
/* 3. Half-Life Lambda */
static const StarEdge k_ref_lambda[] = {
    {8, 2, 14, 2}, {14, 2, 24, 26}, {24, 26, 29, 24},
    {17, 11, 7, 26}
};
/* 4. 50 Blessings Logo (circle + 3 horizontal lines) */
static const StarEdge k_ref_blessings[] = {
    {14, 0, 24, 4}, {24, 4, 28, 14}, {28, 14, 24, 24}, {24, 24, 14, 28},
    {14, 28, 4, 24}, {4, 24, 0, 14}, {0, 14, 4, 4}, {4, 4, 14, 0},
    {4, 8, 24, 8}, {2, 14, 26, 14}, {4, 20, 24, 20}
};
/* 5. Foxhound / Diamond Dogs emblem (sleek tactical fox profile for Big Boss) */
static const StarEdge k_ref_foxhound[] = {
    {6, 10, 12, 2}, {12, 2, 17, 10}, {17, 10, 24, 2}, {24, 2, 27, 12},
    {27, 12, 34, 16}, {34, 16, 20, 28}, {20, 28, 6, 16}, {6, 16, 6, 10},
    {14, 16, 18, 18}, {22, 16, 24, 18}, {17, 24, 22, 24}
};
/* 6. Akita Neru iconic single tall side-tail silhouette */
static const StarEdge k_ref_neru[] = {
    {10, 3, 18, 3}, {10, 3, 9, 13}, {18, 3, 19, 13}, {9, 13, 19, 13},
    {19, 5, 29, 9}, {29, 9, 32, 28}, {32, 28, 25, 26}, {25, 26, 20, 11}
};
/* 7. GUMI Megpoid goggles visor silhouette */
static const StarEdge k_ref_gumi[] = {
    {2, 10, 14, 8}, {14, 8, 18, 14}, {18, 14, 22, 8}, {22, 8, 34, 10},
    {34, 10, 32, 20}, {32, 20, 22, 20}, {22, 20, 18, 14}, {18, 14, 14, 20},
    {14, 20, 4, 20}, {4, 20, 2, 10}, {12, 3, 18, 8}, {24, 3, 18, 8}
};
/* 8. Kagamine twin-ribbon + beamed eighth note */
static const StarEdge k_ref_kagamine[] = {
    {4, 6, 15, 11}, {15, 11, 26, 6}, {26, 6, 26, 16}, {26, 16, 15, 11},
    {15, 11, 4, 16}, {4, 16, 4, 6}, {12, 18, 12, 30}, {22, 18, 22, 30}, {12, 18, 22, 18}
};
/* 9. Aperture Science 8-blade portal shutter */
static const StarEdge k_ref_aperture[] = {
    {14, 0, 24, 4}, {24, 4, 28, 14}, {28, 14, 24, 24}, {24, 24, 14, 28},
    {14, 28, 4, 24}, {4, 24, 0, 14}, {0, 14, 4, 4}, {4, 4, 14, 0},
    {14, 0, 18, 11}, {28, 14, 17, 18}, {14, 28, 10, 17}, {0, 14, 11, 10}
};
/* 10. Black Mesa horizon peak logo */
static const StarEdge k_ref_black_mesa[] = {
    {14, 0, 24, 4}, {24, 4, 28, 14}, {28, 14, 24, 24}, {24, 24, 14, 28},
    {14, 28, 4, 24}, {4, 24, 0, 14}, {0, 14, 4, 4}, {4, 4, 14, 0},
    {2, 20, 14, 10}, {14, 10, 19, 10}, {19, 10, 19, 26}, {14, 10, 14, 26}
};
/* 11. New Vegas Lucky-38 / Pip-Boy Vault Gear ring */
static const StarEdge k_ref_vault[] = {
    {14, 4, 22, 8}, {22, 8, 24, 16}, {24, 16, 18, 23}, {18, 23, 10, 23},
    {10, 23, 4, 16}, {4, 16, 6, 8}, {6, 8, 14, 4},
    {14, 0, 14, 4}, {28, 14, 24, 16}, {14, 28, 14, 23}, {0, 14, 4, 16}
};
/* 12. Mojave Ranger Five-Point Star in circle */
static const StarEdge k_ref_ranger_star[] = {
    {14, 0, 25, 5}, {25, 5, 28, 17}, {28, 17, 19, 27}, {19, 27, 9, 27}, {9, 27, 0, 17}, {0, 17, 3, 5}, {3, 5, 14, 0},
    {14, 2, 21, 24}, {21, 24, 3, 11}, {3, 11, 25, 11}, {25, 11, 7, 24}, {7, 24, 14, 2}
};
/* 13. Evangelion NERV angled crest wings */
static const StarEdge k_ref_nerv[] = {
    {2, 8, 16, 16}, {16, 16, 30, 6}, {16, 16, 16, 28},
    {4, 16, 16, 22}, {16, 22, 28, 14}, {8, 24, 16, 28}, {16, 28, 24, 22}
};
/* 14. Sacred Triforce triple gold triangles */
static const StarEdge k_ref_triforce[] = {
    {16, 0, 2, 26}, {2, 26, 30, 26}, {30, 26, 16, 0},
    {9, 13, 23, 13}, {9, 13, 16, 26}, {23, 13, 16, 26}
};

#define REF_CONST(arr, sc, r1,g1,b1, r2,g2,b2, r3,g3,b3) \
    { (arr), (int)(sizeof(arr) / sizeof((arr)[0])), (sc), (r1),(g1),(b1), (r2),(g2),(b2), (r3),(g3),(b3) }

static const RefConstellationDef k_ref_constellations[] = {
    REF_CONST(k_ref_miku,        1.00f, 180,255,250,  57,215,210,  45,205,225),
    REF_CONST(k_ref_teto,        1.00f, 255,190,200, 255, 52, 72, 255, 38, 55),
    REF_CONST(k_ref_lambda,      1.00f, 255,225,165, 255,145, 28, 255,120, 16),
    REF_CONST(k_ref_blessings,   1.00f, 255,195,235, 255, 42,135, 255, 35,110),
    REF_CONST(k_ref_foxhound,    0.95f, 255,235,170, 255,195, 48, 235,155, 20),
    REF_CONST(k_ref_neru,        1.00f, 255,250,185, 255,222, 30, 255,190, 15),
    REF_CONST(k_ref_gumi,        0.95f, 215,255,210,  72,255,108, 255,132, 32),
    REF_CONST(k_ref_kagamine,    1.00f, 255,248,180, 255,212, 42, 255,145, 24),
    REF_CONST(k_ref_aperture,    1.00f, 200,248,255,  55,195,255,  30,155,255),
    REF_CONST(k_ref_black_mesa,  1.00f, 255,218,175, 255,138, 45, 245, 95, 25),
    REF_CONST(k_ref_vault,       1.00f, 205,255,220,  72,245,165,  45,215,125),
    REF_CONST(k_ref_ranger_star, 1.00f, 255,235,175, 255,165, 52, 235, 95, 25),
    REF_CONST(k_ref_nerv,        1.00f, 255,195,195, 255, 48, 62, 225, 25, 40),
    REF_CONST(k_ref_triforce,    1.00f, 255,250,185, 255,222, 65, 245,185, 30)
};
#define REF_CONSTELLATION_COUNT ((int)(sizeof(k_ref_constellations) / sizeof(k_ref_constellations[0])))

#endif
