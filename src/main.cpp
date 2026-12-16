#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <cmath>

#ifdef GEODE_IS_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

using namespace geode::prelude;

// ---------------------------------------------------------------------------
// Gameplay logic
// ---------------------------------------------------------------------------
class $modify(UfoFollowLayer, PlayLayer) {
    struct Fields {
        std::vector<GameObject*> orbs;
        bool pressed = false;
        bool prevKey = false;
        GameObject* lastTarget = nullptr;
        float lastOrbY = 0.f;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        m_fields->orbs.clear();
        m_fields->pressed = false;
        m_fields->lastTarget = nullptr;
        int id = (int)Mod::get()->getSettingValue<int64_t>("orb-id");
        for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
            if (obj && obj->m_objectID == id) m_fields->orbs.push_back(obj);
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        // "=" key opens the mod menu (it pauses the game; the menu is on the pause screen)
#ifdef GEODE_IS_WINDOWS
        bool keyDown = GetActiveWindow() && (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000);
        if (keyDown && !m_fields->prevKey) {
            this->pauseGame(false);
        }
        m_fields->prevKey = keyDown;
#endif

        if (!Mod::get()->getSettingValue<bool>("enabled")) return;

        auto p = m_player1;
        if (!p || p->m_isDead) return;

        // a flap is a one-frame pulse: release what we pressed last frame
        bool justReleased = false;
        if (m_fields->pressed) {
            p->releaseButton(PlayerButton::Jump);
            m_fields->pressed = false;
            justReleased = true;
        }
        if (!p->m_isBird) { m_fields->lastTarget = nullptr; return; }

        float range = (float)Mod::get()->getSettingValue<int64_t>("range");
        float lockRadius = (float)Mod::get()->getSettingValue<int64_t>("lock-radius");
        float px = p->getPositionX();
        float py = p->getPositionY();

        GameObject* target = nullptr;
        float bestAbs = 1e9f, bestDx = 0.f;
        for (auto o : m_fields->orbs) {
            float dx = o->getPositionX() - px;
            if (dx < -lockRadius || dx > range) continue;
            if (std::fabs(dx) < bestAbs) { bestAbs = std::fabs(dx); bestDx = dx; target = o; }
        }
        if (!target) { m_fields->lastTarget = nullptr; return; }

        float orbY = target->getPositionY();
        float orbVy = 0.f;
        if (m_fields->lastTarget == target && dt > 0.f) {
            orbVy = (orbY - m_fields->lastOrbY) / dt;
        }
        m_fields->lastTarget = target;
        m_fields->lastOrbY = orbY;

        if (Mod::get()->getSettingValue<bool>("lock-mode") && std::fabs(bestDx) <= lockRadius) {
            p->setPositionY(orbY);
            p->m_yVelocity = 0.0;
            if (Mod::get()->getSettingValue<bool>("hit-orb") && !justReleased && std::fabs(bestDx) < 18.f) {
                p->pushButton(PlayerButton::Jump);
                m_fields->pressed = true;
            }
            return;
        }

        if (justReleased) return;
        float dir = p->m_isUpsideDown ? -1.f : 1.f;
        float dy = (orbY - py) * dir;
        float vy = (float)p->m_yVelocity;
        float relVy = vy - orbVy * dir;

        bool flap = false;
        if (dy - relVy * 0.12f > 4.f) flap = true;
        if (Mod::get()->getSettingValue<bool>("hit-orb")) {
            if (std::fabs(bestDx) < 18.f && std::fabs(dy) < 12.f) flap = true;
        }
        if (flap) {
            p->pushButton(PlayerButton::Jump);
            m_fields->pressed = true;
        }
    }
};

// ---------------------------------------------------------------------------
// Menu panel shown on the pause screen
// ---------------------------------------------------------------------------
class $modify(OrbFollowPause, PauseLayer) {
    void addOrbRow(CCMenu* menu, char const* text, SEL_MenuHandler cb, bool on, float x, float y, float width) {
        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setScale(0.38f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({x - width / 2 + 12.f, y});
        this->addChild(label, 101);

        auto toggler = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.6f);
        toggler->toggle(on);
        toggler->setPosition({x + width / 2 - 24.f, y});
        menu->addChild(toggler);
    }

    void customSetup() {
        PauseLayer::customSetup();

        auto win = CCDirector::get()->getWinSize();
        float w = 220.f, h = 128.f;
        float cx = win.width - w / 2 - 10.f;
        float cy = win.height / 2.f;

        auto bg = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        bg->setColor({0, 0, 0});
        bg->setOpacity(140);
        bg->setContentSize({w, h});
        bg->setPosition({cx, cy});
        this->addChild(bg, 100);

        auto title = CCLabelBMFont::create("UFO Orb Follow", "goldFont.fnt");
        title->setScale(0.55f);
        title->setPosition({cx, cy + h / 2 - 16.f});
        this->addChild(title, 101);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 102);

        auto mod = Mod::get();
        addOrbRow(menu, "Enabled", menu_selector(OrbFollowPause::onOrbEnabled),
                  mod->getSettingValue<bool>("enabled"), cx, cy + 18.f, w);
        addOrbRow(menu, "Lock on orb", menu_selector(OrbFollowPause::onOrbLock),
                  mod->getSettingValue<bool>("lock-mode"), cx, cy - 12.f, w);
        addOrbRow(menu, "Click orb", menu_selector(OrbFollowPause::onOrbHit),
                  mod->getSettingValue<bool>("hit-orb"), cx, cy - 42.f, w);
    }

    // note: inside a toggler callback isToggled() still holds the state from BEFORE the click
    void onOrbEnabled(CCObject* s) {
        Mod::get()->setSettingValue<bool>("enabled", !static_cast<CCMenuItemToggler*>(s)->isToggled());
    }
    void onOrbLock(CCObject* s) {
        Mod::get()->setSettingValue<bool>("lock-mode", !static_cast<CCMenuItemToggler*>(s)->isToggled());
    }
    void onOrbHit(CCObject* s) {
        Mod::get()->setSettingValue<bool>("hit-orb", !static_cast<CCMenuItemToggler*>(s)->isToggled());
    }
};
