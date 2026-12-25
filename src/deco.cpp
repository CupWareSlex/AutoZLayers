#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

// color channels used by the built in templates
static int const GLOW = 991, ACCENT = 992, DARK = 993, SOFT = 994;
static int const MARK = 777; // editor layer 2 value that tags generated deco

static char const* const TEMPLATES[] = {"Neon", "Tech", "Crystal", "Stripes", "Mine"};
static char const* const COLORS[] = {"Blue", "Lava", "Toxic", "Purple", "White", "Custom"};

// id 0 means "a copy of the block or spike underneath"
struct Piece {
    int id; float x, y, sx, sy, rot; int flipX, flipY, color, depth;
};

static std::vector<Piece> blockPieces(int style) {
    if (style == 0) return { // Neon: double glow, dark center, diamond
        {0, 0, 0, 1.3f, 1.3f, 0, 0, 0, SOFT, 3}, {0, 0, 0, 1.14f, 1.14f, 0, 0, 0, GLOW, 3},
        {0, 0, 0, .82f, .82f, 0, 0, 0, DARK, 5}, {0, 0, 0, .4f, .4f, 45, 0, 0, GLOW, 7}};
    if (style == 1) return { // Tech: four corner panels and a core
        {0, 0, 0, 1.2f, 1.2f, 0, 0, 0, SOFT, 3},
        {0, -8, -8, .26f, .26f, 0, 0, 0, ACCENT, 5}, {0, 8, -8, .26f, .26f, 0, 0, 0, ACCENT, 5},
        {0, -8, 8, .26f, .26f, 0, 0, 0, ACCENT, 5}, {0, 8, 8, .26f, .26f, 0, 0, 0, ACCENT, 5},
        {0, 0, 0, .34f, .34f, 0, 0, 0, GLOW, 7}};
    if (style == 2) return { // Crystal: stacked diamonds
        {0, 0, 0, 1.12f, 1.12f, 0, 0, 0, GLOW, 3}, {0, 0, 0, .68f, .68f, 45, 0, 0, ACCENT, 5},
        {0, 0, 0, .46f, .46f, 45, 0, 0, DARK, 7}, {0, 0, 0, .2f, .2f, 45, 0, 0, GLOW, 9}};
    return { // Stripes: three glowing bars
        {0, 0, 0, 1.22f, 1.22f, 0, 0, 0, SOFT, 3},
        {0, 0, -8, .84f, .13f, 0, 0, 0, ACCENT, 5}, {0, 0, 0, .84f, .13f, 0, 0, 0, GLOW, 7},
        {0, 0, 8, .84f, .13f, 0, 0, 0, ACCENT, 5}};
}

static std::vector<Piece> spikePieces(int style) {
    if (style == 0) return {
        {0, 0, 0, 1.45f, 1.45f, 0, 0, 0, SOFT, 3}, {0, 0, 0, 1.2f, 1.2f, 0, 0, 0, GLOW, 3},
        {0, 0, -3, .62f, .62f, 0, 0, 0, DARK, 5}, {0, 0, -5, .28f, .28f, 0, 0, 0, GLOW, 7}};
    if (style == 1) return {
        {0, 0, 0, 1.22f, 1.22f, 0, 0, 0, GLOW, 3}, {0, 0, -3, .55f, .55f, 0, 0, 0, ACCENT, 5},
        {1, 0, -13, .9f, .14f, 0, 0, 0, GLOW, 7}};
    if (style == 2) return {
        {0, 0, 0, 1.35f, 1.35f, 0, 0, 0, SOFT, 3}, {0, 0, -2, .45f, .8f, 0, 0, 0, ACCENT, 5},
        {0, 0, -4, .2f, .5f, 0, 0, 0, DARK, 7}};
    return {
        {0, 0, 0, 1.22f, 1.22f, 0, 0, 0, GLOW, 3}, {1, 0, -9, .5f, .1f, 0, 0, 0, ACCENT, 5},
        {1, 0, -3, .32f, .1f, 0, 0, 0, ACCENT, 5}, {1, 0, 3, .14f, .1f, 0, 0, 0, ACCENT, 5}};
}

// the player's own design is saved as text
static std::vector<Piece> myPieces(char const* key) {
    std::vector<Piece> pieces;
    std::stringstream list(Mod::get()->getSavedValue<std::string>(key, ""));
    std::string line;
    while (std::getline(list, line, ';')) {
        Piece p;
        if (std::sscanf(line.c_str(), "%d %f %f %f %f %f %d %d %d %d", &p.id, &p.x, &p.y,
            &p.sx, &p.sy, &p.rot, &p.flipX, &p.flipY, &p.color, &p.depth) == 10) pieces.push_back(p);
    }
    return pieces;
}

static bool isOurs(GameObject* object) {
    if (!object->m_isNoTouch) return false;
    if (object->m_editorLayer2 == MARK) return true;
    int color = object->m_baseColor ? object->m_baseColor->m_colorID : 0;
    return color >= GLOW && color <= SOFT; // deco from the last version
}

static bool isLayout(GameObject* object) {
    auto type = object->m_objectType;
    return !object->m_isNoTouch && object->m_objectID != 94
        && (type == GameObjectType::Solid || type == GameObjectType::Hazard);
}

static CCNode* decoFace(char const* title, float width, char const* texture) {
    auto face = CCNode::create();
    face->setContentSize({width, 30});
    face->setAnchorPoint({0.5f, 0.5f});
    auto back = NineSlice::create(texture);
    back->setContentSize({width / 0.7f, 30 / 0.7f});
    back->setScale(0.7f);
    back->setPosition({width / 2, 15});
    face->addChild(back);
    auto label = CCLabelBMFont::create(title, "bigFont.fnt");
    label->limitLabelWidth(width - 8, 0.5f, 0.1f);
    label->setPosition({width / 2, 17});
    face->addChild(label);
    return face;
}

class $modify(DecoUI, EditorUI) {
    struct Fields {
        CCMenu* toggle = nullptr;
        CCNode* panel = nullptr;
        bool open = false, blocking = false;
    };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto size = CCDirector::get()->getWinSize();

        auto toggle = CCMenu::create();
        toggle->setPosition({0, 0});
        auto item = CCMenuItemExt::createSpriteExtra(decoFace("Deco", 60, "GJ_button_01.png"), [this](auto) {
            m_fields->open = !m_fields->open;
            this->rebuildDeco();
        });
        item->setPosition({size.width * 0.68f, size.height - 55});
        toggle->addChild(item);
        this->addChild(toggle, 102);
        m_fields->toggle = toggle;

        auto panel = CCNode::create();
        panel->setContentSize({340, 200});
        panel->setAnchorPoint({0.5f, 0.5f});
        panel->setPosition({size.width / 2, size.height / 2});
        panel->setVisible(false);
        this->addChild(panel, 103);
        m_fields->panel = panel;

        this->schedule(schedule_selector(DecoUI::watchDeco));
        return true;
    }

    void watchDeco(float) {
        bool editing = m_editorLayer->m_playbackMode == PlaybackMode::Not;
        m_fields->toggle->setVisible(editing);
        m_fields->panel->setVisible(editing && m_fields->open);
    }

    template <class Action>
    void decoButton(CCMenu* menu, char const* title, CCPoint position, float width, Action action, char const* texture) {
        auto item = CCMenuItemExt::createSpriteExtra(decoFace(title, width, texture), action);
        item->setPosition(position);
        menu->addChild(item);
    }

    // rebuilt one frame later so a button is never removed while it is being pressed
    void rebuildDeco() {
        this->scheduleOnce(schedule_selector(DecoUI::drawDeco), 0.f);
    }

    void drawDeco(float) {
        auto panel = m_fields->panel;
        panel->removeAllChildren();
        panel->setVisible(m_fields->open);

        auto back = NineSlice::create("GJ_square01.png");
        back->setContentSize({340 / 0.8f, 200 / 0.8f});
        back->setScale(0.8f);
        back->setPosition({170, 100});
        panel->addChild(back);

        auto title = CCLabelBMFont::create("Auto Deco", "bigFont.fnt");
        title->setScale(0.55f);
        title->setPosition({170, 179});
        panel->addChild(title);

        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        panel->addChild(menu);

        int style = Mod::get()->getSavedValue<int>("style", 0);
        int color = Mod::get()->getSavedValue<int>("preset", 0);
        for (int i = 0; i < 5; i++) {
            this->decoButton(menu, TEMPLATES[i], {42.f + i * 64, 143}, 62, [this, i](auto) {
                Mod::get()->setSavedValue<int>("style", i);
                this->refreshDeco();
            }, i == style ? "GJ_button_02.png" : "GJ_button_04.png");
        }
        for (int i = 0; i < 6; i++) {
            this->decoButton(menu, COLORS[i], {35.f + i * 54, 105}, 52, [this, i](auto) {
                Mod::get()->setSavedValue<int>("preset", i);
                this->applyColors();
                this->rebuildDeco();
            }, i == color ? "GJ_button_02.png" : "GJ_button_04.png");
        }
        this->decoButton(menu, "Add Deco", {95, 66}, 130, [this](auto) { this->addDeco(); }, "GJ_button_01.png");
        this->decoButton(menu, "Clear Deco", {245, 66}, 130, [this](auto) { this->clearDeco(); }, "GJ_button_06.png");
        this->decoButton(menu, "Save Selection as Mine", {170, 27}, 250, [this](auto) { this->saveMine(); }, "GJ_button_01.png");
        this->decoButton(menu, "X", {314, 178}, 30, [this](auto) {
            m_fields->open = false;
            m_fields->panel->setVisible(false);
        }, "GJ_button_06.png");
    }

    // redo existing deco so a new template shows right away
    void refreshDeco() {
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (isOurs(object)) {
                this->addDeco();
                break;
            }
        }
        this->rebuildDeco();
    }

    void setChannel(int channel, ccColor3B color, bool blending, float opacity) {
        auto action = m_editorLayer->m_effectManager->getColorAction(channel);
        if (!action) return;
        // all three colors must match or the game puts the old one back
        action->m_color = color;
        action->m_fromColor = color;
        action->m_toColor = color;
        action->m_duration = 0.f;
        action->m_blending = blending;
        action->m_currentOpacity = opacity;
        action->m_fromOpacity = opacity;
        action->m_toOpacity = opacity;
        action->m_copyID = 0;
    }

    void applyColors() {
        int preset = Mod::get()->getSavedValue<int>("preset", 0) % 6;
        ccColor3B glow[] = {{0, 200, 255}, {255, 70, 0}, {60, 255, 40}, {175, 50, 255}, {255, 255, 255}};
        ccColor3B accent[] = {{170, 240, 255}, {255, 200, 40}, {210, 255, 90}, {255, 130, 240}, {255, 255, 255}};
        ccColor3B dark[] = {{5, 30, 70}, {60, 8, 0}, {5, 50, 10}, {35, 5, 60}, {40, 40, 45}};
        ccColor3B main, second, shade;
        if (preset == 5) {
            main = Mod::get()->getSettingValue<ccColor3B>("custom-glow");
            second = Mod::get()->getSettingValue<ccColor3B>("custom-accent");
            shade = {static_cast<GLubyte>(main.r / 4), static_cast<GLubyte>(main.g / 4), static_cast<GLubyte>(main.b / 4)};
        } else {
            main = glow[preset];
            second = accent[preset];
            shade = dark[preset];
        }
        this->setChannel(GLOW, main, true, 0.55f);
        this->setChannel(SOFT, main, true, 0.22f);
        this->setChannel(ACCENT, second, false, 1.f);
        this->setChannel(DARK, shade, false, 1.f);
        m_editorLayer->updateLevelColors();
    }

    std::string build(GameObject* source, Piece const& p) {
        float angle = source->getRotation() * 3.14159265f / 180.f;
        bool flipX = source->isFlipX(), flipY = source->isFlipY();
        float x = (flipX ? -p.x : p.x) * source->m_scaleX;
        float y = (flipY ? -p.y : p.y) * source->m_scaleY;
        auto base = source->getPosition();
        float worldX = base.x + x * std::cos(angle) + y * std::sin(angle);
        float worldY = base.y - x * std::sin(angle) + y * std::cos(angle);
        float turn = source->getRotation() + (flipX != flipY ? -p.rot : p.rot);
        int layer = static_cast<int>(Mod::get()->getSettingValue<int64_t>("deco-layer"));

        // saved level text puts y 90 units lower than the editor does
        auto text = fmt::format(
            "1,{},2,{:.2f},3,{:.2f},4,{},5,{},6,{:.1f},20,{},24,{},61,{},121,1,128,{:.3f},129,{:.3f}",
            p.id ? p.id : source->m_objectID, worldX, worldY - 90.f,
            flipX != (p.flipX != 0) ? 1 : 0, flipY != (p.flipY != 0) ? 1 : 0, turn,
            layer, p.depth, MARK, source->m_scaleX * p.sx, source->m_scaleY * p.sy
        );
        if (p.color > 0) text += fmt::format(",21,{},22,{}", p.color, p.color);
        return text + ";";
    }

    void addDeco() {
        this->clearDeco(); // never stack deco twice
        int style = Mod::get()->getSavedValue<int>("style", 0);
        auto blocks = style == 4 ? myPieces("my-block") : blockPieces(style);
        auto spikes = style == 4 ? myPieces("my-spike") : spikePieces(style);

        std::string level;
        int count = 0;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (!isLayout(object)) continue;
            auto const& pieces = object->m_objectType == GameObjectType::Hazard ? spikes : blocks;
            if (pieces.empty()) continue;
            for (auto const& piece : pieces) level += this->build(object, piece);
            count++;
        }
        if (count == 0) {
            auto reason = style == 4 ? "Save your own design first" : "No blocks or spikes found";
            Notification::create(reason, NotificationIcon::Error)->show();
            return;
        }
        this->applyColors();
        m_editorLayer->createObjectsFromString(level, true, true);
        m_editorLayer->updateLevelColors();
        Notification::create(fmt::format("Decorated {} objects", count), NotificationIcon::Success)->show();
    }

    void clearDeco() {
        this->deselectAll();
        std::vector<GameObject*> old;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (isOurs(object)) old.push_back(object);
        }
        for (auto object : old) m_editorLayer->removeObject(object, true);
    }

    // selection = one layout block or spike plus the deco placed on it
    void saveMine() {
        std::vector<GameObject*> picked;
        if (m_selectedObjects) {
            for (auto object : CCArrayExt<GameObject*>(m_selectedObjects)) picked.push_back(object);
        }
        GameObject* base = nullptr;
        for (auto object : picked) {
            if (isLayout(object)) { base = object; break; }
        }
        if (!base || picked.size() < 2) {
            Notification::create("Select a block or spike AND its deco", NotificationIcon::Error)->show();
            return;
        }
        std::string saved;
        for (auto object : picked) {
            if (object == base) continue;
            auto offset = object->getPosition() - base->getPosition();
            saved += fmt::format("{} {} {} {} {} {} {} {} {} {};",
                object->m_objectID, offset.x, offset.y,
                object->m_scaleX / base->m_scaleX, object->m_scaleY / base->m_scaleY,
                object->getRotation(), object->isFlipX() ? 1 : 0, object->isFlipY() ? 1 : 0,
                object->m_baseColor ? object->m_baseColor->m_colorID : 0,
                static_cast<int>(object->m_zLayer));
        }
        bool spike = base->m_objectType == GameObjectType::Hazard;
        Mod::get()->setSavedValue<std::string>(spike ? "my-spike" : "my-block", saved);
        Mod::get()->setSavedValue<int>("style", 4);
        Notification::create(spike ? "Saved your spike design" : "Saved your block design",
            NotificationIcon::Success)->show();
        this->rebuildDeco();
    }

    // taps on the panel must not place objects behind it
    bool ccTouchBegan(CCTouch* touch, CCEvent* event) {
        auto panel = m_fields->panel;
        if (panel && panel->isVisible()
            && panel->boundingBox().containsPoint(this->convertToNodeSpace(touch->getLocation()))) {
            m_fields->blocking = true;
            return true;
        }
        return EditorUI::ccTouchBegan(touch, event);
    }

    void ccTouchMoved(CCTouch* touch, CCEvent* event) {
        if (!m_fields->blocking) EditorUI::ccTouchMoved(touch, event);
    }

    void ccTouchEnded(CCTouch* touch, CCEvent* event) {
        if (!m_fields->blocking) return EditorUI::ccTouchEnded(touch, event);
        m_fields->blocking = false;
    }

    void ccTouchCancelled(CCTouch* touch, CCEvent* event) {
        if (!m_fields->blocking) return EditorUI::ccTouchCancelled(touch, event);
        m_fields->blocking = false;
    }
};
