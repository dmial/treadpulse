#include "game_scene.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "pixel_font.h"

namespace screen {
namespace game {

namespace {

// Palette indexes.
enum : uint8_t {
    kHair = 1,
    kSkin,
    kEye,
    kShirt,
    kPants,
    kShoe,
    kYellow,
    kWhite,
    kSky,
    kStarLight,
    kStarBlue,
    kGrassLight,
    kGrassDark,
    kGrassLine,
    kDirt,
    kDirtDark,
    kDimDot,
    kBlack,
    kRain,  // kRainColors of them
};
constexpr int kRainColors = 7;
constexpr uint8_t kText = kStarLight;

constexpr int32_t kW = 200, kH = 120;  // the grid at scale 4
constexpr int32_t kGround = 100;  // the grass's top row
constexpr float kPi = 3.14159265f;

// The walker: 12 rows of head and body, then 4 of legs in one of two steps.
// h hair, s skin, k eye, g shirt, b trousers, o shoes, y yellow, w white.
constexpr const char* kTop[] = {"...hhhh...", "..hhhhhh..", "..hssssh..", "..skssks..", "..ssssss..", "...ssss...",
                                "..gggggg..", ".sggggggs.", ".sggggggs.", "..gggggg..", "..bbbbbb..", "..bb..bb.."};
constexpr const char* kLegsApart[] = {"..bb..bb..", ".bb....bb.", ".bb....bb.", "oo......oo"};
constexpr const char* kLegsTogether[] = {"...bbbb...", "...bbbb...", "...b..b...", "..oo..oo.."};
constexpr const char* kStar[] = {"...y...", "..yyy..", "yyyyyyy", ".yyyyy.", "..yyy..", ".yy.yy.", "yy...yy"};

uint8_t spriteColor(char c) {
    switch (c) {
        case 'h':
            return kHair;
        case 's':
            return kSkin;
        case 'k':
            return kEye;
        case 'g':
            return kShirt;
        case 'b':
            return kPants;
        case 'o':
            return kShoe;
        case 'y':
            return kYellow;
        case 'w':
            return kWhite;
        default:
            return PixelView::kClear;
    }
}

// `white`: every dot white, a sprite's flash as it appears.
template <size_t N>
void sprite(PixelView& v, const char* const (&rows)[N], int32_t x, int32_t y, bool white = false) {
    for (size_t r = 0; r < N; ++r) {
        for (int32_t c = 0; rows[r][c]; ++c) {
            const uint8_t color = spriteColor(rows[r][c]);
            if (color != PixelView::kClear) v.set(x + c, y + static_cast<int32_t>(r), white ? kWhite : color);
        }
    }
}

void walker(PixelView& v, int32_t x, int32_t y, bool apart) {
    sprite(v, kTop, x, y);
    if (apart) {
        sprite(v, kLegsApart, x, y + 12);
    } else {
        sprite(v, kLegsTogether, x, y + 12);
    }
}

// The same numbers every time for a seed (Park-Miller).
class Random {
   public:
    explicit Random(uint64_t seed) : s_(seed) {}
    double next() {
        s_ = s_ * 16807 % 2147483647;
        return static_cast<double>(s_) / 2147483647.0;
    }

   private:
    uint64_t s_;
};

struct Star {
    uint8_t x, y, phase, color;
};
struct Speck {
    uint8_t x, y;
};
struct Drop {
    uint8_t x;
    int8_t y;
    uint8_t size, color;
    float speed;  // grid pixels a second
};

const std::array<Star, 45>& stars() {
    static const std::array<Star, 45> a = [] {
        std::array<Star, 45> out{};
        Random r(3);
        for (Star& s : out) {
            s.x = static_cast<uint8_t>(r.next() * 200);
            s.y = static_cast<uint8_t>(r.next() * 92);
            s.phase = static_cast<uint8_t>(r.next() * 3);
            s.color = r.next() > 0.7 ? kStarBlue : kStarLight;
        }
        return out;
    }();
    return a;
}

const std::array<Speck, 60>& specks() {
    static const std::array<Speck, 60> a = [] {
        std::array<Speck, 60> out{};
        Random r(4);
        for (Speck& s : out) {
            s.x = static_cast<uint8_t>(r.next() * 200);
            s.y = static_cast<uint8_t>(104 + r.next() * 16);
        }
        return out;
    }();
    return a;
}

const std::array<Drop, 80>& rain() {
    static const std::array<Drop, 80> a = [] {
        std::array<Drop, 80> out{};
        Random r(9);
        for (size_t i = 0; i < out.size(); ++i) {
            Drop& d = out[i];
            d.x = static_cast<uint8_t>(r.next() * 200);
            d.y = static_cast<int8_t>(-static_cast<int>(r.next() * 70));
            d.speed = static_cast<float>(28 + r.next() * 34);
            d.size = r.next() > 0.6 ? 2 : 1;
            d.color = static_cast<uint8_t>(kRain + i % kRainColors);
        }
        return out;
    }();
    return a;
}

float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
float ease(float t) {
    t = clamp01(t);
    return t * t * (3 - 2 * t);
}
float lerp(float a, float b, float t) { return a + (b - a) * t; }

// The night sky with twinkling stars, a strip of grass, the ground.
void world(PixelView& v, float t) {
    v.clear(kSky);
    const int32_t tick = static_cast<int32_t>(std::floor(t * 4));
    for (const Star& s : stars()) {
        if ((tick + s.phase) % 3 != 0) v.set(s.x, s.y, s.color);
    }
    for (int32_t x = 0; x < kW; ++x) {
        const uint8_t c = (x >> 1) % 2 ? kGrassLight : kGrassDark;
        v.set(x, kGround, c);
        v.set(x, kGround + 1, c);
    }
    v.fill(0, kGround + 2, kW, 1, kGrassLine);
    v.fill(0, kGround + 3, kW, kH - kGround - 3, kDirt);
    for (const Speck& s : specks()) v.set(s.x, s.y, kDirtDark);
}

// Text whose letters stand on `baseline` (grid rows), with a black shadow.
void text(PixelView& v, int32_t centerX, int32_t baseline, const char* s, uint8_t color) {
    pixelfont::drawCentered(v, centerX, baseline - pixelfont::kGlyphH, s, color, kBlack);
}
void textLeft(PixelView& v, int32_t x, int32_t baseline, const char* s, uint8_t color) {
    pixelfont::draw(v, x, baseline - pixelfont::kGlyphH, s, color, kBlack);
}
void textRight(PixelView& v, int32_t right, int32_t baseline, const char* s, uint8_t color) {
    textLeft(v, right - pixelfont::width(s), baseline, s, color);
}

// "11 220": thousands apart by a space.
std::string spaced(uint32_t n) {
    std::string digits = std::to_string(n), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ' ';
        out += digits[i];
    }
    return out;
}

}  // namespace

void setPalette(PixelView& v) {
    v.setColor(kHair, 0x3b2a1a);
    v.setColor(kSkin, 0xf2c29b);
    v.setColor(kEye, 0x111111);
    v.setColor(kShirt, 0x4ade80);
    v.setColor(kPants, 0x3b82f6);
    v.setColor(kShoe, 0xf5f5f5);
    v.setColor(kYellow, 0xfacc15);
    v.setColor(kWhite, 0xffffff);
    v.setColor(kSky, 0x05070f);
    v.setColor(kStarLight, 0xe5e7eb);
    v.setColor(kStarBlue, 0x93c5fd);
    v.setColor(kGrassLight, 0x22c55e);
    v.setColor(kGrassDark, 0x16a34a);
    v.setColor(kGrassLine, 0x14532d);
    v.setColor(kDirt, 0x6b3f1d);
    v.setColor(kDirtDark, 0x4a2a12);
    v.setColor(kDimDot, 0x374151);
    v.setColor(kBlack, 0x000000);
    const uint32_t rainColors[kRainColors] = {0xfacc15, 0x67e8f9, 0xf472b6, 0x4ade80, 0xfb923c, 0xa78bfa, 0xffffff};
    for (int i = 0; i < kRainColors; ++i) v.setColor(static_cast<uint8_t>(kRain + i), rainColors[i]);
}

uint8_t black() { return kBlack; }

void drawDayStart(PixelView& v, float t, const Facts& f) {
    world(v, t);
    // Runs in from the left, then a jump.
    int32_t x = 95, y = 84;
    bool apart = false;
    const float run = (t - 0.3f) / 1.3f;
    if (run < 1) {
        x = static_cast<int32_t>(std::lround(-12 + 107 * clamp01(run)));
        apart = static_cast<int32_t>(std::floor(t / 0.12f)) % 2 != 0;
    } else {
        const float j = (t - 1.7f) / 0.4f;
        if (j > 0 && j < 1) {
            y = 84 - static_cast<int32_t>(std::lround(18 * std::sin(kPi * j)));
            apart = true;
        }
    }
    walker(v, x, y, apart);
    if (t > 1.9f && f.day > 0) {
        const std::string day = "DAY " + std::to_string(f.day);
        text(v, kW / 2, 38, day.c_str(), kYellow);
    }
    if (t > 2.3f && std::fmod(t, 0.4f) < 0.26f) text(v, kW / 2, 51, "START!", kWhite);
}

void drawGoal(PixelView& v, float t, const Facts& f) {
    world(v, t);
    if (t > 4.4f) {
        for (const Drop& d : rain()) {
            const int32_t y = static_cast<int32_t>(std::floor(d.y + d.speed * (t - 4.4f)));
            if (y < kGround - d.size && y > -2) v.fill(d.x, y, d.size, d.size, d.color);
        }
    }
    // Three stars light one after another, each with a white flash.
    const struct {
        int32_t x;
        float at;
    } starsAt[] = {{75, 3.6f}, {97, 3.9f}, {119, 4.2f}};
    for (const auto& s : starsAt) {
        if (t > s.at) {
            sprite(v, kStar, s.x, 70, t - s.at < 0.08f);
        } else {
            v.set(s.x + 3, 73, kDimDot);
        }
    }
    int32_t y = 84;
    bool apart = false;
    if (t > 4.4f) {
        const float j = std::fmod(t - 4.4f, 0.45f) / 0.45f;
        y = 84 - static_cast<int32_t>(std::lround(10 * std::sin(kPi * j)));
        apart = j > 0.1f && j < 0.9f;
    }
    walker(v, 30, y, apart);

    // LEVEL and COMPLETE drop in from above, two grid pixels at a time.
    auto drop = [t](float from, float to) {
        return static_cast<int32_t>(std::lround(lerp(-5, to, ease((t - from) / 0.5f)) / 2)) * 2;
    };
    text(v, kW / 2, drop(0.2f, 25), "LEVEL", kYellow);
    if (t > 0.5f) text(v, kW / 2, drop(0.5f, 37), "COMPLETE", kYellow);
    // Today's minutes, then steps, counting up.
    constexpr int32_t kLeft = 59, kRight = 141;
    if (t > 1.3f) {
        textLeft(v, kLeft, 53, "MINUTES", kText);
        const auto m = static_cast<uint32_t>(std::lround(f.minutes * clamp01((t - 1.3f) / 1.1f)));
        textRight(v, kRight, 53, std::to_string(m).c_str(), kWhite);
    }
    if (t > 2.5f) {
        textLeft(v, kLeft, 62, "STEPS", kText);
        const auto s = static_cast<uint32_t>(std::lround(f.steps * clamp01((t - 2.5f) / 0.9f)));
        textRight(v, kRight, 62, spaced(s).c_str(), kWhite);
    }
}

}  // namespace game
}  // namespace screen
