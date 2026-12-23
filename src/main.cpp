#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <algorithm>
#include <map>
#include <sstream>

using namespace geode::prelude;
using Rules = std::map<int, int>;

static int num(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}
static bool flag(char const* key) {
    return Mod::get()->getSettingValue<bool>(key);
}
static void setNum(char const* key, int value) {
    Mod::get()->setSettingValue<int64_t>(key, std::clamp(value, 0, 999));
}
static Rules loadRules() {
    Rules rules;
    std::stringstream list(Mod::get()->getSettingValue<std::string>("custom-layers"));
    std::string rule;
    while (std::getline(list, rule, ',')) {
        int id, layer;
        if (std::sscanf(rule.c_str(), " %d : %d", &id, &layer) == 2) rules[id] = layer;
    }
    return rules;
}
static void saveRules(Rules const& rules) {
    std::string text;
    for (auto const& [id, layer] : rules) text += fmt::format("{}:{},", id, layer);
    Mod::get()->setSettingValue<std::string>("custom-layers", text);
}
static bool isDeco(GameObject* object) {
    return object->m_objectType == GameObjectType::Decoration
        && !typeinfo_cast<EffectGameObject*>(object);
}
static int layerFor(GameObject* object, Rules const& rules) {
    auto found = rules.find(object->m_objectID);
    if (found != rules.end()) return found->second;

    switch (object->m_objectType) {
        case GameObjectType::Solid:
        case GameObjectType::Slope:
            return num("block-layer");
        case GameObjectType::Hazard:
        case GameObjectType::AnimatedHazard:
            return num("hazard-layer");
        default:
            return flag("sort-deco") && isDeco(object) ? num("deco-layer") : -1;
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
        CCNode* button = nullptr;
        CCNode* panel = nullptr;
        CCMenu* menu = nullptr;
        CCNode* dragging = nullptr;
        CCPoint offset, start;
        GameObject* lastSelected = nullptr;
        bool open = false, list = false, dirty = true, moved = false;
        int page = 0;
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto size = CCDirector::get()->getWinSize();

        auto button = ButtonSprite::create("Layers");
        button->setPosition({
            size.width * num("button-x") / 100.f,
            size.height * num("button-y") / 100.f
        });
        this->addChild(button, 100);
        m_fields->button = button;

        auto panel = CCNode::create();
        panel->setContentSize({240, 230});
        panel->setAnchorPoint({0.5f, 0.5f});
        panel->setPosition({
            Mod::get()->getSavedValue<float>("panel-x", size.width / 2),
            Mod::get()->getSavedValue<float>("panel-y", size.height / 2)
        });
        this->addChild(panel, 101);
        m_fields->panel = panel;

        this->schedule(schedule_selector(AutoLayerUI::tick));
        return true;
    }

    void tick(float) {
        auto f = m_fields.self();
        bool show = flag("enabled") && m_editorLayer->m_playbackMode == PlaybackMode::Not;
        f->button->setVisible(show);
        f->button->setScale(Mod::get()->getSettingValue<double>("button-size"));
        f->panel->setVisible(show && f->open);

        auto current = this->selected();
        if (current != f->lastSelected) {
            f->lastSelected = current;
            f->dirty = true;
        }
        if (f->dirty && f->panel->isVisible()) this->rebuild();
    }

    GameObject* selected() {
        if (m_selectedObject) return m_selectedObject;
        if (m_selectedObjects && m_selectedObjects->count() > 0) {
            return static_cast<GameObject*>(m_selectedObjects->objectAtIndex(0));
        }
        return nullptr;
    }

    // drawing helpers
    void box(CCPoint position, CCSize size, ccColor3B color, int opacity) {
        auto back = NineSlice::create("square02_001.png");
        back->setContentSize(size);
        back->setPosition(position);
        back->setColor(color);
        back->setOpacity(opacity);
        m_fields->panel->addChild(back, -1);
    }

    void text(std::string const& value, CCPoint position, float width, char const* font = "bigFont.fnt") {
        auto label = CCLabelBMFont::create(value.c_str(), font);
        label->limitLabelWidth(width, 0.45f, 0.1f);
        label->setPosition(position);
        m_fields->panel->addChild(label);
    }

    template <class Action>
    void press(char const* title, CCPoint position, Action action, char const* texture = "GJ_button_01.png") {
        auto sprite = ButtonSprite::create(title, "bigFont.fnt", texture, 0.8f);
        sprite->setScale(0.5f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [this, action](auto) {
            action();
            m_fields->dirty = true; // redraw on the next frame
        });
        item->setPosition(position);
        m_fields->menu->addChild(item);
    }

    template <class Change>
    void stepper(float y, int value, Change change) {
        this->press("-", {108, y}, [change] { change(-1); });
        this->text(value < 0 ? "-" : std::to_string(value), {136, y}, 30);
        this->press("+", {164, y}, [change] { change(1); });
    }

    void rebuild() {
        auto f = m_fields.self();
        f->dirty = false;
        f->panel->removeAllChildren();
        f->menu = CCMenu::create();
        f->menu->setPosition({0, 0});
        f->panel->addChild(f->menu, 2);

        this->box({120, 115}, {240, 230}, {25, 30, 60}, 235);
        this->box({120, 213}, {230, 26}, {70, 110, 220}, 255);
        this->text(f->list ? "Deco Objects" : "Auto Layers", {120, 213}, 160, "goldFont.fnt");
        this->press("X", {220, 213}, [this] { m_fields->open = false; }, "GJ_button_06.png");

        if (f->list) this->drawList();
        else this->drawMain();
    }

    void drawMain() {
        char const* names[4] = {"Blocks", "Hazards", "Deco", "Selected"};
        for (int i = 0; i < 4; i++) {
            float y = 182 - i * 30;
            this->box({120, y}, {224, 26}, {0, 0, 0}, 90);
            this->text(names[i], {48, y}, 70);
        }

        this->stepper(182, num("block-layer"), [](int s) { setNum("block-layer", num("block-layer") + s); });
        this->stepper(152, num("hazard-layer"), [](int s) { setNum("hazard-layer", num("hazard-layer") + s); });
        this->stepper(122, num("deco-layer"), [this](int s) { this->setAllDeco(num("deco-layer") + s); });
        this->press("Objects", {205, 122}, [this] {
            m_fields->list = true;
            m_fields->page = 0;
        });

        if (auto object = this->selected()) {
            int id = object->m_objectID;
            auto rules = loadRules();
            int layer = rules.count(id) ? rules[id] : object->m_editorLayer;
            this->stepper(92, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
            this->press("Reset", {205, 92}, [id] {
                auto rules = loadRules();
                rules.erase(id);
                saveRules(rules);
            }, "GJ_button_04.png");
        } else {
            this->text("Tap an object", {155, 92}, 110);
        }

        bool on = flag("auto-place");
        this->press(on ? "Auto Place: ON" : "Auto Place: OFF", {68, 58}, [on] {
            Mod::get()->setSettingValue<bool>("auto-place", !on);
        }, on ? "GJ_button_01.png" : "GJ_button_06.png");
        this->press("Sort Level", {178, 58}, [this] { this->confirmSort(); }, "GJ_button_02.png");

        this->text("Button size", {48, 22}, 70);
        this->press("-", {108, 22}, [this] { this->resize(-0.1); });
        this->press("+", {136, 22}, [this] { this->resize(0.1); });
        this->press("Hide Mod", {196, 22}, [] {
            Mod::get()->setSettingValue<bool>("enabled", false);
        }, "GJ_button_06.png");
    }

    void drawList() {
        std::map<int, int> found; // object ID, how many
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (isDeco(object)) found[object->m_objectID]++;
        }
        auto rules = loadRules();
        int pages = std::max(1, (static_cast<int>(found.size()) + 3) / 4);
        m_fields->page = std::clamp(m_fields->page, 0, pages - 1);

        int index = 0;
        for (auto const& [id, count] : found) {
            int row = index++ - m_fields->page * 4;
            if (row < 0 || row >= 4) continue;
            float y = 182 - row * 30;
            this->box({120, y}, {224, 26}, {0, 0, 0}, 90);

            if (auto icon = GameObject::createWithKey(id)) {
                auto size = icon->getContentSize();
                icon->setScale(20.f / std::max({size.width, size.height, 1.f}));
                icon->setPosition({24, y});
                m_fields->panel->addChild(icon);
            }
            this->text(fmt::format("x{}", count), {62, y}, 40);

            int layer = rules.count(id) ? rules[id] : num("deco-layer");
            this->stepper(y, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
        }
        if (found.empty()) this->text("No deco in this level yet", {120, 137}, 200);

        this->press("<", {24, 62}, [this] { m_fields->page--; });
        this->text(fmt::format("Page {}/{}", m_fields->page + 1, pages), {120, 62}, 90);
        this->press(">", {216, 62}, [this] { m_fields->page++; });

        this->box({120, 30}, {224, 28}, {70, 110, 220}, 140);
        this->text("Set all", {48, 30}, 70);
        this->stepper(30, num("deco-layer"), [this](int s) { this->setAllDeco(num("deco-layer") + s); });
        this->press("Back", {205, 30}, [this] { m_fields->list = false; }, "GJ_button_04.png");
    }

    // actions
    void setObject(int id, int layer) {
        layer = std::clamp(layer, 0, 999);
        auto rules = loadRules();
        rules[id] = layer;
        saveRules(rules);
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (object->m_objectID == id) object->m_editorLayer = layer;
        }
    }

    void setAllDeco(int layer) {
        layer = std::clamp(layer, 0, 999);
        setNum("deco-layer", layer);
        Mod::get()->setSettingValue<bool>("sort-deco", true);
        auto rules = loadRules();
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (!isDeco(object)) continue;
            rules.erase(object->m_objectID);
            object->m_editorLayer = layer;
        }
        saveRules(rules);
    }

    void resize(double step) {
        double size = Mod::get()->getSettingValue<double>("button-size");
        Mod::get()->setSettingValue<double>("button-size", std::clamp(size + step, 0.2, 1.5));
    }

    void confirmSort() {
        createQuickPopup("Auto Layers", "Sort the whole level? <cr>This can't be undone.</c>",
            "Cancel", "Sort", [this](auto, bool yes) {
                if (!yes) return;
                auto rules = loadRules();
                for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
                    int target = layerFor(object, rules);
                    if (target >= 0) object->m_editorLayer = target;
                }
                Notification::create("Level sorted!", NotificationIcon::Success)->show();
            });
    }

    // dragging
    bool ccTouchBegan(CCTouch* touch, CCEvent* event) {
        auto f = m_fields.self();
        auto point = this->convertToNodeSpace(touch->getLocation());
        for (auto node : {f->panel, f->button}) {
            if (node && node->isVisible() && node->boundingBox().containsPoint(point)) {
                f->dragging = node;
                f->offset = node->getPosition() - point;
                f->start = point;
                f->moved = false;
                return true;
            }
        }
        return EditorUI::ccTouchBegan(touch, event);
    }

    void ccTouchMoved(CCTouch* touch, CCEvent* event) {
        auto f = m_fields.self();
        if (!f->dragging) return EditorUI::ccTouchMoved(touch, event);
        auto point = this->convertToNodeSpace(touch->getLocation());
        if (ccpDistance(point, f->start) > 5) f->moved = true;
        if (!f->moved) return;
        auto size = CCDirector::get()->getWinSize();
        auto target = point + f->offset;
        f->dragging->setPosition({
            std::clamp(target.x, 0.f, size.width),
            std::clamp(target.y, 0.f, size.height)
        });
    }

    void ccTouchEnded(CCTouch* touch, CCEvent* event) {
        auto f = m_fields.self();
        if (!f->dragging) return EditorUI::ccTouchEnded(touch, event);
        auto position = f->dragging->getPosition();
        auto size = CCDirector::get()->getWinSize();
        if (f->dragging == f->button) {
            if (f->moved) {
                setNum("button-x", position.x / size.width * 100);
                setNum("button-y", position.y / size.height * 100);
            } else {
                f->open = !f->open;
                f->dirty = true;
            }
        } else {
            Mod::get()->setSavedValue<float>("panel-x", position.x);
            Mod::get()->setSavedValue<float>("panel-y", position.y);
        }
        f->dragging = nullptr;
    }

    void ccTouchCancelled(CCTouch* touch, CCEvent* event) {
        if (!m_fields->dragging) return EditorUI::ccTouchCancelled(touch, event);
        m_fields->dragging = nullptr;
    }
};
