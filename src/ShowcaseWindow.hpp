#pragma once

#include <Geode/Geode.hpp>
#include "Recorder.hpp"

// The mod window that opens from the pause menu.
class ShowcaseWindow : public cocos2d::CCLayerColor {
protected:
    ShowcaseConfig m_cfg;
    cocos2d::CCNode* m_root = nullptr;
    cocos2d::CCMenu* m_menu = nullptr;
    cocos2d::CCLabelBMFont* m_resLabel = nullptr;
    cocos2d::CCLabelBMFont* m_fpsLabel = nullptr;

    bool init() override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch*, cocos2d::CCEvent*) override { return true; }
    void keyBackClicked() override { this->onClose(nullptr); }

    cocos2d::CCLabelBMFont* addLabel(char const* text, cocos2d::CCPoint pos, float scale, cocos2d::CCPoint anchor = {.5f, .5f});
    void refreshLabels();

    void onClose(cocos2d::CCObject*);
    void onResPrev(cocos2d::CCObject*);
    void onResNext(cocos2d::CCObject*);
    void onFpsToggle(cocos2d::CCObject*);
    void onHideHud(cocos2d::CCObject*);
    void onInfoCard(cocos2d::CCObject*);
    void onMain(cocos2d::CCObject*);
    void onFolder(cocos2d::CCObject*);

public:
    static ShowcaseWindow* create();
    void show();
};
