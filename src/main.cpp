#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>

using namespace geode::prelude;
using Rules = std::map<int, int>;

static ccColor3B const EDGE {0, 0, 0}, BODY {28, 28, 34}, ROW {44, 44, 54},
    HEADER {24, 34, 56}, GREY {42, 68, 112}, LIGHT {138, 98, 30}, GREEN {44, 112, 38};

enum Category { BLOCKS, HAZARDS, PORTALS, ORBS, TRIGGERS, DECO, NONE };
static char const* const NAMES[] = {"Blocks", "Hazards", "Portals", "Orbs", "Triggers", "Deco"};
static char const* const KEYS[] = {
    "block-layer", "hazard-layer", "all-portal-layer", "orb-layer", "trigger-layer", "deco-layer"
};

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

static Category categoryOf(GameObject* object) {
    switch (object->m_objectID) { // speed portals and teleport exit
        case 200: case 201: case 202: case 203: case 1334: case 749: return PORTALS;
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
            return PORTALS;
        case GameObjectType::YellowJumpRing: case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing: case GameObjectType::GravityRing:
        case GameObjectType::GreenRing: case GameObjectType::DropRing:
        case GameObjectType::CustomRing: case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing: case GameObjectType::SpiderOrb:
        case GameObjectType::TeleportOrb:
            return ORBS;
        default:
            break;
    }
    if (object->m_isTrigger) return TRIGGERS;

    switch (object->m_objectType) {
        case GameObjectType::Solid: case GameObjectType::Slope:
            return BLOCKS;
        case GameObjectType::Hazard: case GameObjectType::AnimatedHazard:
            return HAZARDS;
        case GameObjectType::Decoration:
            return DECO;
        default:
            return NONE;
    }
}

// returns -1 if the object should be left alone
static int layerFor(GameObject* object, Rules const& rules) {
    auto found = rules.find(object->m_objectID);
    if (found != rules.end()) return found->second;
    auto category = categoryOf(object);
    return category == NONE ? -1 : num(KEYS[category]);
}

// drawn double size then halved so the corners stay neat
static CCNode* rounded(CCSize size, ccColor3B color) {
    auto box = NineSlice::create("square02b_001.png");
    box->setContentSize(size * 2);
    box->setScale(0.5f);
    box->setColor(color);
    return box;
}

// gold GD font for words, big GD font for numbers and symbols
static void boldText(CCNode* parent, std::string const& value, CCPoint position, float width) {
    bool words = std::any_of(value.begin(), value.end(), [](unsigned char c) {
        return std::isalpha(c);
    });
    auto label = CCLabelBMFont::create(value.c_str(), words ? "goldFont.fnt" : "bigFont.fnt");
    label->limitLabelWidth(width, words ? 0.75f : 0.65f, 0.1f);
    label->setPosition(position);
    parent->addChild(label, 1);
}

static CCNode* buttonFace(std::string const& title, CCSize size, ccColor3B color) {
    auto face = CCNode::create();
    face->setContentSize(size);
    face->setAnchorPoint({0.5f, 0.5f});
    CCPoint center {size.width / 2, size.height / 2};

    auto edge = rounded(size, EDGE);
    edge->setPosition(center);
    face->addChild(edge);

    auto base = rounded({size.width - 4, size.height - 4}, color);
    base->setPosition(center);
    face->addChild(base);

    // lighter top half, like GD's glossy buttons
    ccColor3B shine {
        static_cast<GLubyte>(std::min(color.r + 30, 255)),
        static_cast<GLubyte>(std::min(color.g + 30, 255)),
        static_cast<GLubyte>(std::min(color.b + 30, 255))
    };
    auto top = rounded({size.width - 8, size.height / 2 - 3}, shine);
    top->setPosition({center.x, center.y + size.height / 4 - 1});
    face->addChild(top);

    boldText(face, title, {center.x, center.y + 1}, size.width - 9);
    return face;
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
        int tab = 0;
        int view = NONE; // NONE means tabs, otherwise a category list
        int page = 0;
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto size = CCDirector::get()->getWinSize();

        auto button = buttonFace("Layers", {74, 32}, GREY);
        button->setPosition({
            size.width * num("button-x") / 100.f,
            size.height * num("button-y") / 100.f
        });
        this->addChild(button, 100);
        m_fields->button = button;

        auto panel = CCNode::create();
        panel->setContentSize({320, 250});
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
        f->button->setScale(Mod::get()->getSettingValue<double>("button-size") * 1.5);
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

    void text(std::string const& value, CCPoint position, float width) {
        boldText(m_fields->panel, value, position, width);
    }

    template <class Action>
    void press(std::string const& title, CCPoint position, float width, Action action, ccColor3B color = GREY) {
        auto item = CCMenuItemExt::createSpriteExtra(
            buttonFace(title, {width, 30}, color),
            [this, action](auto) {
                action();
                m_fields->dirty = true;
            }
        );
        item->setPosition(position);
        m_fields->menu->addChild(item);
    }

    template <class Change>
    void stepper(float y, int value, Change change) {
        this->press("-", {118, y}, 32, [change] { change(-1); });
        this->text(std::to_string(value), {152, y}, 32);
        this->press("+", {186, y}, 32, [change] { change(1); });
    }

    void row(float y, std::string const& name) {
        this->box({160, y}, {304, 34}, ROW);
        this->text(name, {55, y}, 86);
    }

    void rebuild() {
        auto f = m_fields.self();
        f->dirty = false;
        f->panel->removeAllChildren();

        this->box({160, 125}, {320, 250}, EDGE);
        this->box({160, 125}, {314, 244}, BODY);
        this->box({160, 228}, {304, 32}, HEADER);
        this->text(f->view == NONE ? "Auto Layers" : NAMES[f->view], {150, 229}, 200);

        f->menu = CCMenu::create();
        f->menu->setPosition({0, 0});
        f->panel->addChild(f->menu, 2);
        this->press("X", {294, 228}, 32, [this] { m_fields->open = false; });

        if (f->view != NONE) return this->drawList();

        char const* tabs[] = {"Basics", "Gameplay", "Tools"};
        for (int i = 0; i < 3; i++) {
            this->press(tabs[i], {58.f + i * 102, 192}, 100, [this, i] {
                m_fields->tab = i;
            }, f->tab == i ? LIGHT : HEADER);
        }

        if (f->tab == 0) {
            this->categoryRow(150, BLOCKS);
            this->categoryRow(112, HAZARDS);
            this->categoryRow(74, DECO);
        } else if (f->tab == 1) {
            this->categoryRow(150, PORTALS);
            this->categoryRow(112, ORBS);
            this->categoryRow(74, TRIGGERS);
        } else {
            this->drawTools();
        }
        this->press("Layer Whole Level", {160, 28}, 220, [this] { this->confirmSort(); }, GREEN);
    }

    void categoryRow(float y, int category) {
        this->row(y, NAMES[category]);
        this->stepper(y, num(KEYS[category]), [this, category](int s) {
            this->setCategory(category, num(KEYS[category]) + s, false);
        });
        this->press("Edit", {260, y}, 74, [this, category] {
            m_fields->view = category;
            m_fields->page = 0;
        });
    }

    void drawTools() {
        this->row(150, "Selected");
        if (auto object = this->selected()) {
            int id = object->m_objectID;
            auto rules = loadRules();
            int layer = rules.count(id) ? rules[id] : object->m_editorLayer;
            this->stepper(150, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
            this->press("Reset", {260, 150}, 74, [id] {
                auto rules = loadRules();
                rules.erase(id);
                saveRules(rules);
            });
        } else {
            this->text("Tap an object", {204, 150}, 170);
        }

        this->row(112, "Auto");
        bool on = flag("auto-place");
        this->press(on ? "ON" : "OFF", {152, 112}, 100, [on] {
            Mod::get()->setSettingValue<bool>("auto-place", !on);
        }, on ? GREEN : GREY);

        this->row(74, "Button");
        this->press("Smaller", {140, 74}, 90, [this] { this->resize(-0.1); });
        this->press("Bigger", {240, 74}, 90, [this] { this->resize(0.1); });
    }

    void drawList() {
        int view = m_fields->view;
        std::map<int, int> found;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (categoryOf(object) == view) found[object->m_objectID]++;
        }
        auto rules = loadRules();
        int pages = std::max(1, (static_cast<int>(found.size()) + 3) / 4);
        m_fields->page = std::clamp(m_fields->page, 0, pages - 1);

        int index = 0;
        for (auto const& [id, count] : found) {
            int line = index++ - m_fields->page * 4;
            if (line < 0 || line >= 4) continue;
            float y = 192 - line * 34;
            this->box({160, y}, {304, 32}, ROW);
            if (auto icon = GameObject::createWithKey(id)) {
                auto size = icon->getContentSize();
                icon->setScale(24.f / std::max({size.width, size.height, 1.f}));
                icon->setPosition({30, y});
                m_fields->panel->addChild(icon, 1);
            }
            this->text(fmt::format("x{}", count), {76, y}, 44);
            int layer = rules.count(id) ? rules[id] : num(KEYS[view]);
            this->stepper(y, layer, [this, id, layer](int s) { this->setObject(id, layer + s); });
        }
        if (found.empty()) this->text("None in this level yet", {160, 140}, 260);

        this->press("<", {34, 56}, 44, [this] { m_fields->page--; });
        this->text(fmt::format("Page {}/{}", m_fields->page + 1, pages), {160, 56}, 130);
        this->press(">", {286, 56}, 44, [this] { m_fields->page++; });

        this->row(21, "Set all");
        this->stepper(21, num(KEYS[view]), [this, view](int s) {
            this->setCategory(view, num(KEYS[view]) + s, true);
        });
        this->press("Back", {260, 21}, 74, [this] { m_fields->view = NONE; });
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

    // clearRules also resets objects that had their own layer
    void setCategory(int category, int layer, bool clearRules) {
        layer = std::clamp(layer, 0, 999);
        setNum(KEYS[category], layer);
        auto rules = loadRules();
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (categoryOf(object) != category) continue;
            if (clearRules) rules.erase(object->m_objectID);
            if (!rules.count(object->m_objectID)) object->m_editorLayer = layer;
        }
        if (clearRules) saveRules(rules);
    }

    void resize(double step) {
        double size = Mod::get()->getSettingValue<double>("button-size");
        Mod::get()->setSettingValue<double>("button-size", std::clamp(size + step, 0.3, 1.5));
    }

    void confirmSort() {
        createQuickPopup("Auto Layers", "Layer the whole level? <cr>This can't be undone.</c>",
            "Cancel", "Layer", [this](auto, bool yes) {
                if (!yes) return;
                auto rules = loadRules();
                int moved = 0;
                for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
                    int target = layerFor(object, rules);
                    if (target < 0) continue;
                    object->m_editorLayer = target;
                    moved++;
                }
                m_fields->dirty = true;
                Notification::create(
                    fmt::format("Layered {} objects", moved), NotificationIcon::Success
                )->show();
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
            if (f->open) {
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
