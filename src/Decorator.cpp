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

// ID объектов GD. Размеры (в юнитах) нужны для точной расстановки.
namespace id {
    constexpr int Square = 211;  // сплошной квадрат 30x30, из него строится оформление
    constexpr int Glow = 503;    // градиент 30x20, яркий снизу
    constexpr int OrbMedium = 1886, OrbLarge = 1888;
    constexpr int FireLarge = 920, FireThin1 = 923, FireThin2 = 924, FlameSmall = 2034;
    constexpr int Smoke1 = 2029, Smoke2 = 2037;
    constexpr int FakeSpikeSmall = 1891, FakeSpikeTiny = 1892; // 20x19 и 12.5x12
    constexpr int ChainTall = 41, ChainSmall = 110;            // высота 69.5 и 34
    constexpr int CloudFadeBig = 48, CloudFadeSmall = 49, CloudMedium = 129;
    constexpr int Crystal1 = 3086, Crystal1Line = 3087, Crystal2 = 3088, Crystal2Line = 3089;
    constexpr int PulseCircle = 51, PulseDiamond = 53, PulseSquare = 148, PulseTriangle = 149;
    constexpr int GearSmall = 87; // 37.5x37.5
}

using Cell = std::pair<int, int>;

struct Span {
    float left, right, bottom, top;
    int layer, zLayer, zOrder;

    // клетка заполнена целиком
    bool full() const {
        return right - left > CELL - .5f && top - bottom > CELL - .5f;
    }
};

constexpr int MAX_CELLS_PER_BOX = 2000;
constexpr int REACH_UP = 4, REACH_DOWN = 2, REACH_SIDE = 1;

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
                std::max(box.x, cx * CELL),
                std::min(box.x + box.w, (cx + 1) * CELL),
                std::max(box.y, cy * CELL),
                std::min(box.y + box.h, (cy + 1) * CELL),
                box.layer, box.zLayer, box.zOrder,
            };
            auto [it, added] = map.emplace(Cell{cx, cy}, span);
            if (!added) {
                auto& s = it->second;
                s.left = std::min(s.left, span.left);
                s.right = std::max(s.right, span.right);
                s.bottom = std::min(s.bottom, span.bottom);
                s.top = std::max(s.top, span.top);
                s.layer = std::max(s.layer, span.layer);
                s.zLayer = std::max(s.zLayer, span.zLayer);
                s.zOrder = std::max(s.zOrder, span.zOrder);
            }
        });
    }
    return map;
}

struct Point {
    float x, y;
};

class Builder {
public:
    Builder(Input const& input, Options const& options)
        : m_options(options), m_rng(options.seed),
          m_solid(occupancy(input.solids)), m_target(occupancy(input.targets)),
          m_reserved(occupancy(input.reserved)) {}

    Result run() {
        // std::map упорядочен, поэтому один seed даёт один и тот же результат
        if (m_options.structure) {
            for (auto const& [cell, span] : m_target) base(cell, span);
            for (auto const& [cell, span] : m_target) panels(cell, span);
        }
        if (m_options.surroundings) {
            for (auto const& [cell, span] : m_target) surroundings(cell, span);
        }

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
    std::set<Cell> m_paneled, m_usedDetail, m_usedBack;
    std::vector<Deco> m_items;
    Span m_current {}; // блок, который сейчас декорируется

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

    // ---------- примитивы поверх блока ----------

    void over(int objectId, float x, float y, float rotation, float sx, float sy,
              Paint paint, int order, int priority) {
        m_items.push_back({objectId, x, y, rotation, sx, sy, paint,
            std::max(m_current.zLayer, 5), m_current.zOrder + order, priority, m_current.layer});
    }

    void rect(float x, float y, float w, float h, Paint paint, int order, int priority,
              float rotation = 0.f) {
        over(id::Square, x, y, rotation, w / CELL, h / CELL, paint, order, priority);
    }

    void line(Point a, Point b, float thickness, Paint paint, int order) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float angle = -std::atan2(dy, dx) * 180.f / 3.14159265f;
        rect((a.x + b.x) / 2, (a.y + b.y) / 2, std::hypot(dx, dy) + thickness * .6f,
            thickness, paint, order, 2, angle);
    }

    void diamond(float x, float y, float size, Paint paint, int order) {
        rect(x, y, size, size, paint, order, 2, 45.f);
    }

    void frame(float x, float y, float half, float thickness, Paint paint, int order) {
        rect(x, y + half, half * 2 + thickness, thickness, paint, order, 2);
        rect(x, y - half, half * 2 + thickness, thickness, paint, order, 2);
        rect(x - half, y, thickness, half * 2, paint, order, 2);
        rect(x + half, y, thickness, half * 2, paint, order, 2);
    }

    // ---------- заливка и контур ----------

    void base(Cell const& cell, Span const& s) {
        auto [cx, cy] = cell;
        if (m_reserved.count(cell)) return;
        m_current = s;
        float x = (s.left + s.right) / 2, y = (s.bottom + s.top) / 2;
        float w = s.right - s.left, h = s.top - s.bottom;
        rect(x, y, w + .3f, h + .3f, Paint::Fill, 1, 0);

        bool top = !isSolid(cx, cy + 1);
        bool bottom = cy > 0 && !isSolid(cx, cy - 1);
        bool left = !isSolid(cx - 1, cy);
        bool right = !isSolid(cx + 1, cy);

        // мягкий свет внутри блока от открытого края
        if (h >= 20.f) {
            if (top) over(id::Glow, x, s.top - 10.f, 180.f, w / CELL, 1.f, Paint::Glow, 6, 1);
            if (bottom) over(id::Glow, x, s.bottom + 10.f, 0.f, w / CELL, 1.f, Paint::Glow, 6, 1);
        }
        if (w >= 20.f) {
            if (left) over(id::Glow, s.left + 10.f, y, 90.f, h / CELL, 1.f, Paint::Glow, 6, 1);
            if (right) over(id::Glow, s.right - 10.f, y, 270.f, h / CELL, 1.f, Paint::Glow, 6, 1);
        }

        // яркий контур и тонкая вторая линия
        constexpr float EDGE = 2.5f, INSET = 5.f;
        float l2 = s.left + (left ? INSET : 0.f), r2 = s.right - (right ? INSET : 0.f);
        float b2 = s.bottom + (bottom ? INSET : 0.f), t2 = s.top - (top ? INSET : 0.f);
        if (top) {
            rect(x, s.top - EDGE / 2, w, EDGE, Paint::Outline, 8, 0);
            rect((l2 + r2) / 2, s.top - INSET, r2 - l2, 1.f, Paint::Light, 7, 1);
        }
        if (bottom) {
            rect(x, s.bottom + EDGE / 2, w, EDGE, Paint::Outline, 8, 0);
            rect((l2 + r2) / 2, s.bottom + INSET, r2 - l2, 1.f, Paint::Light, 7, 1);
        }
        if (left) {
            rect(s.left + EDGE / 2, y, EDGE, h, Paint::Outline, 8, 0);
            rect(s.left + INSET, (b2 + t2) / 2, 1.f, t2 - b2, Paint::Light, 7, 1);
        }
        if (right) {
            rect(s.right - EDGE / 2, y, EDGE, h, Paint::Outline, 8, 0);
            rect(s.right - INSET, (b2 + t2) / 2, 1.f, t2 - b2, Paint::Light, 7, 1);
        }

        // углы: наружные - квадратик, внутренние - заплатка контура
        auto corner = [&](bool sideX, bool sideY, int dx, int dy, float px, float py) {
            if (sideX && sideY) {
                rect(px - dx * 3.f, py - dy * 3.f, 6.f, 6.f, Paint::Light, 9, 1);
            } else if (!sideX && !sideY && cy + dy >= 0 && !isSolid(cx + dx, cy + dy)) {
                rect(px - dx * EDGE / 2, py - dy * EDGE / 2, EDGE, EDGE, Paint::Outline, 9, 0);
            }
        };
        corner(left, top, -1, 1, s.left, s.top);
        corner(right, top, 1, 1, s.right, s.top);
        corner(left, bottom, -1, -1, s.left, s.bottom);
        corner(right, bottom, 1, -1, s.right, s.bottom);

        // снежная шапка
        if (m_options.theme == Theme::Ice && top) {
            rect(x, s.top - 2.5f, w, 5.f, Paint::Light, 10, 1);
            for (int i = 0; i < 2; ++i) {
                float size = range(4.f, 7.f);
                diamond(s.left + w * (.25f + .5f * i) + range(-3.f, 3.f), s.top - 5.f,
                    std::min(size, w / 4), Paint::Light, 10);
            }
        }
    }

    // ---------- панели разного размера ----------

    bool panelFree(int cx, int cy, Span const& like) const {
        auto it = m_target.find({cx, cy});
        return it != m_target.end() && it->second.full() && it->second.layer == like.layer
            && !m_reserved.count({cx, cy}) && !m_paneled.count({cx, cy});
    }

    void panels(Cell const& cell, Span const& s) {
        auto [cx, cy] = cell;
        if (!panelFree(cx, cy, s)) return;
        m_current = s;

        int wide = 1, tall = 1;
        bool canRight = panelFree(cx + 1, cy, s), canUp = panelFree(cx, cy + 1, s);
        auto roll = m_rng() % 100;
        if (roll < 35 && canRight && canUp && panelFree(cx + 1, cy + 1, s)) wide = tall = 2;
        else if (roll < 60 && canRight) wide = 2;
        else if (roll < 80 && canUp) tall = 2;

        for (int i = 0; i < wide; ++i) {
            for (int j = 0; j < tall; ++j) m_paneled.insert({cx + i, cy + j});
        }

        float w = wide * CELL - 13.f, h = tall * CELL - 13.f;
        float x = cx * CELL + wide * CELL / 2, y = cy * CELL + tall * CELL / 2;
        rect(x, y, w, h, Paint::Panel, 2, 1);
        // фаска: свет сверху и слева, тень снизу и справа
        rect(x, y + h / 2 - .75f, w, 1.5f, Paint::Light, 3, 1);
        rect(x - w / 2 + .75f, y, 1.5f, h, Paint::Light, 3, 1);
        rect(x, y - h / 2 + .75f, w, 1.5f, Paint::Black, 3, 1);
        rect(x + w / 2 - .75f, y, 1.5f, h, Paint::Black, 3, 1);

        motif(x, y, std::min(w, h) / 2 - 3.f, wide, tall, w, h);
    }

    void motif(float x, float y, float r, int wide, int tall, float w, float h) {
        bool big = wide == 2 && tall == 2;
        if (!big && !chance(.55f)) {
            rivets(x, y, w, h);
            return;
        }
        if (big && m_options.theme != Theme::Ice && chance(.35f)) {
            frame(x, y, 18.f, 1.5f, Paint::Outline, 4);
            over(id::GearSmall, x, y, 0.f, .8f, .8f, Paint::Accent, 5, 2);
            rivets(x, y, w, h);
            return;
        }
        if (m_rng() % 3 == 0) { // ромб в ромбе
            diamond(x, y, r * 1.2f, Paint::Accent, 4);
            diamond(x, y, r * .75f, Paint::Fill, 5);
            diamond(x, y, r * .3f, Paint::Light, 6);
            return;
        }
        switch (m_options.theme) {
            case Theme::Hell: { // раскалённая трещина
                Point a {x - r, y + range(-r, r) * .6f};
                Point b {x - r * .3f, y + range(-r, r) * .6f};
                Point c {x + r * .25f, y + range(-r, r) * .6f};
                Point d {x + r, y + range(-r, r) * .6f};
                line(a, b, 2.f, Paint::Accent, 4);
                line(b, c, 2.6f, Paint::Accent, 4);
                line(c, d, 1.8f, Paint::Accent, 4);
                line(c, {c.x + r * .35f, y + (c.y > y ? -r : r) * .85f}, 1.4f, Paint::Accent, 4);
                break;
            }
            case Theme::Fire: // шевроны вверх
                for (int i = 0; i < 2; ++i) {
                    float base = y - r * .55f + i * r * .6f;
                    line({x - r * .8f, base}, {x, base + r * .55f}, 2.4f, Paint::Accent, 4);
                    line({x, base + r * .55f}, {x + r * .8f, base}, 2.4f, Paint::Accent, 4);
                }
                break;
            case Theme::Ice: // снежинка
                for (float angle : {0.f, 60.f, 120.f}) {
                    rect(x, y, r * 1.8f, 1.4f, Paint::Light, 4, 2, angle + 90.f);
                }
                diamond(x, y, r * .45f, Paint::Accent, 5);
                break;
            case Theme::Neon:
                if (m_rng() % 2 == 0) { // вложенные рамки
                    frame(x, y, r * .85f, 1.6f, Paint::Accent, 4);
                    frame(x, y, r * .4f, 1.6f, Paint::Outline, 5);
                } else { // дорожки схемы
                    Point a {x - r, y - r * .5f}, b {x - r * .2f, y - r * .5f};
                    Point c {x - r * .2f, y + r * .5f}, d {x + r, y + r * .5f};
                    line(a, b, 1.6f, Paint::Accent, 4);
                    line(b, c, 1.6f, Paint::Accent, 4);
                    line(c, d, 1.6f, Paint::Accent, 4);
                    diamond(a.x, a.y, 4.5f, Paint::Light, 5);
                    diamond(d.x, d.y, 4.5f, Paint::Light, 5);
                }
                break;
        }
    }

    void rivets(float x, float y, float w, float h) {
        for (int dx : {-1, 1}) {
            for (int dy : {-1, 1}) {
                rect(x + dx * (w / 2 - 4.f), y + dy * (h / 2 - 4.f), 2.5f, 2.5f, Paint::Light, 4, 2);
            }
        }
    }

    // ---------- вокруг структуры ----------

    bool freeForDetail(int cx, int cy) const {
        return cy >= 0 && !isSolid(cx, cy) && !m_reserved.count({cx, cy})
            && !m_usedDetail.count({cx, cy});
    }

    void around(int objectId, float x, float y, float rotation, float scale, Paint paint,
                int zLayer, int zOrder, int priority = 3) {
        if (y < 0.f) return;
        m_items.push_back({objectId, x, y, rotation, scale, scale, paint,
            zLayer, zOrder, priority, m_current.layer});
    }

    void surroundings(Cell const& cell, Span const& s) {
        auto [cx, cy] = cell;
        m_current = s;
        float x = (s.left + s.right) / 2, y = (s.bottom + s.top) / 2;
        float w = s.right - s.left, h = s.top - s.bottom;

        bool top = !isSolid(cx, cy + 1);
        bool bottom = cy > 0 && !isSolid(cx, cy - 1);

        auto pocket = [&](int nx, int ny) {
            int walls = isSolid(nx - 1, ny) + isSolid(nx + 1, ny) + isSolid(nx, ny - 1) + isSolid(nx, ny + 1);
            return walls >= 3;
        };

        auto halo = [&](float px, float py, float rotation, float length) {
            if (py < 0.f) return;
            m_items.push_back({id::Glow, px, py, rotation, length / CELL, 1.f, Paint::Glow,
                -1, 1, 3, m_current.layer});
        };
        if (top && !pocket(cx, cy + 1)) halo(x, s.top + 10.f, 0.f, w);
        if (bottom && !pocket(cx, cy - 1)) halo(x, s.bottom - 10.f, 180.f, w);
        if (!isSolid(cx - 1, cy) && !pocket(cx - 1, cy)) halo(s.left - 10.f, y, 270.f, h);
        if (!isSolid(cx + 1, cy) && !pocket(cx + 1, cy)) halo(s.right + 10.f, y, 90.f, h);

        if (top && freeForDetail(cx, cy + 1) && !pocket(cx, cy + 1)) above(cx, cy + 1, x, s.top);
        if (bottom && freeForDetail(cx, cy - 1) && !pocket(cx, cy - 1)) below(cx, cy - 1, x, s.bottom);
        if (top) background(cx, cy);
    }

    void above(int cx, int cy, float x, float surface) {
        auto flame = [&](float chanceOfIt, float min, float max, Paint paint) {
            if (!chance(chanceOfIt)) return;
            m_usedDetail.insert({cx, cy});
            int objectId = pick({id::FlameSmall, id::FireThin1, id::FireThin2});
            float height = objectId == id::FlameSmall ? 32.5f : objectId == id::FireThin1 ? 55.f : 50.5f;
            float scale = range(min, max);
            around(objectId, x + range(-6.f, 6.f), surface + height * scale / 2, 0.f, scale,
                paint, 1, 3);
        };
        switch (m_options.theme) {
            case Theme::Hell:
                flame(.22f, .45f, .65f, Paint::Accent);
                break;
            case Theme::Fire:
                flame(.6f, .5f, .9f, m_rng() % 2 ? Paint::Accent : Paint::Outline);
                if (chance(.25f)) { // искры
                    around(id::Square, x + range(-12.f, 12.f), surface + range(12.f, 28.f), 45.f,
                        .1f, Paint::Light, 1, 4);
                }
                break;
            case Theme::Ice:
                if (chance(.25f)) {
                    m_usedDetail.insert({cx, cy});
                    bool first = m_rng() % 2 == 0;
                    float scale = range(.6f, .9f);
                    float py = surface + (first ? 28.f : 22.5f) * scale / 2;
                    around(first ? id::Crystal1 : id::Crystal2, x, py, 0.f, scale, Paint::Main, 1, 3);
                    around(first ? id::Crystal1Line : id::Crystal2Line, x, py, 0.f, scale, Paint::Light, 1, 4);
                }
                break;
            case Theme::Neon:
                break; // верх чистый, чтобы не мешать игроку
        }
    }

    void below(int cx, int cy, float x, float surface) {
        switch (m_options.theme) {
            case Theme::Hell:
                if (chance(.14f) && freeForDetail(cx, cy - 1)) {
                    m_usedDetail.insert({cx, cy});
                    m_usedDetail.insert({cx, cy - 1});
                    around(id::ChainTall, x, surface - 34.75f, 0.f, 1.f, Paint::Main, -1, 2);
                } else if (chance(.14f)) {
                    around(id::ChainSmall, x, surface - 17.f, 0.f, 1.f, Paint::Main, -1, 2);
                } else if (chance(.5f)) {
                    fangs(x, surface, Paint::Main);
                }
                break;
            case Theme::Fire:
                if (chance(.25f)) {
                    float scale = range(.5f, .9f);
                    around(id::OrbMedium, x, surface - 10.f * scale - 3.f, 0.f, scale, Paint::Glow, -1, 2);
                }
                break;
            case Theme::Ice:
                if (chance(.7f)) fangs(x, surface, Paint::Accent);
                break;
            case Theme::Neon:
                break;
        }
    }

    // шипы-декорации вниз: клыки или сосульки
    void fangs(float x, float surface, Paint paint) {
        for (int side : {-1, 1}) {
            bool small = m_rng() % 2 == 0;
            float scale = range(.75f, 1.f);
            float height = (small ? 19.f : 12.f) * scale;
            around(small ? id::FakeSpikeSmall : id::FakeSpikeTiny, x + side * 7.5f,
                surface - height / 2, 180.f, scale, paint, 1, 2);
        }
    }

    void background(int cx, int cy) {
        int by = cy + 2 + static_cast<int>(m_rng() % (REACH_UP - 1));
        if (isSolid(cx, by) || m_usedBack.count({cx, by})) return;
        float x = cx * CELL + CELL / 2;
        float y = by * CELL + CELL / 2;
        auto put = [&](int objectId, float scale, Paint paint) {
            m_usedBack.insert({cx, by});
            around(objectId, x, y, 0.f, scale, paint, -3, 1, 4);
        };
        switch (m_options.theme) {
            case Theme::Hell:
                if (chance(.06f)) put(pick({id::Smoke1, id::Smoke2}), range(.8f, 1.3f), Paint::Main);
                break;
            case Theme::Fire:
                if (chance(.05f)) put(id::FireLarge, range(.6f, 1.f), Paint::Main);
                else if (chance(.05f)) put(id::OrbLarge, range(.8f, 1.4f), Paint::Glow);
                break;
            case Theme::Ice:
                if (chance(.07f)) {
                    put(pick({id::CloudFadeBig, id::CloudFadeSmall, id::CloudMedium}),
                        range(.8f, 1.3f), Paint::Accent);
                }
                break;
            case Theme::Neon:
                if (chance(.12f)) {
                    put(pick({id::PulseCircle, id::PulseDiamond, id::PulseSquare, id::PulseTriangle}),
                        range(.6f, 1.2f), m_rng() % 2 ? Paint::Main : Paint::Accent);
                }
                break;
        }
    }
};

bool inside(float x, float y, Box const& box) {
    constexpr float E = .5f;
    return x >= box.x - E && x <= box.x + box.w + E && y >= box.y - E && y <= box.y + box.h + E;
}

}

Palette paletteFor(Theme theme) {
    // порядок: декор, акцент, свечение, заливка, панель, свет, контур
    switch (theme) {
        case Theme::Hell:
            return {{40, 0, 0}, {65, 5, 5},
                {{20, 0, 0}, {255, 85, 0}, {95, 8, 0}, {24, 3, 3}, {52, 8, 7}, {140, 30, 18}, {255, 45, 10}},
                {false, true, true, false, false, false, false}};
        case Theme::Fire:
            return {{75, 22, 0}, {130, 45, 0},
                {{255, 90, 0}, {255, 160, 0}, {100, 38, 0}, {58, 16, 2}, {112, 34, 4}, {235, 115, 20}, {255, 205, 40}},
                {true, true, true, false, false, false, false}};
        case Theme::Ice:
            return {{10, 35, 80}, {30, 90, 160},
                {{150, 220, 255}, {185, 235, 255}, {22, 62, 110}, {22, 62, 120}, {48, 112, 180}, {190, 232, 255}, {240, 252, 255}},
                {false, false, true, false, false, false, false}};
        case Theme::Neon:
        default:
            return {{5, 0, 20}, {25, 0, 55},
                {{200, 0, 180}, {255, 0, 220}, {0, 62, 82}, {9, 2, 24}, {22, 6, 50}, {110, 60, 220}, {0, 245, 255}},
                {true, true, true, false, false, false, true}};
    }
}

Result generate(Input const& input, Options const& options) {
    return Builder(input, options).run();
}

bool belongsTo(float x, float y, std::vector<Box> const& targets, std::vector<Box> const& solids) {
    for (auto const& box : targets) {
        if (inside(x, y, box)) return true;
    }
    // декор на чужих блоках не трогаем
    for (auto const& box : solids) {
        if (inside(x, y, box)) return false;
    }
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
        int color = d.paint == Paint::Black ? BLACK_CHANNEL : tags.colorBase + static_cast<int>(d.paint);
        out << ",20," << d.layer + tags.layerOffset
            << ",21," << color << ",22," << color
            << ",24," << d.zLayer << ",25," << d.zOrder
            << ",57," << tags.group;
        if (d.scaleX == d.scaleY) out << ",32," << d.scaleX;
        else out << ",128," << d.scaleX << ",129," << d.scaleY;
        if (tags.highDetail) out << ",103,1";
        out << ",121,1;"; // no touch: декор не влияет на прохождение
    }
    return out.str();
}

}
