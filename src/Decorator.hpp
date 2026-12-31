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
    int layer = 0;    // слой редактора, на котором стоит блок
    int zLayer = 5;   // z-слой блока (5 = T1)
    int zOrder = 2;
};

enum class Theme { Hell, Fire, Ice, Neon, Space };

// Семь цветовых каналов (ID цвета = первый ID темы + номер)
enum class Paint {
    Main = 0, Accent = 1, Glow = 2, Fill = 3, Panel = 4, Light = 5, Outline = 6,
    Black = 7, // встроенный чёрный канал игры, свой ID не занимает
};
constexpr int PAINT_COUNT = 7;
constexpr int THEME_STEP = 10; // у каждой темы свой десяток ID
constexpr int BLACK_CHANNEL = 1010;

struct Rgb {
    std::uint8_t r, g, b;
};

struct Palette {
    Rgb background;
    Rgb ground;
    Rgb paint[PAINT_COUNT];
    bool blending[PAINT_COUNT];
};

struct Deco {
    int id;
    float x, y;
    float rotation; // по часовой стрелке, в градусах
    float scaleX, scaleY;
    Paint paint;
    int zLayer;
    int zOrder;
    int priority; // чем меньше, тем важнее (при лимите объектов)
    int layer;    // слой редактора блока, к которому относится декор
    bool flipX = false, flipY = false;
    int detail = -1; // второй цвет (Paint), -1 = как основной
};

// Слоп, шип, наклонный блок или пила. Форма задаётся в "родном" положении объекта
struct Shape {
    enum class Kind { Slope, Spike, Tilted, Saw };
    enum class Spikes { Full, Half, Small, Tiny };

    Kind kind;
    float x, y;      // центр
    float w, h;      // размер до поворота, с учётом масштаба
    float rotation = 0.f;
    bool flipX = false, flipY = false;
    int layer = 0;
    int zLayer = 5;
    int zOrder = 2;
    Spikes spike = Spikes::Full;
    int saw = 0; // размер пилы: 0 большая, 1 средняя, 2 малая
    float scaleX = 1.f, scaleY = 1.f; // масштаб шипа
    bool target = true; // декорировать (иначе только учитывать соседство)
};

// Прямоугольник, в который вписана фигура после поворота
Box boundsOf(Shape const& shape);

struct Input {
    std::vector<Box> solids;   // все твёрдые блоки уровня
    std::vector<Box> targets;  // блоки, которые декорируем
    std::vector<Box> reserved; // шипы, орбы, порталы: их не закрываем
    std::vector<Shape> shapes; // слопы, шипы, пилы, наклонные блоки
    bool selectionOnly = false; // декорируем только выделенное
};

struct Options {
    Theme theme = Theme::Hell;
    float density = 1.f;
    std::uint32_t seed = 1;
    std::size_t limit = 20000;
    bool structure = true;    // оформлять сами блоки
    bool surroundings = true; // свечение и детали вокруг
};

struct Result {
    std::vector<Deco> items;
    bool truncated = false;
};

Palette paletteFor(Theme theme);

Result generate(Input const& input, Options const& options);

// Относится ли декор в точке (x, y) к выбранным блокам (для замены и удаления)
bool belongsTo(float x, float y, Input const& input);

struct Tags {
    int group;       // группа-метка, по ней декор потом удаляется
    int layerOffset; // на сколько слоёв выше блока ставить декор
    int colorBase;   // каналы colorBase ... colorBase + 6
    bool highDetail;
};

// Строка объектов в формате уровня GD
std::string toObjectString(std::vector<Deco> const& items, Tags const& tags);

}
