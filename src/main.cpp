#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(AutoLayerUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;

        if (auto menu = this->getChildByID("editor-buttons-menu")) {
            auto button = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Layers"),
                this,
                menu_selector(AutoLayerUI::onAutoLayers)
            );
            button->setID("auto-layers-button"_spr);
            menu->addChild(button);
            menu->updateLayout();
        }
        return true;
    }

    void onAutoLayers(CCObject*) {
        createQuickPopup(
            "Auto Layers",
            "Move all blocks and hazards to their layers? <cr>This can't be undone.</c>",
            "Cancel", "Sort",
            [this](auto, bool confirmed) {
                if (confirmed) this->sortLayers();
            }
        );
    }

    void sortLayers() {
        auto blockLayer = Mod::get()->getSettingValue<int64_t>("block-layer");
        auto hazardLayer = Mod::get()->getSettingValue<int64_t>("hazard-layer");
        int blocks = 0;
        int hazards = 0;

        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            switch (object->m_objectType) {
                case GameObjectType::Solid:
                case GameObjectType::Slope:
                    object->m_editorLayer = blockLayer;
                    blocks++;
                    break;
                case GameObjectType::Hazard:
                case GameObjectType::AnimatedHazard:
                    object->m_editorLayer = hazardLayer;
                    hazards++;
                    break;
                default:
                    break; // deco stays put for now
            }
        }

        Notification::create(
            fmt::format("Moved {} blocks and {} hazards", blocks, hazards),
            NotificationIcon::Success
        )->show();
    }
};
