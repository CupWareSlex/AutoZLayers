#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <vector>

using namespace geode::prelude;

static int const GLOW = 991, ACCENT = 992; // color channels used only by this deco
static char const* const PRESETS[] = {"Neon", "Lava", "Toxic", "Purple", "White", "Custom"};

static bool isOurs(GameObject* object) {
    return object->m_isNoTouch && object->m_baseColor
        && (object->m_baseColor->m_colorID == GLOW || object->m_baseColor->m_colorID == ACCENT);
}

class $modify(DecoUI, EditorUI) {
    struct Fields { CCMenu* menu = nullptr; CCNode* tools = nullptr; };

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto size = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        this->addChild(menu, 102);
        m_fields->menu = menu;

        auto tools = CCNode::create();
        menu->addChild(tools);
        m_fields->tools = tools;
        tools->setVisible(false);

        auto toggle = this->makeButton("Deco", {size.width * 0.68f, size.height - 55}, [this](auto) {
            m_fields->tools->setVisible(!m_fields->tools->isVisible());
        });
        menu->addChild(toggle);

        char const* names[] = {"Add Deco", "Next Color", "Clear Deco"};
        for (int i = 0; i < 3; i++) {
            auto sub = CCMenu::create();
            sub->setPosition({0, 0});
            sub->addChild(this->makeButton(names[i], {size.width * 0.68f, size.height - 85 - i * 28}, [this, i](auto) {
                if (!m_fields->tools->isVisible()) return;
                if (i == 0) this->addDeco();
                if (i == 1) this->nextColor();
                if (i == 2) this->clearDeco();
            }));
            tools->addChild(sub);
        }
        this->schedule(schedule_selector(DecoUI::watchPlaytest));
        return true;
    }

    template <class Action>
    CCMenuItemSpriteExtra* makeButton(char const* title, CCPoint position, Action action) {
        auto sprite = ButtonSprite::create(title, "bigFont.fnt", "GJ_button_01.png", 0.7f);
        sprite->setScale(0.6f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, action);
        item->setPosition(position);
        return item;
    }

    void watchPlaytest(float) {
        m_fields->menu->setVisible(m_editorLayer->m_playbackMode == PlaybackMode::Not);
    }

    void setChannel(int channel, ccColor3B color, bool blending, float opacity) {
        auto action = m_editorLayer->m_effectManager->getColorAction(channel);
        if (!action) return;
        action->m_color = color;
        action->m_fromColor = color;
        action->m_blending = blending;
        action->m_fromOpacity = opacity;
    }

    void applyColors() {
        int preset = Mod::get()->getSavedValue<int>("preset", 0) % 6;
        ccColor3B glow[] = {{0, 200, 255}, {255, 90, 0}, {80, 255, 60}, {180, 70, 255}, {255, 255, 255}};
        ccColor3B accent[] = {{190, 245, 255}, {255, 215, 90}, {215, 255, 160}, {235, 190, 255}, {255, 255, 255}};
        bool custom = preset == 5;
        this->setChannel(GLOW, custom ? Mod::get()->getSettingValue<ccColor3B>("custom-glow") : glow[preset], true, 0.45f);
        this->setChannel(ACCENT, custom ? Mod::get()->getSettingValue<ccColor3B>("custom-accent") : accent[preset], false, 1.f);
    }

    void nextColor() {
        int preset = (Mod::get()->getSavedValue<int>("preset", 0) + 1) % 6;
        Mod::get()->setSavedValue<int>("preset", preset);
        this->applyColors();
        Notification::create(fmt::format("Color: {}", PRESETS[preset]), NotificationIcon::Info)->show();
    }

    // a no-hitbox copy of the object, resized and recolored
    void layer(GameObject* source, float scale, int channel, ZLayer depth, float turn = 0.f, float drop = 0.f) {
        float angle = source->getRotation() * 3.14159265f / 180.f;
        float down = source->isFlipY() ? -drop : drop;
        auto position = source->getPosition() + ccp(-std::sin(angle) * down, -std::cos(angle) * down);

        auto copy = m_editorLayer->createObject(source->m_objectID, position, true);
        if (!copy) return;
        copy->m_isNoTouch = true;
        copy->setRotation(source->getRotation() + turn);
        copy->setFlipX(source->isFlipX());
        copy->setFlipY(source->isFlipY());
        copy->updateCustomScaleX(source->m_scaleX * scale);
        copy->updateCustomScaleY(source->m_scaleY * scale);
        if (copy->m_baseColor) copy->m_baseColor->m_colorID = channel;
        if (copy->m_detailColor) copy->m_detailColor->m_colorID = channel;
        copy->m_zLayer = depth;
        copy->m_editorLayer = static_cast<int>(Mod::get()->getSettingValue<int64_t>("deco-layer"));
    }

    void addDeco() {
        this->clearDeco(); // never stack deco twice
        this->applyColors();

        std::vector<GameObject*> layout;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (object->m_isNoTouch || object->m_objectID == 94) continue;
            auto type = object->m_objectType;
            if (type == GameObjectType::Solid || type == GameObjectType::Hazard) layout.push_back(object);
        }

        for (auto object : layout) {
            if (object->m_objectType == GameObjectType::Hazard) {
                this->layer(object, 1.3f, GLOW, ZLayer::B1);
                this->layer(object, 0.58f, ACCENT, ZLayer::T1, 0.f, 3.f); // spike in spike
                this->layer(object, 0.25f, GLOW, ZLayer::T2, 0.f, 5.f);
                continue;
            }
            auto spot = object->getPosition();
            bool alternate = (static_cast<int>(spot.x / 30) + static_cast<int>(spot.y / 30)) % 2;
            this->layer(object, 1.18f, GLOW, ZLayer::B1);
            this->layer(object, 0.68f, ACCENT, ZLayer::T1);
            this->layer(object, 0.5f, GLOW, ZLayer::T2);
            if (alternate) this->layer(object, 0.24f, ACCENT, ZLayer::T3, 45.f); // diamond center
        }

        if (layout.empty()) {
            Notification::create("No blocks or spikes found", NotificationIcon::Error)->show();
        } else {
            Notification::create(fmt::format("Decorated {} objects", layout.size()), NotificationIcon::Success)->show();
        }
    }

    void clearDeco() {
        this->deselectAll();
        std::vector<GameObject*> old;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (isOurs(object)) old.push_back(object);
        }
        for (auto object : old) m_editorLayer->removeObject(object, true);
    }
};
