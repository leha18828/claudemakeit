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
    input.reserved.push_back({150.f, 60.f, 30.f, 30.f});

    Tags tags {9000, 1, 900, true};
    char const* names[] = {"hell", "fire", "ice", "neon"};
    for (int t = 0; t < 4; ++t) {
        Options options;
        options.theme = static_cast<Theme>(t);
        options.seed = 42;
        auto result = generate(input, options);
        assert(!result.items.empty() && !result.truncated);

        for (auto const& d : result.items) {
            assert(d.y >= 0.f && d.scaleX > 0.f && d.scaleY > 0.f);
            assert(belongsTo(d.x, d.y, input.targets, input.solids));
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
        assert(onBlock);
    }

    // выбор одного блока не трогает декор на соседнем
    std::vector<Box> one {{0, 90, 30, 30}};
    assert(belongsTo(15, 105, one, input.solids));
    assert(!belongsTo(45, 105, one, input.solids));

    Options limited;
    limited.limit = 10;
    auto cut = generate(input, limited);
    assert(cut.truncated && cut.items.size() == 10);
    assert(generate({}, {}).items.empty());
    std::puts("OK");
}
