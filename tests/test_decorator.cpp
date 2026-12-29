#include "../src/Decorator.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>

using namespace autodeco;

int main() {
    // платформа из 40 блоков на высоте 3 клетки, под ней шип
    Input input;
    for (int i = 0; i < 40; ++i) input.solids.push_back({i * 30.f, 90.f, 30.f, 30.f});
    input.targets = input.solids;
    input.reserved.push_back({150.f, 60.f, 30.f, 30.f});

    Tags tags {9000, 99, 950, true};
    for (auto theme : {Theme::Hell, Theme::Fire, Theme::Ice, Theme::Neon}) {
        Options options;
        options.theme = theme;
        options.seed = 42;
        auto result = generate(input, options);
        assert(!result.items.empty() && !result.truncated);

        for (auto const& d : result.items) {
            assert(d.y >= 0.f);
            assert(inFootprint(d.x, d.y, input.targets));
            // детали и фон не внутри блоков
            if (d.priority > 0) assert(d.y < 90.f || d.y > 120.f);
            // детали не на шипе
            if (d.priority == 1) assert(!(d.x == 165.f && d.y == 75.f));
        }

        auto again = generate(input, options);
        assert(toObjectString(again.items, tags) == toObjectString(result.items, tags));

        auto text = toObjectString(result.items, tags);
        assert(static_cast<std::size_t>(std::count(text.begin(), text.end(), ';')) == result.items.size());
        std::printf("theme %d: %zu objects\n", static_cast<int>(theme), result.items.size());
    }

    Options limited;
    limited.limit = 10;
    auto cut = generate(input, limited);
    assert(cut.truncated && cut.items.size() == 10);

    // пустой вход
    assert(generate({}, {}).items.empty());

    Options sample;
    sample.seed = 7;
    auto items = generate(input, sample).items;
    items.resize(2);
    std::puts(toObjectString(items, tags).c_str());
    std::puts("OK");
}
