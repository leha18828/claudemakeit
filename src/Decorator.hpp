#pragma once

// Генератор декора. Не зависит от Geode: принимает прямоугольники объектов,
// отдаёт список декораций. Координаты - как в строке уровня (земля = y 0).

#include <cstdint>
#include <string>
#include <vector>

namespace autodeco {

constexpr float CELL = 30.f;

struct Box {
    float x, y, w, h; // левый нижний угол и размер
};

enum class Theme { Hell, Fire, Ice, Neon };

// Три цветовых канала, которыми красится декор
enum class Paint { Main = 0, Accent = 1, Glow = 2 };

struct Rgb {
    std::uint8_t r, g, b;
};

struct Palette {
    Rgb background;
    Rgb ground;
    Rgb paint[3];
    bool blending[3];
};

struct Deco {
    int id;
    float x, y;
    float rotation;
    float scale;
    Paint paint;
    int zLayer;   // -3 = B4, -1 = B3, 1 = B2, 3 = B1
    int zOrder;
    int priority; // 0 - свечение, 1 - детали, 2 - фон
};

struct Input {
    std::vector<Box> solids;   // все твёрдые блоки уровня
    std::vector<Box> targets;  // блоки, которые декорируем
    std::vector<Box> reserved; // шипы, орбы, порталы: детали на них не ставим
};

struct Options {
    Theme theme = Theme::Hell;
    float density = 1.f;
    std::uint32_t seed = 1;
    std::size_t limit = 6000;
};

struct Result {
    std::vector<Deco> items;
    bool truncated = false;
};

Palette paletteFor(Theme theme);

Result generate(Input const& input, Options const& options);

// Попадает ли точка в область, куда генератор мог поставить декор для targets
bool inFootprint(float x, float y, std::vector<Box> const& targets);

struct Tags {
    int group;       // группа-метка, по ней декор потом удаляется
    int editorLayer;
    int colorBase;   // каналы colorBase, +1, +2
    bool highDetail;
};

// Строка объектов в формате уровня GD
std::string toObjectString(std::vector<Deco> const& items, Tags const& tags);

}
