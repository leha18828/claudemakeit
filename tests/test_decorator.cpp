#include "../src/Decorator.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace autodeco;

int main(int argc, char** argv) {
    // структура для картинки: платформа 9x3 со ступенькой и отверстием, рядом полублок
    Input input;
    for (int cx = 0; cx < 9; ++cx) {
        for (int cy = 3; cy < 6; ++cy) {
            if (cx == 4 && cy == 4) continue;
            input.solids.push_back({cx * 30.f, cy * 30.f, 30.f, 30.f});
        }
    }
    for (int cx = 6; cx < 9; ++cx) input.solids.push_back({cx * 30.f, 180.f, 30.f, 30.f});
    input.solids.push_back({300.f, 105.f, 30.f, 15.f});
    input.targets = input.solids;
    using Kind = Shape::Kind;
    auto add = [&](Kind kind, float x, float y, float w, float h, float rot = 0, bool fx = false, bool fy = false) {
        Shape s; s.kind = kind; s.x = x; s.y = y; s.w = w; s.h = h;
        s.rotation = rot; s.flipX = fx; s.flipY = fy;
        input.shapes.push_back(s);
    };
    add(Kind::Slope, -15, 165, 30, 30);                 // "/" слева от платформы
    add(Kind::Slope, 330, 105, 60, 30, 0, true);        // широкий "\\"
    add(Kind::Slope, 285, 75, 30, 30, 0, false, true);  // потолочный
    add(Kind::Tilted, 330, 195, 30, 30, 30);
    add(Kind::Spike, 45, 195, 30, 30);
    add(Kind::Spike, 75, 75, 30, 30, 180);
    input.shapes.back().spike = Shape::Spikes::Full;
    add(Kind::Spike, 105, 186, 30, 13.5f);
    input.shapes.back().spike = Shape::Spikes::Half;
    add(Kind::Saw, 120, 90, 60, 60);  // пила, утопленная в платформу
    input.shapes.back().saw = 1;
    add(Kind::Saw, 300, 45, 83.5f, 83.5f);
    add(Kind::Saw, 210, 225, 40, 40);
    input.shapes.back().saw = 2;

    Tags tags {9000, 1, 900, true};
    char const* names[] = {"hell", "fire", "ice", "neon", "space"};
    for (int t = 0; t < 5; ++t) {
        Options options;
        options.theme = static_cast<Theme>(t);
        options.seed = 42;
        auto result = generate(input, options);
        assert(!result.items.empty() && !result.truncated);

        for (auto const& d : result.items) {
            assert(d.y >= 0.f && d.scaleX > 0.f && d.scaleY > 0.f);
            assert(belongsTo(d.x, d.y, input));
            assert(d.layer == 0);
            // оформление блоков лежит над блоками (T1, порядок выше)
            if (d.priority <= 1 && d.zLayer >= 5) assert(d.zOrder > 2);
        }

        auto text = toObjectString(result.items, tags);
        assert(text == toObjectString(generate(input, options).items, tags));
        assert(static_cast<std::size_t>(std::count(text.begin(), text.end(), ';')) == result.items.size());
        assert(text.find(",20,1,") != std::string::npos); // следующий слой редактора
        std::printf("%s: %zu objects for %zu blocks\n", names[t], result.items.size(), input.solids.size());
        if (argc > 1) std::ofstream(std::string(argv[1]) + "/" + names[t] + ".txt") << text;
    }

    Options only;
    only.surroundings = false;
    for (auto const& d : generate(input, only).items) {
        bool onBlock = false;
        for (auto const& b : input.solids) {
            onBlock |= d.x >= b.x - 1 && d.x <= b.x + b.w + 1 && d.y >= b.y - 1 && d.y <= b.y + b.h + 1;
        }
        for (auto const& s : input.shapes) {
            auto b = boundsOf(s);
            onBlock |= d.x >= b.x - 1 && d.x <= b.x + b.w + 1 && d.y >= b.y - 1 && d.y <= b.y + b.h + 1;
        }
        assert(onBlock);
    }

    // выбор одного блока не трогает декор на соседнем
    std::vector<Box> one {{0, 90, 30, 30}};
    Input pick; pick.solids = input.solids; pick.targets = one;
    assert(belongsTo(15, 105, pick));
    assert(!belongsTo(45, 105, pick));
    assert(toObjectString(generate(input, {}).items, tags).find("1,216,") != std::string::npos);
    assert(toObjectString(generate(input, {}).items, tags).find("1,1705,") != std::string::npos);

    Options limited;
    limited.limit = 10;
    auto cut = generate(input, limited);
    assert(cut.truncated && cut.items.size() == 10);
    assert(generate({}, {}).items.empty());
    std::puts("OK");
}
