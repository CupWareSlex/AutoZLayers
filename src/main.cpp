#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <algorithm>
#include <map>
#include <sstream>

using namespace geode::prelude;
using Rules = std::map<int, int>;

static ccColor3B const EDGE {205, 95, 15}, BODY {255, 160, 55}, ROW {255, 190, 105},
    BUTTON {235, 110, 20}, GREEN {90, 185, 60}, GREY {175, 125, 90};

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
static bool isPortal(GameObject* object) {
    switch (object->m_objectID) { // speed portals
        case 200: case 201: case 202: case 203: case 1334: return true;
    }
    switch (object->m_objectType) {
        case GameObjectType::InverseGravityPortal: case GameObjectType::NormalGravityPortal:
        case GameObjectType::GravityTogglePortal: case GameObjectType::ShipPortal:
        case GameObjectType::CubePortal: case GameObjectType::BallPortal:
        case GameObjectType::UfoPortal: case GameObjectType::WavePortal:
        case GameObjectType::RobotPortal: case GameObjectType::SpiderPortal:
        case GameObjectType::SwingPortal: case GameObjectType::DualPortal:
        case GameObjectType::SoloPortal: case GameObjectType::TeleportPortal:
        case GameObjectType::InverseMirrorPortal: case GameObjectType::NormalMirrorPortal:
        case GameObjectType::RegularSizePortal: case GameObjectType::MiniSizePortal:
        case GameObjectType::YellowJumpRing: case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing: case GameObjectType::GravityRing:
        case GameObjectType::GreenRing: case GameObjectType::DropRing:
        case GameObjectType::CustomRing: case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing: case GameObjectType::SpiderOrb:
        case GameObjectType::TeleportOrb:
            return true;
        default:
            return false;
    }
}
static int layerFor(GameObject* object, Rules const& rules) {
    auto found = rules.find(object->m_objectID);
    if (found != rules.end()) return found->second;
    if (isPortal(object)) return num("portal-layer");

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

// a rounded box; drawn double size then halved so the corners stay neat
static CCNode* rounded(CCSize size, ccColor3B color) {
    auto box = NineSlice::create("square02b_001.png");
    box->setContentSize(size * 2);
    box->setScale(0.5f);
    box->setColor(color);
    return box;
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
        bool open = false, dirty = true, moved = false;
        int view = 0; // 0 main, 1 deco, 2 portals and orbs
        int page = 0;
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto size = CCDirector::get()->getWinSize();

        auto button = CCNode::create();
        button->setContentSize({74, 30});
        button->setAnchorPoint({0.5f, 0.5f});
        auto edge = rounded({74, 30}, EDGE);
        edge->setPosition({37, 15});
        button->addChild(edge);
        auto face = rounded({69, 25}, BODY);
        face->setPosition({37, 15});
        button->addChild(face);
        auto title = CCLabelBMFont::create("Layers", "bigFont.fnt");
        title->setScale(0.45f);
        title->setPosition({37, 16});
        button->addChild(title);
        button->setPosition({
            size.width * num("button-x") / 100.f,
            size.height * num("button-y") / 100.f
        });
        this->addChild(button, 100);
        m_fields->button = button;

        auto panel = CCNode::create();
        panel->setContentSize({250, 260});
        panel->setAnchorPoint({0.5f, 0.5f});
        panel->setPosition({
            Mod::get()->getSavedValue<float>("panel-x", size.width / 2),
            Mod::get()->getSavedValue<float>("panel-y", size.height / 2)
        });
        panel->setVisible(false);
        this->addChild(panel, 101);
        m_fields->panel = panel;

        this->schedule(schedule_selector(AutoLayerUI::tick));
        return true;
    }

    void tick(float) {
        auto f = m_fields.self();
        bool show = flag("enabled") && m_editorLayer->m_playbackMode == PlaybackMode::Not;
        f->button->setVisible(show);
        f->button->setScale(Mod::get()->getSettingValue<double>("button-size") * 1.6);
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

    void box(CCPoint position, CCSize size, ccColor3B color) {
        auto back = rounded(size, color);
        back->setPosition(position);
        m_fields->panel->addChild(back);
    }

    void text(std::string const& value, CCPoint position, float width, char const* font = "bigFont.fnt") {
        auto label = CCLabelBMFont::create(value.c_str(), font);
        label->limitLabelWidth(width, 0.45f, 0.1f);
        label->setPosition(position);
        m_fields->panel->addChild(label, 1);
    }

    template <class Action>
    void press(std::string const& title, CCPoint position, float width, Action action, ccColor3B color = BUTTON) {
        auto face = CCNode::create();
        face->setContentSize({width, 22});
        auto back = rounded({width, 22}, color);
        back->setPosition({width / 2, 11});
        face->addChild(back);
        auto label = CCLabelBMFont::create(title.c_str(), "bigFont.fnt");
        label->limitLabelWidth(width - 8, 0.4f, 0.1f);
        label->setPosition({width / 2, 12});
        face->addChild(label);

        auto item = CCMenuItemExt::createSpriteExtra(face, [this, action](auto) {
            action();
            m_fields->dirty = true;
        });
        item->setPosition(position);
        m_fields->menu->addChild(item);
    }

    template <class Change>
    void stepper(float y, int value, Change change) {
        this->press("-", {112, y}, 22, [change] { change(-1); });
        this->text(std::to_string(value), {140, y}, 28);
        this->press("+", {168, y}, 22, [change] { change(1); });
    }

    void rebuild() {
        auto f = m_fields.self();
        f->dirty = false;
        f->panel->removeAllChildren();

        this->box({125, 130}, {250, 260}, EDGE);
        this->box({125, 130}, {243, 253}, BODY);
        this->box({125, 240}, {233, 28}, BUTTON);
        char const* titles[3] = {"Auto Layers", "Deco", "Portals & Orbs"};
        this->text(titles[f->view], {118, 241}, 160, "goldFont.fnt");

        f->menu = CCMenu::create();
        f->menu->setPosition({0, 0});
        f->panel->addChild(f->menu, 2);
        this->press("X", {227, 240}, 22, [this] { m_fields->open = false; }, {220, 70, 40});

        if (f->view == 0) this->drawMain();
        else this->drawList();
    }

    void row(float y, std::string const& name) {
        this->box({125, y}, {233, 27}, ROW);
        this->text(name, {54, y}, 78);
    }

    void openList(int view) {
        m_fields->view = view;
        m_fields->page = 0;
    }

    void drawMain() {
        this->row(208, "Blocks");
        this->row(178, "Hazards");
        this->row(148, "Portals/Orbs");
        this->row(118, "Deco");
        this->row(88, "Selected");

        this->stepper(208, num("block-layer"), [](int s) { setNum("block-layer", num("block-layer") + s); });
        this->stepper(178, num("hazard-layer"), [](int s) { setNum("hazard-layer", num("hazard-layer") + s); });
        this->stepper(148, num("portal-layer"), [this](int s) { this->setAll(2, num("portal-layer") + s); });
        this->stepper(118, num("deco-layer"), [this](int s) { this->setAll(1, num("deco-layer") + s); });
        this->press("Edit", {212, 148}, 46, [this] { this->openList(2); });
        this->press("Edit", {212, 118}, 46, [this] { this->openList(1); });

        if (auto object = this->selected()) {
            int id = object->m_objectID;
            auto rules = loadRules();
            int layer = rules.count(id) ? rules[id] : object->m_editorLayer;
            this->stepper(88, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
            this->press("Reset", {212, 88}, 46, [id] {
                auto rules = loadRules();
                rules.erase(id);
                saveRules(rules);
            }, GREY);
        } else {
            this->text("Tap an object", {160, 88}, 120);
        }

        bool on = flag("auto-place");
        this->press(on ? "Auto: ON" : "Auto: OFF", {66, 54}, 108, [on] {
            Mod::get()->setSettingValue<bool>("auto-place", !on);
        }, on ? GREEN : GREY);
        this->press("Sort Level", {184, 54}, 108, [this] { this->confirmSort(); });

        this->text("Button size", {52, 22}, 78);
        this->press("-", {112, 22}, 22, [this] { this->resize(-0.1); });
        this->press("+", {140, 22}, 22, [this] { this->resize(0.1); });
        this->press("Hide Mod", {200, 22}, 76, [] {
            Mod::get()->setSettingValue<bool>("enabled", false);
        }, GREY);
    }

    void drawList() {
        int view = m_fields->view;
        char const* key = view == 1 ? "deco-layer" : "portal-layer";
        std::map<int, int> found;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (view == 1 ? isDeco(object) : isPortal(object)) found[object->m_objectID]++;
        }
        auto rules = loadRules();
        int pages = std::max(1, (static_cast<int>(found.size()) + 3) / 4);
        m_fields->page = std::clamp(m_fields->page, 0, pages - 1);

        int index = 0;
        for (auto const& [id, count] : found) {
            int line = index++ - m_fields->page * 4;
            if (line < 0 || line >= 4) continue;
            float y = 208 - line * 30;
            this->box({125, y}, {233, 27}, ROW);
            if (auto icon = GameObject::createWithKey(id)) {
                auto size = icon->getContentSize();
                icon->setScale(22.f / std::max({size.width, size.height, 1.f}));
                icon->setPosition({28, y});
                m_fields->panel->addChild(icon, 1);
            }
            this->text(fmt::format("x{}", count), {70, y}, 40);
            int layer = rules.count(id) ? rules[id] : num(key);
            this->stepper(y, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
        }
        if (found.empty()) this->text("None in this level yet", {125, 163}, 200);

        this->press("<", {28, 86}, 34, [this] { m_fields->page--; });
        this->text(fmt::format("Page {}/{}", m_fields->page + 1, pages), {125, 86}, 100);
        this->press(">", {222, 86}, 34, [this] { m_fields->page++; });

        this->row(52, "Set all");
        this->stepper(52, num(key), [this, view, key](int s) { this->setAll(view, num(key) + s); });
        this->press("Back", {125, 20}, 120, [this] { m_fields->view = 0; });
    }

    void setObject(int id, int layer) {
        layer = std::clamp(layer, 0, 999);
        auto rules = loadRules();
        rules[id] = layer;
        saveRules(rules);
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (object->m_objectID == id) object->m_editorLayer = layer;
        }
    }

    // view 1 = all deco, view 2 = all portals and orbs
    void setAll(int view, int layer) {
        layer = std::clamp(layer, 0, 999);
        setNum(view == 1 ? "deco-layer" : "portal-layer", layer);
        if (view == 1) Mod::get()->setSettingValue<bool>("sort-deco", true);
        auto rules = loadRules();
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (!(view == 1 ? isDeco(object) : isPortal(object))) continue;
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
        if (f->dragging == f->panel) {
            Mod::get()->setSavedValue<float>("panel-x", position.x);
            Mod::get()->setSavedValue<float>("panel-y", position.y);
        } else if (f->moved) {
            setNum("button-x", position.x / size.width * 100);
            setNum("button-y", position.y / size.height * 100);
        } else {
            f->open = !f->open;
            f->dirty = true;
            if (f->open) { // pop-open animation
                f->panel->stopAllActions();
                f->panel->setScale(0.7f);
                f->panel->runAction(CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)));
            }
        }
        f->dragging = nullptr;
    }

    void ccTouchCancelled(CCTouch* touch, CCEvent* event) {
        if (!m_fields->dragging) return EditorUI::ccTouchCancelled(touch, event);
        m_fields->dragging = nullptr;
    }
};
