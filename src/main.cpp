#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "Recorder.hpp"
#include "ShowcaseWindow.hpp"

using namespace geode::prelude;

// ---------------------------------------------------------------------------
//  Pause menu: add the "Showcase" button that opens the mod window
// ---------------------------------------------------------------------------
class $modify(ShowcasePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        CCNode* icon = CCSprite::create("showcase-icon.png"_spr);
        if (!icon) {
            auto* fallback = CCLabelBMFont::create("REC", "bigFont.fnt");
            fallback->setScale(.6f);
            icon = fallback;
        }

        auto* sprite = CircleButtonSprite::create(icon, CircleBaseColor::Green, CircleBaseSize::Medium);
        auto* btn = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ShowcasePauseLayer::onShowcase));
        btn->setID("showcase-button"_spr);

        if (auto* menu = this->getChildByID("right-button-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            // Fallback if the pause layout differs: own little menu in the bottom-right corner
            auto win = CCDirector::get()->getWinSize();
            auto* menu2 = CCMenu::create();
            menu2->setPosition({win.width - 34.f, 34.f});
            btn->setPosition({0.f, 0.f});
            menu2->addChild(btn);
            this->addChild(menu2, 10);
        }
    }

    void onShowcase(CCObject*) {
        if (auto* window = ShowcaseWindow::create()) window->show();
    }
};

// ---------------------------------------------------------------------------
//  Frame capture: runs after the game has drawn and updated a frame
// ---------------------------------------------------------------------------
class $modify(ShowcaseDirector, CCDirector) {
    void drawScene() {
        CCDirector::drawScene();
        Recorder::get().onFrame();
    }
};

// ---------------------------------------------------------------------------
//  Fixed timestep: while recording, every rendered frame advances the game by
//  exactly 1/fps seconds, so the video is smooth even if your device can't
//  render in real time (the game just runs slower while exporting).
// ---------------------------------------------------------------------------
class $modify(ShowcaseScheduler, CCScheduler) {
    void update(float dt) {
        auto& rec = Recorder::get();
        if (rec.isActive() && !Recorder::gamePaused()) {
            dt = rec.frameTime();
        }
        CCScheduler::update(dt);
    }
};

// ---------------------------------------------------------------------------
//  Level events
// ---------------------------------------------------------------------------
class $modify(ShowcasePlayLayer, PlayLayer) {
    void levelComplete() {
        PlayLayer::levelComplete();
        Recorder::get().onLevelComplete();
    }

    void onQuit() {
        Recorder::get().stop();
        PlayLayer::onQuit();
    }
};
