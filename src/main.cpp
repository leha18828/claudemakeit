#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>

#include <random>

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
    return {rect.origin.x, rect.origin.y - GROUND_OFFSET, rect.size.width, rect.size.height};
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

autodeco::Input collect(LevelEditorLayer* editor) {
    autodeco::Input input;
    int marker = setting("marker-group");

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (hasGroup(object, marker)) continue;
        if (isBlock(object)) input.solids.push_back(boxOf(object));
        else if (object->m_objectType != GameObjectType::Decoration) {
            input.reserved.push_back(boxOf(object));
        }
    }

    // Есть выделенные блоки - декорируем только их, иначе весь уровень
    auto selected = editor->m_editorUI->getSelectedObjects();
    bool hasSelection = selected && selected->count() > 0;
    if (hasSelection) {
        for (auto object : CCArrayExt<GameObject*>(selected)) {
            if (isBlock(object) && !hasGroup(object, marker)) {
                input.targets.push_back(boxOf(object));
            }
        }
    } else {
        input.targets = input.solids;
    }
    return input;
}

// area == nullptr - убрать весь декор мода
int removeDeco(LevelEditorLayer* editor, std::vector<autodeco::Box> const* area) {
    int marker = setting("marker-group");
    std::vector<Ref<GameObject>> doomed;

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (!hasGroup(object, marker)) continue;
        auto pos = object->getPosition();
        if (area && !autodeco::inFootprint(pos.x, pos.y - GROUND_OFFSET, *area)) continue;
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
    int m_density = 1;

    static constexpr float DENSITY[3] = {.5f, 1.f, 1.6f};
    static constexpr char const* DENSITY_NAME[3] = {
        "Плотность: мало", "Плотность: средне", "Плотность: много"
    };

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(360.f, 250.f)) return false;
        m_editor = editor;
        float w = m_size.width;
        float h = m_size.height;

        auto title = makeLabel("Авто-декор", 22.f);
        title->setPosition({w / 2, h - 22.f});
        m_mainLayer->addChild(title);

        this->addThemeButton("Адский", autodeco::Theme::Hell, {w / 2 - 80.f, h - 65.f}, "GJ_button_06.png");
        this->addThemeButton("Огненный", autodeco::Theme::Fire, {w / 2 + 80.f, h - 65.f}, "GJ_button_02.png");
        this->addThemeButton("Ледяной", autodeco::Theme::Ice, {w / 2 - 80.f, h - 105.f}, "GJ_button_04.png");
        this->addThemeButton("Неоновый", autodeco::Theme::Neon, {w / 2 + 80.f, h - 105.f}, "GJ_button_05.png");

        auto density = textButton(DENSITY_NAME[m_density], 180.f, "GJ_button_04.png", [this](auto button) {
            m_density = (m_density + 1) % 3;
            m_densityLabel->setString(DENSITY_NAME[m_density]);
        });
        m_densityLabel = static_cast<CCLabelTTF*>(density->getNormalImage()->getChildByTag(1));
        density->setPosition({w / 2, h - 145.f});
        m_buttonMenu->addChild(density);

        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.7f, [this](CCMenuItemToggler* t) {
            // в колбэке ещё старое состояние переключателя
            m_recolorBackground = !t->isToggled();
        });
        toggle->setPosition({w / 2 - 100.f, h - 180.f});
        m_buttonMenu->addChild(toggle);
        auto toggleLabel = makeLabel("Менять цвет фона и земли", 13.f);
        toggleLabel->setAnchorPoint({0.f, .5f});
        toggleLabel->setPosition({w / 2 - 80.f, h - 180.f});
        m_mainLayer->addChild(toggleLabel);

        auto remove = textButton("Убрать декор", 140.f, "GJ_button_06.png", [this](auto) {
            m_editor->m_editorUI->deselectAll();
            int count = removeDeco(m_editor, nullptr);
            m_editor->m_editorUI->updateButtons();
            m_status->setString(fmt::format("Удалено объектов: {}", count).c_str());
        });
        remove->setPosition({w / 2, h - 213.f});
        m_buttonMenu->addChild(remove);

        m_status = makeLabel("Выдели блоки, чтобы украсить только их", 11.f);
        m_status->setPosition({w / 2, 12.f});
        m_mainLayer->addChild(m_status);
        return true;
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
        if (input.targets.empty()) {
            m_status->setString("Нет блоков для декора");
            return;
        }

        autodeco::Options options;
        options.theme = theme;
        options.density = DENSITY[m_density];
        options.seed = std::random_device{}();
        options.limit = static_cast<std::size_t>(setting("max-objects"));
        auto result = autodeco::generate(input, options);

        // сначала убираем старый декор в этой области
        bool wholeLevel = input.targets.size() == input.solids.size();
        m_editor->m_editorUI->deselectAll();
        removeDeco(m_editor, wholeLevel ? nullptr : &input.targets);

        int colorBase = setting("color-base");
        auto palette = autodeco::paletteFor(theme);
        for (int i = 0; i < 3; ++i) {
            setChannel(m_editor, colorBase + i, palette.paint[i], palette.blending[i]);
        }
        if (m_recolorBackground) {
            setChannel(m_editor, 1000, palette.background, false); // фон
            setChannel(m_editor, 1001, palette.ground, false);     // земля 1
            setChannel(m_editor, 1009, palette.ground, false);     // земля 2
        }

        autodeco::Tags tags {
            setting("marker-group"),
            setting("editor-layer"),
            colorBase,
            Mod::get()->getSettingValue<bool>("high-detail"),
        };
        auto objects = autodeco::toObjectString(result.items, tags);
        auto created = m_editor->createObjectsFromString(objects, true, false);
        m_editor->m_editorUI->updateButtons();

        m_status->setString(fmt::format(
            "Добавлено объектов: {}{}", created ? created->count() : 0,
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
