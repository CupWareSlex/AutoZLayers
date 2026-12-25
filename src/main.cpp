#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

using namespace geode::prelude;

// Groups used to remember what the mod did, so Undo works after a restart
constexpr int TAG_ADDED = 9999;   // deco we placed
constexpr int TAG_HIDDEN = 9998;  // blocks we hid
constexpr int TAG_PAINTED = 9997; // spikes/slopes we painted white

// Object IDs (change here to restyle)
constexpr int ID_SQUARE = 211;  // solid square
constexpr int ID_LINE = 468;    // 30x2 line
constexpr int ID_INNER = 69;    // outline square
constexpr int ID_STAR = 54;     // star
constexpr int COLOR_BLACK = 1010;
constexpr int COLOR_WHITE = 1011;

static bool opt(char const* key, bool def) {
    return Mod::get()->getSavedValue<bool>(key, def);
}

static bool hasGroup(GameObject* o, int id) {
    if (!o->m_groups) return false;
    for (int i = 0; i < o->m_groupCount; i++)
        if (o->m_groups->at(i) == id) return true;
    return false;
}

static std::set<int> skipIDs() {
    std::set<int> out;
    int n = 0;
    bool digit = false;
    auto text = Mod::get()->getSavedValue<std::string>("skip-ids", "94") + ",";
    for (char c : text) {
        if (c >= '0' && c <= '9') {
            n = std::min(n * 10 + (c - '0'), 100000);
            digit = true;
        } else {
            if (digit) out.insert(n);
            n = 0;
            digit = false;
        }
    }
    return out;
}

static long long cellKey(int x, int y) {
    return (static_cast<long long>(x) << 32) ^ static_cast<unsigned int>(y);
}
static int cellOf(float v) { return static_cast<int>(std::floor(v / 30.f)); }

static std::vector<GameObject*> allObjects(LevelEditorLayer* lel) {
    std::vector<GameObject*> out;
    for (auto o : CCArrayExt<GameObject*>(lel->m_objects)) out.push_back(o);
    return out;
}

static void alert(char const* title, std::string const& text) {
    FLAlertLayer::create(title, text, "OK")->show();
}

static bool place(LevelEditorLayer* lel, int id, CCPoint pos, float sx, float sy,
                  float rot, ZLayer layer, int order, int& count) {
    auto o = lel->createObject(id, pos, true);
    if (!o) return false;
    o->updateCustomScaleX(sx);
    o->updateCustomScaleY(sy);
    o->setRotation(rot);
    if (o->m_baseColor) o->m_baseColor->m_colorID = COLOR_WHITE;
    if (o->m_detailColor) o->m_detailColor->m_colorID = COLOR_WHITE;
    o->m_zLayer = layer;
    o->m_zOrder = order;
    lel->addToGroup(o, TAG_ADDED, false);
    count++;
    return true;
}

static void decorate(EditorUI* ui) {
    auto lel = ui->m_editorLayer;
    auto skip = skipIDs();
    auto objects = allObjects(lel);

    std::set<GameObject*> selected;
    if (opt("selection", false)) {
        if (auto arr = ui->getSelectedObjects())
            for (auto o : CCArrayExt<GameObject*>(arr)) selected.insert(o);
        if (selected.empty()) return alert("Auto Deco", "Nothing is selected.");
    }

    // Every block (for outlines) and everything that counts as "on a block"
    std::set<long long> solidCells;
    std::unordered_map<long long, std::vector<CCRect>> covers;
    for (auto o : objects) {
        if (hasGroup(o, TAG_ADDED)) continue;
        auto pos = o->getPosition();
        if (o->m_objectType == GameObjectType::Solid)
            solidCells.insert(cellKey(cellOf(pos.x), cellOf(pos.y)));

        bool black = skip.count(o->m_objectID) ||
            (o->m_baseColor && o->m_baseColor->m_colorID == COLOR_BLACK);
        bool deco = opt("skip-decorated", true) &&
            o->m_objectType == GameObjectType::Decoration;
        if (!black && !deco) continue;

        CCRect r = o->getObjectRect();
        int x1 = cellOf(r.getMinX()), x2 = std::min(cellOf(r.getMaxX()), x1 + 100);
        int y1 = cellOf(r.getMinY()), y2 = std::min(cellOf(r.getMaxY()), y1 + 100);
        for (int x = x1; x <= x2; x++)
            for (int y = y1; y <= y2; y++) covers[cellKey(x, y)].push_back(r);
    }

    auto covered = [&](GameObject* o) {
        CCRect r = o->getObjectRect();
        // shrink so objects that only touch an edge don't count
        CCRect in(r.origin.x + 2, r.origin.y + 2,
                  std::max(r.size.width - 4, 1.f), std::max(r.size.height - 4, 1.f));
        for (int x = cellOf(in.getMinX()); x <= cellOf(in.getMaxX()); x++)
            for (int y = cellOf(in.getMinY()); y <= cellOf(in.getMaxY()); y++) {
                auto it = covers.find(cellKey(x, y));
                if (it == covers.end()) continue;
                for (auto const& c : it->second)
                    if (c.intersectsRect(in)) return true;
            }
        return false;
    };

    int added = 0, painted = 0;
    for (auto o : objects) {
        if (!selected.empty() && !selected.count(o)) continue;
        if (hasGroup(o, TAG_ADDED) || hasGroup(o, TAG_HIDDEN) ||
            hasGroup(o, TAG_PAINTED)) continue;
        if (o->m_isHide || skip.count(o->m_objectID) || o->m_groupCount >= 10) continue;
        if (o->m_baseColor && o->m_baseColor->m_colorID == COLOR_BLACK) continue;

        auto type = o->m_objectType;
        bool block = type == GameObjectType::Solid;
        bool shape = type == GameObjectType::Hazard ||
            type == GameObjectType::AnimatedHazard || type == GameObjectType::Slope;
        if ((!block && !shape) || covered(o)) continue;

        if (shape) {
            // Paint spikes and slopes, only if they still use their default colour
            if (opt("paint", true) && o->m_baseColor && o->m_baseColor->m_colorID == 0) {
                o->m_baseColor->m_colorID = COLOR_WHITE;
                lel->addToGroup(o, TAG_PAINTED, false);
                painted++;
            }
            continue;
        }

        CCRect r = o->getObjectRect();
        CCPoint mid(r.getMidX(), r.getMidY());
        float w = r.size.width, h = r.size.height;
        if (w <= 0 || h <= 0) continue;

        if (!place(lel, ID_SQUARE, mid, w / 30.f, h / 30.f, 0, ZLayer::B1, 1, added))
            return alert("Auto Deco failed", "Could not create deco objects. Press Undo.");
        o->m_isHide = true;
        lel->addToGroup(o, TAG_HIDDEN, false);

        int cx = cellOf(o->getPosition().x), cy = cellOf(o->getPosition().y);
        if (opt("outline", true)) {
            auto open = [&](int dx, int dy) { return !solidCells.count(cellKey(cx + dx, cy + dy)); };
            if (open(0, 1))  place(lel, ID_LINE, {mid.x, r.getMaxY() - 1}, w / 30.f, 1, 0, ZLayer::T1, 2, added);
            if (open(0, -1)) place(lel, ID_LINE, {mid.x, r.getMinY() + 1}, w / 30.f, 1, 0, ZLayer::T1, 2, added);
            if (open(-1, 0)) place(lel, ID_LINE, {r.getMinX() + 1, mid.y}, h / 30.f, 1, 90, ZLayer::T1, 2, added);
            if (open(1, 0))  place(lel, ID_LINE, {r.getMaxX() - 1, mid.y}, h / 30.f, 1, 90, ZLayer::T1, 2, added);
        }
        if (opt("inner", false))
            place(lel, ID_INNER, mid, w / 45.f, h / 45.f, 0, ZLayer::T1, 3, added);
        // about 1 star per 12 blocks, in the empty space above
        if (opt("stars", false) && ((cx * 7 + cy * 13) % 12 == 0) &&
            !solidCells.count(cellKey(cx, cy + 3)))
            place(lel, ID_STAR, {mid.x, mid.y + 90}, .6f, .6f, 0, ZLayer::B3, 0, added);
    }

    ui->deselectAll();
    ui->updateButtons();
    if (!added && !painted)
        return alert("Auto Deco", "Nothing to decorate. Blocks may already be covered, black, hidden or decorated.");
    Notification::create(fmt::format("Added {} deco, painted {}", added, painted),
                         NotificationIcon::Success)->show();
}

static void undo(EditorUI* ui) {
    auto lel = ui->m_editorLayer;
    ui->deselectAll();
    int changed = 0;
    for (auto o : allObjects(lel)) {
        if (hasGroup(o, TAG_ADDED)) {
            lel->removeObject(o, true);
            changed++;
            continue;
        }
        if (hasGroup(o, TAG_HIDDEN)) {
            o->m_isHide = false;
            lel->removeFromGroup(o, TAG_HIDDEN);
            changed++;
        }
        if (hasGroup(o, TAG_PAINTED)) {
            if (o->m_baseColor) o->m_baseColor->m_colorID = 0;
            lel->removeFromGroup(o, TAG_PAINTED);
            changed++;
        }
    }
    ui->updateButtons();
    Notification::create(changed ? "Deco removed" : "Nothing to undo")->show();
}

class DecoPopup : public geode::Popup {
    EditorUI* m_ui = nullptr;

    void toggle(char const* key, char const* name, bool def, CCPoint pos) {
        auto t = CCMenuItemExt::createTogglerWithStandardSprites(.7f, [key, def](CCMenuItemToggler* item) {
            Mod::get()->setSavedValue<bool>(key, !item->isToggled());
        });
        t->toggle(opt(key, def));
        t->setPosition(pos);
        m_buttonMenu->addChild(t);
        auto label = CCLabelBMFont::create(name, "bigFont.fnt");
        label->setScale(.4f);
        label->setAnchorPoint({0, .5f});
        label->setPosition({pos.x + 18, pos.y});
        m_mainLayer->addChild(label);
    }

    void button(char const* name, char const* bg, CCPoint pos, void (*fn)(EditorUI*)) {
        auto b = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create(name, "goldFont.fnt", bg, .9f),
            [this, fn](CCMenuItemSpriteExtra*) {
                auto ui = m_ui;
                auto run = fn;
                this->onClose(nullptr);
                run(ui);
            });
        b->setPosition(pos);
        m_buttonMenu->addChild(b);
    }

    bool init(EditorUI* ui) {
        if (!Popup::init(360.f, 250.f)) return false;
        m_ui = ui;
        this->setTitle("Auto Deco");

        toggle("outline", "Outline", true, {40, 190});
        toggle("inner", "Inner detail", false, {40, 158});
        toggle("stars", "Stars", false, {40, 126});
        toggle("paint", "Spikes + slopes", true, {190, 190});
        toggle("skip-decorated", "Skip decorated", true, {190, 158});
        toggle("selection", "Selection only", false, {190, 126});

        auto label = CCLabelBMFont::create("Black / skip IDs", "goldFont.fnt");
        label->setScale(.5f);
        label->setPosition({180, 98});
        m_mainLayer->addChild(label);

        auto input = TextInput::create(220.f, "94");
        input->setCommonFilter(CommonFilter::Any);
        input->setString(Mod::get()->getSavedValue<std::string>("skip-ids", "94"));
        input->setCallback([](std::string const& s) {
            Mod::get()->setSavedValue<std::string>("skip-ids", s);
        });
        input->setPosition({180, 72});
        m_mainLayer->addChild(input);

        button("Decorate", "GJ_button_01.png", {120, 30}, decorate);
        button("Undo", "GJ_button_06.png", {255, 30}, undo);
        return true;
    }

public:
    static DecoPopup* create(EditorUI* ui) {
        auto p = new DecoPopup();
        if (p->init(ui)) {
            p->autorelease();
            return p;
        }
        delete p;
        return nullptr;
    }
};

// Draggable editor button: tap opens the popup, drag moves it
class DecoButton : public CCLayer {
    EditorUI* m_ui = nullptr;
    CCSprite* m_sprite = nullptr;
    CCPoint m_start, m_origin;
    bool m_dragged = false;

    bool init(EditorUI* ui) {
        if (!CCLayer::init()) return false;
        m_ui = ui;
        auto win = CCDirector::get()->getWinSize();
        m_sprite = CCSprite::createWithSpriteFrameName("GJ_paintBtn_001.png");
        if (!m_sprite) return false;
        m_sprite->setScale(.8f);
        m_sprite->setPosition({
            Mod::get()->getSavedValue<float>("btn-x", 60.f),
            Mod::get()->getSavedValue<float>("btn-y", win.height - 70.f)
        });
        this->addChild(m_sprite);
        this->setTouchEnabled(true);
        return true;
    }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -200, true);
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!this->isVisible() || !m_ui->isVisible()) return false;
        m_start = this->convertToNodeSpace(touch->getLocation());
        if (!m_sprite->boundingBox().containsPoint(m_start)) return false;
        m_origin = m_sprite->getPosition();
        m_dragged = false;
        return true;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        auto delta = this->convertToNodeSpace(touch->getLocation()) - m_start;
        if (ccpLength(delta) > 8.f) m_dragged = true;
        if (m_dragged) m_sprite->setPosition(m_origin + delta);
    }

    void ccTouchEnded(CCTouch*, CCEvent*) override {
        if (m_dragged) {
            Mod::get()->setSavedValue<float>("btn-x", m_sprite->getPositionX());
            Mod::get()->setSavedValue<float>("btn-y", m_sprite->getPositionY());
        } else if (auto p = DecoPopup::create(m_ui)) {
            p->show();
        }
    }

public:
    static DecoButton* create(EditorUI* ui) {
        auto b = new DecoButton();
        if (b->init(ui)) {
            b->autorelease();
            return b;
        }
        delete b;
        return nullptr;
    }
};

class $modify(EditorUI) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;
        if (auto b = DecoButton::create(this)) this->addChild(b, 100);
        return true;
    }
};
