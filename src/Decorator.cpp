#include "Decorator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <utility>

namespace autodeco {
namespace {

// ID объектов GD (декоративные, не шипы-убийцы и не пилы)
namespace id {
    constexpr int GlowMedium = 503, GlowLarge = 1011, OrbMedium = 1886, OrbLarge = 1888;
    constexpr int FireLarge = 920, FireThin1 = 923, FireThin2 = 924, FlameSmall = 2034;
    constexpr int Smoke1 = 2029, Smoke2 = 2037;
    constexpr int SpikeL = 18, SpikeM = 19, SpikeS = 20, SpikeXS = 21;
    constexpr int ChainTall = 41, ChainSmall = 110;
    constexpr int CloudFadeBig = 48, CloudFadeSmall = 49, CloudMedium = 129;
    constexpr int Crystal1 = 3086, Crystal1Line = 3087, Crystal2 = 3088, Crystal2Line = 3089;
    constexpr int PulseCircle = 51, PulseDiamond = 53, PulseSquare = 148, PulseTriangle = 149;
}

using Cell = std::pair<int, int>;

struct Span {
    float bottom, top;
};

constexpr int MAX_CELLS_PER_BOX = 2000;
// Насколько далеко (в клетках) от блока может оказаться декор
constexpr int REACH_UP = 4;
constexpr int REACH_DOWN = 2;
constexpr int REACH_SIDE = 1;

int cellOf(float v) {
    return static_cast<int>(std::floor(v / CELL));
}

template <class Fn>
void forEachCell(Box const& box, Fn&& fn) {
    // отступ в 1 юнит, чтобы блок не "залезал" в соседнюю клетку краем
    int x0 = cellOf(box.x + 1.f), x1 = cellOf(box.x + box.w - 1.f);
    int y0 = cellOf(box.y + 1.f), y1 = cellOf(box.y + box.h - 1.f);
    if (x1 < x0 || y1 < y0) return;
    if (static_cast<long long>(x1 - x0 + 1) * (y1 - y0 + 1) > MAX_CELLS_PER_BOX) return;
    for (int cx = x0; cx <= x1; ++cx) {
        for (int cy = y0; cy <= y1; ++cy) fn(cx, cy);
    }
}

std::map<Cell, Span> occupancy(std::vector<Box> const& boxes) {
    std::map<Cell, Span> map;
    for (auto const& box : boxes) {
        forEachCell(box, [&](int cx, int cy) {
            Span span {
                std::max(box.y, cy * CELL),
                std::min(box.y + box.h, (cy + 1) * CELL),
            };
            auto [it, added] = map.emplace(Cell{cx, cy}, span);
            if (!added) {
                it->second.bottom = std::min(it->second.bottom, span.bottom);
                it->second.top = std::max(it->second.top, span.top);
            }
        });
    }
    return map;
}

class Builder {
public:
    Builder(Input const& input, Options const& options)
        : m_options(options), m_rng(options.seed),
          m_solid(occupancy(input.solids)), m_target(occupancy(input.targets)),
          m_reserved(occupancy(input.reserved)) {}

    Result run() {
        // std::map упорядочен, поэтому один seed даёт один и тот же результат
        for (auto const& [cell, span] : m_target) decorate(cell, span);

        std::stable_sort(m_items.begin(), m_items.end(), [](Deco const& a, Deco const& b) {
            return a.priority < b.priority;
        });
        Result result;
        result.truncated = m_items.size() > m_options.limit;
        if (result.truncated) m_items.resize(m_options.limit);
        result.items = std::move(m_items);
        return result;
    }

private:
    Options m_options;
    std::mt19937 m_rng;
    std::map<Cell, Span> m_solid, m_target, m_reserved;
    std::set<Cell> m_usedDetail, m_usedBack;
    std::vector<Deco> m_items;

    bool chance(float base) {
        float roll = static_cast<float>(m_rng() % 10000) / 10000.f;
        return roll < std::min(1.f, base * m_options.density);
    }

    int pick(std::initializer_list<int> list) {
        return *(list.begin() + m_rng() % list.size());
    }

    float range(float a, float b) {
        return a + (b - a) * static_cast<float>(m_rng() % 1000) / 999.f;
    }

    bool isSolid(int cx, int cy) const {
        return m_solid.count({cx, cy}) != 0;
    }

    // Клетка свободна, не под землёй и ещё не занята деталью
    bool freeForDetail(int cx, int cy) const {
        return cy >= 0 && !isSolid(cx, cy) && !m_reserved.count({cx, cy})
            && !m_usedDetail.count({cx, cy});
    }

    void glow(int glowId, float x, float y, float rotation) {
        if (y < 0.f) return;
        m_items.push_back({glowId, x, y, rotation, 1.f, Paint::Glow, -1, 1, 0});
    }

    void detail(int cx, int cy, Deco deco) {
        m_usedDetail.insert({cx, cy});
        deco.priority = 1;
        m_items.push_back(deco);
    }

    void back(int cx, int cy, Deco deco) {
        if (cy < 0 || isSolid(cx, cy) || !m_usedBack.insert({cx, cy}).second) return;
        deco.priority = 2;
        m_items.push_back(deco);
    }

    void decorate(Cell const& cell, Span const& span) {
        auto [cx, cy] = cell;
        float x = cx * CELL + CELL / 2;
        float y = cy * CELL + CELL / 2;

        bool top = !isSolid(cx, cy + 1);
        bool bottom = cy > 0 && !isSolid(cx, cy - 1);
        bool left = !isSolid(cx - 1, cy);
        bool right = !isSolid(cx + 1, cy);

        int edgeGlow = m_options.theme == Theme::Neon || m_options.theme == Theme::Hell
            ? id::GlowLarge : id::GlowMedium;

        // свечение по всем открытым краям (поворот по часовой стрелке)
        if (top) glow(edgeGlow, x, span.top + CELL / 2, 0.f);
        if (bottom) glow(edgeGlow, x, span.bottom - CELL / 2, 180.f);
        if (left) glow(edgeGlow, x - CELL, y, 270.f);
        if (right) glow(edgeGlow, x + CELL, y, 90.f);

        if (top && freeForDetail(cx, cy + 1)) topDetail(cx, cy + 1, x, span.top);
        if (bottom && freeForDetail(cx, cy - 1)) bottomDetail(cx, cy - 1, x, span.bottom);
        if (top) background(cx, cy);
    }

    void topDetail(int cx, int cy, float x, float surface) {
        float y = surface + CELL / 2;
        switch (m_options.theme) {
            case Theme::Hell:
                if (chance(.30f)) {
                    detail(cx, cy, {pick({id::FireThin1, id::FireThin2}), x, y, 0.f,
                        range(.7f, 1.f), Paint::Accent, 1, 3, 1});
                }
                break;
            case Theme::Fire:
                if (chance(.65f)) {
                    detail(cx, cy, {pick({id::FlameSmall, id::FireThin1, id::FireThin2}), x, y, 0.f,
                        range(.8f, 1.15f), chance(.5f) ? Paint::Main : Paint::Accent, 1, 3, 1});
                }
                break;
            case Theme::Ice:
                if (chance(.30f)) {
                    // у кристалла две части: основа и обводка
                    bool first = m_rng() % 2 == 0;
                    float scale = range(.6f, .9f);
                    detail(cx, cy, {first ? id::Crystal1 : id::Crystal2, x, y, 0.f,
                        scale, Paint::Main, 1, 3, 1});
                    detail(cx, cy, {first ? id::Crystal1Line : id::Crystal2Line, x, y, 0.f,
                        scale, Paint::Accent, 1, 4, 1});
                }
                break;
            case Theme::Neon:
                break; // в неоне верх блоков чистый, чтобы не мешать игроку
        }
    }

    void bottomDetail(int cx, int cy, float x, float surface) {
        float y = surface - CELL / 2;
        switch (m_options.theme) {
            case Theme::Hell:
                if (chance(.20f) && freeForDetail(cx, cy - 1)) {
                    detail(cx, cy, {pick({id::ChainTall, id::ChainSmall}), x, y, 0.f,
                        1.f, Paint::Main, -1, 2, 1});
                } else if (chance(.55f)) {
                    detail(cx, cy, {pick({id::SpikeL, id::SpikeM, id::SpikeS, id::SpikeXS}), x, y, 180.f,
                        1.f, Paint::Main, 1, 2, 1});
                }
                break;
            case Theme::Fire:
                if (chance(.30f)) {
                    detail(cx, cy, {id::OrbMedium, x, y, 0.f, range(.6f, 1.f), Paint::Glow, -1, 2, 1});
                }
                break;
            case Theme::Ice:
                if (chance(.60f)) { // сосульки
                    detail(cx, cy, {pick({id::SpikeM, id::SpikeS, id::SpikeXS}), x, y, 180.f,
                        1.f, Paint::Main, 1, 2, 1});
                }
                break;
            case Theme::Neon:
                break;
        }
    }

    void background(int cx, int cy) {
        int bx = cx;
        int by = cy + 2 + static_cast<int>(m_rng() % (REACH_UP - 1));
        float x = bx * CELL + CELL / 2;
        float y = by * CELL + CELL / 2;
        switch (m_options.theme) {
            case Theme::Hell:
                if (chance(.07f)) {
                    back(bx, by, {pick({id::Smoke1, id::Smoke2}), x, y, 0.f,
                        range(1.f, 1.6f), Paint::Main, -3, 1, 2});
                }
                break;
            case Theme::Fire:
                if (chance(.06f)) {
                    back(bx, by, {id::FireLarge, x, y, 0.f, range(.6f, 1.f), Paint::Main, -3, 1, 2});
                } else if (chance(.05f)) {
                    back(bx, by, {id::OrbLarge, x, y, 0.f, range(.8f, 1.4f), Paint::Glow, -3, 1, 2});
                }
                break;
            case Theme::Ice:
                if (chance(.09f)) {
                    back(bx, by, {pick({id::CloudFadeBig, id::CloudFadeSmall, id::CloudMedium}), x, y, 0.f,
                        range(.8f, 1.4f), Paint::Accent, -3, 1, 2});
                }
                break;
            case Theme::Neon:
                if (chance(.12f)) {
                    back(bx, by, {pick({id::PulseCircle, id::PulseDiamond, id::PulseSquare, id::PulseTriangle}),
                        x, y, 0.f, range(.6f, 1.2f), chance(.5f) ? Paint::Main : Paint::Accent, -3, 1, 2});
                }
                break;
        }
    }
};

}

Palette paletteFor(Theme theme) {
    switch (theme) {
        case Theme::Hell:
            return {{40, 0, 0}, {65, 5, 5},
                {{25, 0, 0}, {255, 60, 0}, {200, 0, 0}}, {false, true, true}};
        case Theme::Fire:
            return {{75, 22, 0}, {130, 45, 0},
                {{255, 90, 0}, {255, 200, 30}, {255, 120, 0}}, {true, true, true}};
        case Theme::Ice:
            return {{10, 35, 80}, {30, 90, 160},
                {{150, 220, 255}, {255, 255, 255}, {70, 190, 255}}, {false, true, true}};
        case Theme::Neon:
        default:
            return {{5, 0, 20}, {25, 0, 55},
                {{255, 0, 220}, {140, 80, 255}, {0, 240, 255}}, {true, true, true}};
    }
}

Result generate(Input const& input, Options const& options) {
    return Builder(input, options).run();
}

bool inFootprint(float x, float y, std::vector<Box> const& targets) {
    int px = cellOf(x), py = cellOf(y);
    for (auto const& box : targets) {
        if (px >= cellOf(box.x + 1.f) - REACH_SIDE
            && px <= cellOf(box.x + box.w - 1.f) + REACH_SIDE
            && py >= cellOf(box.y + 1.f) - REACH_DOWN
            && py <= cellOf(box.y + box.h - 1.f) + REACH_UP) {
            return true;
        }
    }
    return false;
}

std::string toObjectString(std::vector<Deco> const& items, Tags const& tags) {
    std::ostringstream out;
    out.imbue(std::locale::classic()); // точка в дробях при любой локали
    for (auto const& d : items) {
        out << "1," << d.id << ",2," << d.x << ",3," << d.y;
        if (d.rotation != 0.f) out << ",6," << d.rotation;
        int color = tags.colorBase + static_cast<int>(d.paint);
        out << ",20," << tags.editorLayer
            << ",21," << color << ",22," << color
            << ",24," << d.zLayer << ",25," << d.zOrder
            << ",32," << d.scale
            << ",57," << tags.group;
        if (tags.highDetail) out << ",103,1";
        out << ",121,1;"; // no touch: декор не влияет на прохождение
    }
    return out.str();
}

}
