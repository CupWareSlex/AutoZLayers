#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <algorithm>
#include <map>
#include <sstream>

using namespace geode::prelude;

static int num(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}
static bool flag(char const* key) {
    return Mod::get()->getSettingValue<bool>(key);
}
static void setNum(char const* key, int value, int max) {
    Mod::get()->setSettingValue<int64_t>(key, std::clamp(value, 0, max));
}

static std::map<int, int> loadRules() {
    std::map<int, int> rules;
    std::stringstream list(Mod::get()->getSettingValue<std::string>("custom-layers"));
    std::string rule;
    while (std::getline(list, rule, ',')) {
        int id, layer;
        if (std::sscanf(rule.c_str(), " %d : %d", &id, &layer) == 2) rules[id] = layer;
    }
    return rules;
}

static void saveRules(std::map<int, int> const& rules) {
    std::string text;
    for (auto const& [id, layer] : rules) text += fmt::format("{}:{},", id, layer);
    Mod::get()->setSettingValue<std::string>("custom-layers", text);
}

// returns -1 if the object should be left alone
static int layerFor(GameObject* object, std::map<int, int> const& rules) {
    auto found = rules.find(object->m_objectID);
    if (found != rules.end()) return found->second;

    switch (object->m_objectType) {
        case GameObjectType::Solid:
        case GameObjectType::Slope:
            return num("block-layer");
        case GameObjectType::Hazard:
        case GameObjectType::AnimatedHazard:
            return num("hazard-layer");
        case GameObjectType::Decoration:
            if (flag("sort-deco") && !typeinfo_cast<EffectGameObject*>(object)) {
                return num("deco-layer");
            }
            return -1;
        default:
            return -1;
    }
}

class $modify(LevelEditorLayer) {
    GameObject* createObject(int id, CCPoint position, bool noUndo) {
        auto object = LevelEditorLayer::createObject(id, position, noUndo);
        if (object && flag("enabled") && flag("auto-place")) {
            int target = layerFor(object, loadRules());
            if (target >= 0) object->m_editorLayer = target;
        }
        return object;
    }
};

class $modify(AutoLayerUI, EditorUI) {
    struct Fields {
        CCMenu* menu = nullptr;
        CCMenuItemSpriteExtra* button = nullptr;
        CCNode* panel = nullptr;
        CCLabelBMFont* labels[8] = {};
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;

        auto button = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Layers"), this, menu_selector(AutoLayerUI::onTogglePanel)
        );
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        menu->addChild(button);
        menu->setID("auto-layers-menu"_spr);
        this->addChild(menu, 100);
        m_fields->menu = menu;
        m_fields->button = button;

        this->makePanel();
        this->refresh(0.f);
        this->schedule(schedule_selector(AutoLayerUI::refresh), 0.1f);
        return true;
    }

    void addButton(CCMenu* menu, char const* text, int tag, CCPoint position) {
        auto sprite = ButtonSprite::create(text);
        sprite->setScale(0.45f);
        auto item = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(AutoLayerUI::onPanelButton)
        );
        item->setTag(tag);
        item->setPosition(position);
        menu->addChild(item);
    }

    void makePanel() {
        auto size = CCDirector::get()->getWinSize();
        auto panel = CCNode::create();
        panel->setPosition({size.width / 2 - 120, size.height / 2 - 100});

        panel->addChild(CCLayerColor::create(ccc4(0, 0, 0, 190), 240, 210));

        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        panel->addChild(menu);

        // rows 0-5 have - and + buttons, rows 6-7 are on/off switches
        for (int row = 0; row < 8; row++) {
            float y = 195 - row * 22;
            auto label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setPosition({120, y});
            panel->addChild(label);
            m_fields->labels[row] = label;

            if (row < 6) {
                this->addButton(menu, "-", row * 2, {22, y});
                this->addButton(menu, "+", row * 2 + 1, {218, y});
            } else {
                this->addButton(menu, "On/Off", 100 + row, {214, y});
            }
        }

        this->addButton(menu, "Sort All", 200, {40, 15});
        this->addButton(menu, "Forget", 201, {105, 15});
        this->addButton(menu, "Hide Mod", 202, {170, 15});
        this->addButton(menu, "X", 203, {222, 15});

        panel->setVisible(false);
        this->addChild(panel, 101);
        m_fields->panel = panel;
    }

    GameObject* selected() {
        if (m_selectedObject) return m_selectedObject;
        if (m_selectedObjects && m_selectedObjects->count() > 0) {
            return static_cast<GameObject*>(m_selectedObjects->objectAtIndex(0));
        }
        return nullptr;
    }

    void refresh(float) {
        bool editing = m_editorLayer->m_playbackMode == PlaybackMode::Not;
        bool show = editing && flag("enabled");
        auto size = CCDirector::get()->getWinSize();

        m_fields->menu->setVisible(show);
        m_fields->button->setPosition({
            size.width * num("button-x") / 100.f,
            size.height * num("button-y") / 100.f
        });
        m_fields->button->setScale(1.f);
        m_fields->button->getNormalImage()->setScale(
            Mod::get()->getSettingValue<double>("button-size")
        );
        m_fields->button->setContentSize(m_fields->button->getNormalImage()->getScaledContentSize());
        m_fields->button->getNormalImage()->setPosition(m_fields->button->getContentSize() / 2);

        if (!show) m_fields->panel->setVisible(false);
        if (!m_fields->panel->isVisible()) return;

        std::string object = "Select an object";
        if (auto current = this->selected()) {
            auto rules = loadRules();
            auto found = rules.find(current->m_objectID);
            object = found == rules.end()
                ? fmt::format("ID {}: no rule", current->m_objectID)
                : fmt::format("ID {}: layer {}", current->m_objectID, found->second);
        }

        std::string text[8] = {
            fmt::format("Size {:.1f}", Mod::get()->getSettingValue<double>("button-size")),
            fmt::format("Left/Right {}", num("button-x")),
            fmt::format("Down/Up {}", num("button-y")),
            fmt::format("Blocks: {}", num("block-layer")),
            fmt::format("Hazards: {}", num("hazard-layer")),
            object,
            fmt::format("Auto place: {}", flag("auto-place") ? "ON" : "OFF"),
            fmt::format("Sort deco: {}", flag("sort-deco") ? "ON" : "OFF")
        };
        for (int row = 0; row < 8; row++) {
            m_fields->labels[row]->setString(text[row].c_str());
            m_fields->labels[row]->limitLabelWidth(150, 0.35f, 0.1f);
        }
    }

    void onTogglePanel(CCObject*) {
        m_fields->panel->setVisible(!m_fields->panel->isVisible());
        this->refresh(0.f);
    }

    void onPanelButton(CCObject* sender) {
        int tag = sender->getTag();
        if (tag < 12) {
            int row = tag / 2;
            int step = tag % 2 ? 1 : -1;
            if (row == 0) {
                double size = Mod::get()->getSettingValue<double>("button-size");
                Mod::get()->setSettingValue<double>("button-size", std::clamp(size + step * 0.1, 0.2, 1.5));
            }
            if (row == 1) setNum("button-x", num("button-x") + step * 2, 100);
            if (row == 2) setNum("button-y", num("button-y") + step * 2, 100);
            if (row == 3) setNum("block-layer", num("block-layer") + step, 999);
            if (row == 4) setNum("hazard-layer", num("hazard-layer") + step, 999);
            if (row == 5) {
                if (auto object = this->selected()) {
                    auto rules = loadRules();
                    int id = object->m_objectID;
                    int layer = rules.count(id) ? rules[id] : object->m_editorLayer;
                    rules[id] = std::clamp(layer + step, 0, 999);
                    object->m_editorLayer = rules[id];
                    saveRules(rules);
                }
            }
        }
        if (tag == 106) Mod::get()->setSettingValue<bool>("auto-place", !flag("auto-place"));
        if (tag == 107) Mod::get()->setSettingValue<bool>("sort-deco", !flag("sort-deco"));
        if (tag == 200) this->confirmSort();
        if (tag == 201) {
            if (auto object = this->selected()) {
                auto rules = loadRules();
                rules.erase(object->m_objectID);
                saveRules(rules);
            }
        }
        if (tag == 202) Mod::get()->setSettingValue<bool>("enabled", false);
        if (tag == 203) m_fields->panel->setVisible(false);
        this->refresh(0.f);
    }

    void confirmSort() {
        createQuickPopup(
            "Auto Layers",
            "Sort the whole level? <cr>This can't be undone.</c>",
            "Cancel", "Sort",
            [this](auto, bool confirmed) {
                if (!confirmed) return;
                auto rules = loadRules();
                int moved = 0;
                for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
                    int target = layerFor(object, rules);
                    if (target < 0) continue;
                    object->m_editorLayer = target;
                    moved++;
                }
                Notification::create(
                    fmt::format("Moved {} objects", moved), NotificationIcon::Success
                )->show();
            }
        );
    }
};
