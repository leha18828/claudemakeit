#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <unordered_set>

#include "Decorator.hpp"

using namespace geode::prelude;

namespace {

// Внутри редактора земля находится на y = 90, в строке уровня - на y = 0
constexpr float GROUND_OFFSET = 90.f;

int setting(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}

autodeco::Box boxOf(GameObject* object) {
    auto rect = object->getObjectRect();
    // 0 у блока значит "слой и порядок по умолчанию"
    auto zLayer = object->m_zLayer == ZLayer::Default ? object->m_defaultZLayer : object->m_zLayer;
    int zOrder = object->m_zOrder == 0 ? object->m_defaultZOrder : object->m_zOrder;
    return {
        rect.origin.x, rect.origin.y - GROUND_OFFSET,
        rect.size.width, rect.size.height,
        static_cast<int>(object->m_editorLayer),
        static_cast<int>(zLayer), zOrder,
    };
}

bool hasGroup(GameObject* object, int group) {
    if (!object->m_groups) return false;
    for (int i = 0; i < object->m_groupCount; ++i) {
        if ((*object->m_groups)[i] == group) return true;
    }
    return false;
}

bool isBlock(GameObject* object) {
    if (object->m_objectType != GameObjectType::Solid) return false;
    auto rect = object->getObjectRect();
    return rect.size.width >= 10.f && rect.size.height >= 10.f;
}

// блок под косым углом оформляется отдельно
bool isStraight(GameObject* object) {
    float turn = std::fmod(std::abs(object->getRotation()), 90.f);
    return turn < 1.f || turn > 89.f;
}

// невидимые блоки не должны становиться видимыми из-за декора
bool isHidden(GameObject* object) {
    return object->m_isInvisible || object->m_isHide;
}

// какой цветной шип накладывать поверх; -1 = это не обычный шип
int spikeKind(int objectId) {
    switch (objectId) {
        case 8: case 177: case 216: return 0;
        case 39: case 178: case 217: return 1;
        case 103: case 179: case 218: return 2;
        case 392: case 458: return 3;
        default: return -1;
    }
}

// Пилы и лезвия: каким размером цветной пилы накрыть и во сколько раз подогнать
struct SawInfo {
    int size;     // 0 большая, 1 средняя, 2 малая; -1 = не пила
    float factor; // диаметр оригинала / диаметр цветной пилы
};

SawInfo sawInfo(int objectId) {
    switch (objectId) {
        case 88: case 1705: case 183: case 186: return {0, 1.f};
        case 397: case 1708: return {0, 1.03f};
        case 1734: case 678: return {0, .95f};
        case 1619: return {0, .88f};
        case 89: case 1706: case 184: case 187: return {1, 1.f};
        case 398: case 1709: return {1, .93f};
        case 1735: case 679: return {1, .86f};
        case 98: case 1707: case 188: return {2, 1.f};
        case 399: case 1710: return {2, 1.08f};
        case 1736: return {2, .98f};
        case 680: return {2, .9f};
        case 1620: return {2, 1.2f};
        default: return {-1, 1.f};
    }
}

// слоп, шип, пила или наклонный блок
autodeco::Shape shapeOf(GameObject* object, autodeco::Shape::Kind kind) {
    auto box = boxOf(object);
    auto position = object->getPosition();
    autodeco::Shape shape;
    shape.kind = kind;
    shape.x = position.x;
    shape.y = position.y - GROUND_OFFSET;
    shape.rotation = object->getRotationX();
    shape.flipX = object->m_isFlipX;
    shape.flipY = object->m_isFlipY;
    shape.layer = box.layer;
    shape.zLayer = box.zLayer;
    shape.zOrder = box.zOrder;
    shape.scaleX = std::abs(object->getScaleX());
    shape.scaleY = std::abs(object->getScaleY());
    shape.w = object->m_width * shape.scaleX;
    shape.h = object->m_height * shape.scaleY;

    // у прямо стоящего слопа размер надёжнее взять из его прямоугольника
    if (kind == autodeco::Shape::Kind::Slope && isStraight(object)) {
        bool sideways = std::lround(std::abs(shape.rotation) / 90.f) % 2 == 1;
        shape.x = box.x + box.w / 2;
        shape.y = box.y + box.h / 2;
        shape.w = sideways ? box.h : box.w;
        shape.h = sideways ? box.w : box.h;
    }
    return shape;
}

autodeco::Input collect(LevelEditorLayer* editor) {
    autodeco::Input input;
    int marker = setting("marker-group");

    // Есть выделенные объекты - декорируем только их, иначе весь уровень
    std::unordered_set<GameObject*> chosen;
    if (auto selected = editor->m_editorUI->getSelectedObjects()) {
        for (auto object : CCArrayExt<GameObject*>(selected)) chosen.insert(object);
    }
    input.selectionOnly = !chosen.empty();

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (hasGroup(object, marker)) continue;
        bool target = !isHidden(object) && (!input.selectionOnly || chosen.count(object));
        auto type = object->m_objectType;
        using Kind = autodeco::Shape::Kind;

        auto saw = sawInfo(object->m_objectID);
        if (saw.size >= 0) {
            auto shape = shapeOf(object, Kind::Saw);
            float const diameters[] = {83.5f, 60.f, 40.f};
            shape.saw = saw.size;
            shape.scaleX *= saw.factor;
            shape.scaleY *= saw.factor;
            shape.w = diameters[saw.size] * shape.scaleX;
            shape.h = diameters[saw.size] * shape.scaleY;
            shape.target = target;
            input.shapes.push_back(shape);
        } else if (isBlock(object) && isStraight(object)) {
            input.solids.push_back(boxOf(object));
            if (target) input.targets.push_back(boxOf(object));
        } else if (isBlock(object) || type == GameObjectType::Slope) {
            auto shape = shapeOf(object, type == GameObjectType::Slope ? Kind::Slope : Kind::Tilted);
            shape.target = target;
            input.shapes.push_back(shape);
        } else if (type != GameObjectType::Decoration && type != GameObjectType::Modifier) {
            // триггеры не мешают
            input.reserved.push_back(boxOf(object));
            int spike = spikeKind(object->m_objectID);
            if (spike >= 0 && target) {
                auto shape = shapeOf(object, Kind::Spike);
                shape.spike = static_cast<autodeco::Shape::Spikes>(spike);
                input.shapes.push_back(shape);
            }
        }
    }
    return input;
}

// area == nullptr - убрать весь декор мода
int removeDeco(LevelEditorLayer* editor, autodeco::Input const* area) {
    int marker = setting("marker-group");
    std::vector<Ref<GameObject>> doomed;

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (!hasGroup(object, marker)) continue;
        auto pos = object->getPosition();
        if (area && !autodeco::belongsTo(pos.x, pos.y - GROUND_OFFSET, *area)) continue;
        doomed.push_back(object);
    }
    for (auto const& object : doomed) {
        editor->removeObject(object, true);
    }
    return static_cast<int>(doomed.size());
}

void setChannel(LevelEditorLayer* editor, int channel, autodeco::Rgb color, bool blending) {
    auto action = editor->m_levelSettings->m_effectManager->getColorAction(channel);
    if (!action) return;
    ccColor3B value {color.r, color.g, color.b};
    action->m_color = value;
    action->m_fromColor = value;
    action->m_toColor = value;
    action->m_blending = blending;
}

CCLabelTTF* makeLabel(char const* text, float size) {
    return CCLabelTTF::create(text, "Arial", size);
}

// Свои кнопки с обычным шрифтом: в шрифтах GD нет кириллицы
CCMenuItemSpriteExtra* textButton(
    char const* text, float width, char const* background,
    geode::Function<void(CCMenuItemSpriteExtra*)> callback
) {
    auto node = NineSlice::create(background);
    node->setContentSize({width, 32.f});
    auto label = makeLabel(text, 15.f);
    label->setPosition({width / 2, 16.f});
    label->setTag(1);
    node->addChild(label);
    return CCMenuItemExt::createSpriteExtra(node, std::move(callback));
}

class AutoDecoPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    CCLabelTTF* m_status = nullptr;
    CCLabelTTF* m_densityLabel = nullptr;
    bool m_recolorBackground = false;
    bool m_structure = true;
    bool m_surroundings = true;
    bool m_paintChannels = true;
    TextInput* m_colorInput = nullptr;
    CCLabelTTF* m_colorHint = nullptr;
    int m_density = 1;

    static constexpr float DENSITY[3] = {.5f, 1.f, 1.6f};
    static constexpr char const* DENSITY_NAME[3] = {
        "Плотность: мало", "Плотность: средне", "Плотность: много"
    };

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(420.f, 300.f)) return false;
        m_editor = editor;
        float w = m_size.width;
        float h = m_size.height;

        auto title = makeLabel("Авто-декор", 22.f);
        title->setPosition({w / 2, h - 22.f});
        m_mainLayer->addChild(title);

        this->addThemeButton("Адский", autodeco::Theme::Hell, {w / 2 - 80.f, h - 58.f}, "GJ_button_06.png");
        this->addThemeButton("Огненный", autodeco::Theme::Fire, {w / 2 + 80.f, h - 58.f}, "GJ_button_02.png");
        this->addThemeButton("Ледяной", autodeco::Theme::Ice, {w / 2 - 80.f, h - 93.f}, "GJ_button_04.png");
        this->addThemeButton("Неоновый", autodeco::Theme::Neon, {w / 2 + 80.f, h - 93.f}, "GJ_button_05.png");

        auto density = textButton(DENSITY_NAME[m_density], 180.f, "GJ_button_04.png", [this](auto button) {
            m_density = (m_density + 1) % 3;
            m_densityLabel->setString(DENSITY_NAME[m_density]);
        });
        m_densityLabel = static_cast<CCLabelTTF*>(density->getNormalImage()->getChildByTag(1));
        density->setPosition({w / 2 - 100.f, h - 128.f});
        m_buttonMenu->addChild(density);

        this->addThemeButton("Космос", autodeco::Theme::Space, {w / 2 + 80.f, h - 128.f}, "GJ_button_01.png");

        auto idLabel = makeLabel("Первый ID цвета:", 13.f);
        idLabel->setPosition({w / 2 - 130.f, h - 163.f});
        m_mainLayer->addChild(idLabel);

        m_colorInput = TextInput::create(70.f, "900");
        m_colorInput->setCommonFilter(CommonFilter::Uint);
        m_colorInput->setMaxCharCount(3);
        m_colorInput->setString(std::to_string(setting("color-id")));
        m_colorInput->setScale(.8f);
        m_colorInput->setPosition({w / 2 - 40.f, h - 163.f});
        m_colorInput->setCallback([this](std::string const&) { this->updateColorHint(); });
        m_mainLayer->addChild(m_colorInput);

        m_colorHint = makeLabel("", 10.f);
        m_colorHint->setPosition({w / 2 + 100.f, h - 163.f});
        m_mainLayer->addChild(m_colorHint);
        this->updateColorHint();

        this->addToggle("Оформлять блоки", {w / 2 - 180.f, h - 195.f}, &m_structure);
        this->addToggle("Декор вокруг", {w / 2 + 20.f, h - 195.f}, &m_surroundings);
        this->addToggle("Цвета темы в эти ID", {w / 2 - 180.f, h - 222.f}, &m_paintChannels);
        this->addToggle("Менять фон и землю", {w / 2 + 20.f, h - 222.f}, &m_recolorBackground);

        auto remove = textButton("Убрать декор", 140.f, "GJ_button_06.png", [this](auto) {
            m_editor->m_editorUI->deselectAll();
            int count = removeDeco(m_editor, nullptr);
            m_editor->m_editorUI->updateButtons();
            m_status->setString(fmt::format("Удалено объектов: {}", count).c_str());
        });
        remove->setPosition({w / 2, h - 255.f});
        m_buttonMenu->addChild(remove);

        m_status = makeLabel("Выдели объекты, чтобы украсить только их", 11.f);
        m_status->setPosition({w / 2, 12.f});
        m_mainLayer->addChild(m_status);
        return true;
    }

    void addToggle(char const* text, CCPoint position, bool* value) {
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.6f, [value](CCMenuItemToggler* t) {
            // в колбэке ещё старое состояние переключателя
            *value = !t->isToggled();
        });
        toggle->toggle(*value);
        toggle->setPosition(position);
        m_buttonMenu->addChild(toggle);
        auto label = makeLabel(text, 12.f);
        label->setAnchorPoint({0.f, .5f});
        label->setPosition({position.x + 16.f, position.y});
        m_mainLayer->addChild(label);
    }

    // Первый ID из поля ввода. Четырём темам нужно до 36 каналов сверх него
    int colorBase() {
        auto text = std::string(m_colorInput->getString());
        int value = text.empty() ? setting("color-id") : std::stoi(text);
        int last = 999 - 4 * autodeco::THEME_STEP - autodeco::PAINT_COUNT + 1;
        return std::clamp(value, 1, last);
    }

    void updateColorHint() {
        int base = this->colorBase();
        int step = autodeco::THEME_STEP;
        m_colorHint->setString(fmt::format(
            "Адский {}+, Огненный {}+\nЛедяной {}+, Неоновый {}+\nКосмос {}+",
            base, base + step, base + 2 * step, base + 3 * step, base + 4 * step
        ).c_str());
    }

    void addThemeButton(char const* name, autodeco::Theme theme, CCPoint position, char const* bg) {
        auto button = textButton(name, 145.f, bg, [this, theme](auto) {
            this->decorate(theme);
        });
        button->setPosition(position);
        m_buttonMenu->addChild(button);
    }

    void decorate(autodeco::Theme theme) {
        auto input = collect(m_editor);
        if (!m_structure && !m_surroundings) {
            m_status->setString("Включи хотя бы один вид декора");
            return;
        }
        bool hasShapes = std::any_of(input.shapes.begin(), input.shapes.end(),
            [](auto const& shape) { return shape.target; });
        if (input.targets.empty() && !hasShapes) {
            m_status->setString("Нет блоков, слопов, шипов или пил для декора");
            return;
        }

        autodeco::Options options;
        options.theme = theme;
        options.density = DENSITY[m_density];
        options.seed = std::random_device{}();
        options.limit = static_cast<std::size_t>(setting("max-objects"));
        options.structure = m_structure;
        options.surroundings = m_surroundings;
        auto result = autodeco::generate(input, options);

        // сначала убираем старый декор в этой области
        bool wholeLevel = !input.selectionOnly;
        m_editor->m_editorUI->deselectAll();
        removeDeco(m_editor, wholeLevel ? nullptr : &input);

        int firstId = this->colorBase();
        Mod::get()->setSettingValue<int64_t>("color-id", firstId);
        int colorBase = firstId + static_cast<int>(theme) * autodeco::THEME_STEP;
        auto palette = autodeco::paletteFor(theme);
        if (m_paintChannels) {
            for (int i = 0; i < autodeco::PAINT_COUNT; ++i) {
                setChannel(m_editor, colorBase + i, palette.paint[i], palette.blending[i]);
            }
        }
        if (m_recolorBackground) {
            setChannel(m_editor, 1000, palette.background, false); // фон
            setChannel(m_editor, 1001, palette.ground, false);     // земля 1
            setChannel(m_editor, 1009, palette.ground, false);     // земля 2
        }

        autodeco::Tags tags {
            setting("marker-group"),
            setting("layer-offset"),
            colorBase,
            Mod::get()->getSettingValue<bool>("high-detail"),
        };
        auto objects = autodeco::toObjectString(result.items, tags);
        auto created = m_editor->createObjectsFromString(objects, true, false);
        m_editor->m_editorUI->updateButtons();

        m_status->setString(fmt::format(
            "Добавлено объектов: {}, ID цветов {}-{}{}", created ? created->count() : 0,
            colorBase, colorBase + autodeco::PAINT_COUNT - 1,
            result.truncated ? " (достигнут лимит)" : ""
        ).c_str());
    }

public:
    static AutoDecoPopup* create(LevelEditorLayer* editor) {
        auto popup = new AutoDecoPopup();
        if (popup->init(editor)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

}

class $modify(AutoDecoPauseLayer, EditorPauseLayer) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;

        auto button = textButton("Декор", 70.f, "GJ_button_01.png", [editor](auto) {
            AutoDecoPopup::create(editor)->show();
        });
        button->setID("auto-deco-button"_spr);

        if (auto menu = this->getChildByID("small-actions-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        } else {
            auto own = CCMenu::create();
            auto winSize = CCDirector::get()->getWinSize();
            own->setPosition({winSize.width - 50.f, winSize.height / 2});
            own->addChild(button);
            this->addChild(own);
        }
        return true;
    }
};
