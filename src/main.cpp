#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <map>
#include <sstream>

using namespace geode::prelude;

static int setting(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}

class $modify(AutoLayerUI, EditorUI) {
    struct Fields {
        CCMenu* menu = nullptr;
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;

        auto sprite = ButtonSprite::create("Layers");
        sprite->setScale(Mod::get()->getSettingValue<double>("button-size"));
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(AutoLayerUI::onAutoLayers)
        );

        auto size = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({
            size.width * setting("button-x") / 100.f,
            size.height * setting("button-y") / 100.f
        });
        menu->addChild(button);
        menu->setID("auto-layers-menu"_spr);
        this->addChild(menu, 10);
        m_fields->menu = menu;

        this->schedule(schedule_selector(AutoLayerUI::checkPlaytest));
        return true;
    }

    void checkPlaytest(float) {
        m_fields->menu->setVisible(m_editorLayer->m_playbackMode == PlaybackMode::Not);
    }

    void onAutoLayers(CCObject*) {
        createQuickPopup(
            "Auto Layers",
            "Sort objects into their layers? <cr>This can't be undone.</c>",
            "Cancel", "Sort",
            [this](auto, bool confirmed) {
                if (confirmed) this->sortLayers();
            }
        );
    }

    void sortLayers() {
        // read rules like "211:4, 259:5"
        std::map<int, int> custom;
        std::stringstream list(Mod::get()->getSettingValue<std::string>("custom-layers"));
        std::string rule;
        while (std::getline(list, rule, ',')) {
            int id, layer;
            if (std::sscanf(rule.c_str(), " %d : %d", &id, &layer) == 2) {
                custom[id] = layer;
            }
        }

        bool sortDeco = Mod::get()->getSettingValue<bool>("sort-deco");
        int moved = 0;

        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            int target = -1;
            auto found = custom.find(object->m_objectID);

            if (found != custom.end()) {
                target = found->second;
            } else {
                switch (object->m_objectType) {
                    case GameObjectType::Solid:
                    case GameObjectType::Slope:
                        target = setting("block-layer");
                        break;
                    case GameObjectType::Hazard:
                    case GameObjectType::AnimatedHazard:
                        target = setting("hazard-layer");
                        break;
                    case GameObjectType::Decoration:
                        // leave triggers alone
                        if (sortDeco && !typeinfo_cast<EffectGameObject*>(object)) {
                            target = setting("deco-layer");
                        }
                        break;
                    default:
                        break;
                }
            }

            if (target >= 0) {
                object->m_editorLayer = target;
                moved++;
            }
        }

        Notification::create(
            fmt::format("Moved {} objects", moved), NotificationIcon::Success
        )->show();
    }
};
