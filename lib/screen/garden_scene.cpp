#include "garden_scene.h"

#include <algorithm>
#include <cmath>

namespace screen {
namespace garden {

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kSkyShades = 24;

// Palette indexes.
enum : uint8_t {
    kSky = 1,  // kSkyShades of them, top to horizon
    kSoil = kSky + kSkyShades,
    kSoilEdge,
    kMound,
    kStem,
    kLeaf,
    kHeart,
    kBud,
    kPetal,  // kPetalColors of them
    kGold = kPetal + 6,
    kSeed,
    kDirt,
    kPollen,  // 4 of them
    kGlow = kPollen + 4,
    kBlack,
};
constexpr int kPetalColors = 6;

static_assert(kBlack < PixelView::kColors, "the garden's colors fit the palette");

struct Stop {
    float at;
    uint32_t rgb;
};
// The sky, top to horizon: dawn for the day's start, a golden evening for the goal.
constexpr Stop kDawn[] = {{0.0f, 0x0b1d2a}, {0.6f, 0x134e4a}, {1.0f, 0x5b8a7a}};
constexpr Stop kEvening[] = {{0.0f, 0x1e1b4b}, {0.55f, 0x7c2d12}, {1.0f, 0xf59e0b}};

uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int shift : {16, 8, 0}) {
        const float ca = static_cast<float>((a >> shift) & 0xff), cb = static_cast<float>((b >> shift) & 0xff);
        out |= static_cast<uint32_t>(std::lround(ca + (cb - ca) * t)) << shift;
    }
    return out;
}

template <size_t N>
uint32_t gradient(const Stop (&stops)[N], float f) {
    for (size_t i = 1; i < N; ++i) {
        if (f <= stops[i].at) {
            return mix(stops[i - 1].rgb, stops[i].rgb, (f - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
        }
    }
    return stops[N - 1].rgb;
}

// Ordered dithering: a threshold in [0, 1) for each grid pixel, so two
// neighbouring shades blend into the ones between them.
float bayer(int32_t gx, int32_t gy) {
    static constexpr uint8_t m[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    return (m[gy & 3][gx & 3] + 0.5f) / 16.0f;
}

float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
float ease(float t) {
    t = clamp01(t);
    return t * t * (3 - 2 * t);
}
float lerp(float a, float b, float t) { return a + (b - a) * t; }
float backOut(float t) {
    t = clamp01(t);
    constexpr float s = 2.2f;
    return 1 + (s + 1) * std::pow(t - 1, 3.0f) + s * std::pow(t - 1, 2.0f);
}

// ---------------------------------------------------------------- shapes in screen pixels

// The grid pixels whose centres fall in [x1, x2] x [y1, y2] (screen pixels).
struct Span {
    int32_t gx1, gy1, gx2, gy2;
};
Span span(const PixelView& v, float x1, float y1, float x2, float y2) {
    return {std::max<int32_t>(0, static_cast<int32_t>(std::floor(x1 / kScale))),
            std::max<int32_t>(0, static_cast<int32_t>(std::floor(y1 / kScale))),
            std::min<int32_t>(v.width() - 1, static_cast<int32_t>(std::ceil(x2 / kScale))),
            std::min<int32_t>(v.height() - 1, static_cast<int32_t>(std::ceil(y2 / kScale)))};
}
float centre(int32_t g) { return static_cast<float>(g * kScale) + kScale / 2.0f; }

// An ellipse with radii rx, ry turned by `rot` (radians, clockwise on
// screen); at least one grid pixel, however small.
void ellipse(PixelView& v, float cx, float cy, float rx, float ry, float rot, uint8_t color, bool upperHalf = false) {
    rx = std::max(rx, 1.0f);
    ry = std::max(ry, 1.0f);
    const float r = std::max(rx, ry), cs = std::cos(rot), sn = std::sin(rot);
    const Span s = span(v, cx - r, cy - r, cx + r, cy + r);
    bool any = false;
    for (int32_t gy = s.gy1; gy <= s.gy2; ++gy) {
        for (int32_t gx = s.gx1; gx <= s.gx2; ++gx) {
            const float px = centre(gx) - cx, py = centre(gy) - cy;
            if (upperHalf && py > 0) continue;
            const float u = px * cs + py * sn, w = -px * sn + py * cs;
            if (u * u / (rx * rx) + w * w / (ry * ry) <= 1) {
                v.set(gx, gy, color);
                any = true;
            }
        }
    }
    if (!any && !upperHalf) v.set(static_cast<int32_t>(cx / kScale), static_cast<int32_t>(cy / kScale), color);
}

void disc(PixelView& v, float cx, float cy, float r, uint8_t color) { ellipse(v, cx, cy, r, r, 0, color); }

// A quadratic curve `width` wide.
void curve(PixelView& v, float x0, float y0, float cx, float cy, float x1, float y1, float width, uint8_t color) {
    const float length = std::hypot(cx - x0, cy - y0) + std::hypot(x1 - cx, y1 - cy);
    const int steps = std::max(2, static_cast<int>(length / 1.5f));
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps, a = (1 - t) * (1 - t), b = 2 * (1 - t) * t, c = t * t;
        disc(v, a * x0 + b * cx + c * x1, a * y0 + b * cy + c * y1, width / 2, color);
    }
}

// ---------------------------------------------------------------- the garden

float flowerHeight(float minutes) { return 40 + std::min(minutes, 200.0f) / 160 * 100; }

struct Top {
    float x, y;
};
Top stemTop(float x, float h, float sway) { return {x + sway * h, kGround - h * std::cos(sway * 0.5f)}; }

// A stem `h` tall leaning by `sway`, with leaves (`leaf`: their size), then a
// flower opened `bloom` (0 none) or a bud `bud` (0 none) in `petal`.
void flower(PixelView& v, float x, float h, uint8_t petal, float sway, float leaf, float bloom, float bud = 0) {
    const Top top = stemTop(x, h, sway);
    curve(v, x, kGround, x + sway * h * 0.2f, kGround - h * 0.55f, top.x, top.y, 3, kStem);
    if (leaf > 0) {
        const float lx = x + sway * h * 0.12f, ly = kGround - h * 0.4f;
        for (const float side : {-1.0f, 1.0f}) {
            const float rot = -side * 0.5f + sway, d = side * 7 * leaf;
            ellipse(v, lx + d * std::cos(rot), ly + d * std::sin(rot), 8 * leaf, 3.5f * leaf, rot, kLeaf);
        }
    }
    const float turn = sway * 2;
    if (bloom > 0) {
        for (int k = 1; k <= 6; ++k) {
            const float rot = turn + k * kPi / 3, d = -8 * bloom;
            ellipse(v, top.x - d * std::sin(rot), top.y + d * std::cos(rot), 4.5f * bloom, 8 * bloom, rot, petal);
        }
        disc(v, top.x, top.y, 4 * bloom, kHeart);
    } else if (bud > 0) {
        const float d1 = -3 * bud, d2 = -5 * bud;
        ellipse(v, top.x - d1 * std::sin(turn), top.y + d1 * std::cos(turn), 3.5f * bud, 6 * bud, turn, kBud);
        ellipse(v, top.x - d2 * std::sin(turn), top.y + d2 * std::cos(turn), 2 * bud, 3 * bud, turn, petal);
    }
}

// The sky in shades of the palette, dithered between them; the soil.
void bed(PixelView& v, float t, float wind, const Facts& f) {
    const int32_t groundRow = static_cast<int32_t>(kGround / kScale);
    for (int32_t gy = 0; gy < groundRow; ++gy) {
        const float shade = centre(gy) / kGround * (kSkyShades - 1);
        const int base = static_cast<int>(shade);
        const float frac = shade - static_cast<float>(base);
        for (int32_t gx = 0; gx < v.width(); ++gx) {
            const int k = std::min(base + (frac > bayer(gx, gy) ? 1 : 0), kSkyShades - 1);
            v.set(gx, gy, static_cast<uint8_t>(kSky + k));
        }
    }
    v.fill(0, groundRow, v.width(), 2, kSoilEdge);
    v.fill(0, groundRow + 2, v.width(), v.height() - groundRow - 2, kSoil);
    for (int i = 0; i < kPastDays; ++i) {
        const Day& d = f.past[i];
        if (!d.tracked) continue;
        const float x = placeX(i), sway = wind * std::sin(t * 1.6f + i * 0.7f);
        if (d.minutes == 0) {
            ellipse(v, x, kGround + 1, 12, 5, 0, kMound, true);
        } else if (!d.onGoal) {
            flower(v, x, 26, kPetal, sway, 0.7f, 0);
        } else {
            flower(v, x, flowerHeight(d.minutes), static_cast<uint8_t>(kPetal + i % kPetalColors), sway, 1, 1);
        }
    }
}

}  // namespace

float placeX(int i) { return 40 + (static_cast<float>(i) + 0.5f) * (720.0f / kPlaces); }

void setPalette(PixelView& v, celebrate::Moment moment) {
    const bool dawn = moment == celebrate::Moment::DayStart;
    for (int k = 0; k < kSkyShades; ++k) {
        const float f = static_cast<float>(k) / (kSkyShades - 1);
        v.setColor(static_cast<uint8_t>(kSky + k), dawn ? gradient(kDawn, f) : gradient(kEvening, f));
    }
    v.setColor(kSoil, 0x2a1b12);
    v.setColor(kSoilEdge, 0x3d2817);
    v.setColor(kMound, 0x4a2f1b);
    v.setColor(kStem, 0x22c55e);
    v.setColor(kLeaf, 0x16a34a);
    v.setColor(kHeart, 0xfde68a);
    v.setColor(kBud, 0x65a30d);
    const uint32_t petals[kPetalColors] = {0x67e8f9, 0x60a5fa, 0xf472b6, 0xfb923c, 0xa78bfa, 0xf87171};
    for (int i = 0; i < kPetalColors; ++i) v.setColor(static_cast<uint8_t>(kPetal + i), petals[i]);
    v.setColor(kGold, 0xfacc15);
    v.setColor(kSeed, 0xa16207);
    v.setColor(kDirt, 0x5b3a22);
    const uint32_t pollen[4] = {0xfde68a, 0xffffff, 0xfacc15, 0xfbcfe8};
    for (int i = 0; i < 4; ++i) v.setColor(static_cast<uint8_t>(kPollen + i), pollen[i]);
    // The glow: the gold light half over the evening sky where the flower opens.
    v.setColor(kGlow, mix(gradient(kEvening, 0.62f), 0xfde68a, 0.5f));
    v.setColor(kBlack, 0x000000);
}

uint8_t black() { return kBlack; }

void drawDayStart(PixelView& v, float t, const Facts& f) {
    bed(v, t, 0.06f, f);
    const float x = placeX(kPlaces - 1);
    // The seed falls on today's place and bounces.
    if (t > 0.7f && t < 1.6f) {
        const float p = clamp01((t - 0.7f) / 0.7f);
        const float y = t < 1.4f ? lerp(40, kGround - 3, p * p) : kGround - 3 - 6 * std::sin(kPi * (t - 1.4f) / 0.2f);
        ellipse(v, x, y, 4, 3, 0.4f, kSeed);
    }
    // Soil flies up where it lands.
    if (t > 1.4f && t < 2.2f) {
        const float tt = t - 1.4f;
        for (int k = 0; k < 6; ++k) {
            const float vx = (static_cast<float>(k) - 2.5f) * 22;
            const float px = x + vx * tt - 1, py = kGround - 60 * tt + 140 * tt * tt - 1;
            const Span s = span(v, px, py, px + 3, py + 3);
            v.fill(s.gx1, s.gy1, s.gx2 - s.gx1 + 1, s.gy2 - s.gy1 + 1, kDirt);
        }
    }
    // And sprouts.
    if (t > 1.7f) {
        const float g = ease((t - 1.7f) / 0.8f);
        flower(v, x, 6 + 14 * g, kGold, 0.04f * std::sin(t * 1.6f), g * 0.6f, 0);
    }
}

void drawGoal(PixelView& v, float t, const Facts& f) {
    const float gust = 0.06f + 0.16f * std::sin(kPi * clamp01((t - 2.8f) / 2.0f));
    bed(v, t, gust, f);
    const float x = placeX(kPlaces - 1);
    const float full = flowerHeight(std::max<float>(f.todayMinutes, 120));
    const float grow = ease((t - 0.8f) / 1.8f), h = lerp(20, full, grow);
    const float sway = gust * 0.6f * std::sin(t * 1.6f + 9);
    const float bloom = t < 2.7f ? 0 : backOut((t - 2.7f) / 0.6f) * 1.25f;
    const Top top = stemTop(x, h, sway);
    if (bloom > 0) {
        // A glow around the opening flower: gold dots, thinner further out.
        const float r = 60;
        const Span s = span(v, top.x - r, top.y - r, top.x + r, top.y + r);
        for (int32_t gy = s.gy1; gy <= s.gy2; ++gy) {
            for (int32_t gx = s.gx1; gx <= s.gx2; ++gx) {
                const float d = std::hypot(centre(gx) - top.x, centre(gy) - top.y);
                if (d < r && centre(gy) < kGround && 0.9f * (1 - d / r) > bayer(gx, gy)) v.set(gx, gy, kGlow);
            }
        }
    }
    flower(v, x, h, kGold, sway, lerp(0.6f, 1, grow), bloom, clamp01((t - 2.1f) / 0.5f));
    // Pollen rises from it, flickering out.
    if (t > 2.7f) {
        static const struct Grain {
            float vx, vy, size, phase, life;
            uint8_t color;
        }* grains = [] {
            static Grain g[46];
            uint64_t seed = 21;
            auto rnd = [&seed] { return static_cast<float>(seed = seed * 16807 % 2147483647) / 2147483647.0f; };
            for (int i = 0; i < 46; ++i) {
                g[i].vx = (rnd() - 0.5f) * 70;
                g[i].vy = -30 - rnd() * 60;
                g[i].size = 1.5f + rnd() * 2.5f;
                g[i].color = static_cast<uint8_t>(kPollen + i % 4);
                g[i].phase = rnd() * 6.28f;
                g[i].life = 2.2f + rnd() * 1.2f;
            }
            return g;
        }();
        const float tt = t - 2.7f;
        for (int i = 0; i < 46; ++i) {
            const Grain& p = grains[i];
            if (tt > p.life) continue;
            const float alpha = (1 - tt / p.life) * (0.6f + 0.4f * std::sin(tt * 9 + p.phase));
            if (alpha < 0.3f) continue;
            disc(v, top.x + p.vx * tt + 10 * std::sin(tt * 2 + p.phase), top.y + p.vy * tt, p.size, p.color);
        }
    }
}

}  // namespace garden
}  // namespace screen
