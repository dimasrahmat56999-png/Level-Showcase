#include "ShowcaseWindow.hpp"
#include "PathUtil.hpp"

using namespace geode::prelude;

namespace {
    constexpr int kHeights[] = {720, 1080, 1440, 2160};
    constexpr int kHeightCount = 4;
    constexpr int kFpsOptions[] = {30, 60};

    constexpr float kWidth = 360.f;
    constexpr float kHeight = 270.f;

    int heightIndex(int h) {
        for (int i = 0; i < kHeightCount; ++i) if (kHeights[i] == h) return i;
        return 1;
    }
}

ShowcaseWindow* ShowcaseWindow::create() {
    auto* ret = new ShowcaseWindow();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

void ShowcaseWindow::registerWithTouchDispatcher() {
    // Higher priority than the pause menu so clicks never leak through the window.
    CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -700, true);
}

CCLabelBMFont* ShowcaseWindow::addLabel(char const* text, CCPoint pos, float scale, CCPoint anchor) {
    auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
    label->setScale(scale);
    label->setAnchorPoint(anchor);
    label->setPosition(pos);
    m_root->addChild(label, 2);
    return label;
}

bool ShowcaseWindow::init() {
    if (!CCLayerColor::initWithColor({0, 0, 0, 130})) return false;

    m_cfg = Recorder::loadConfig();
    bool recording = Recorder::get().isActive();

    this->setTouchEnabled(true);
    this->setKeypadEnabled(true);

    auto win = CCDirector::get()->getWinSize();
    m_root = CCNode::create();
    m_root->setPosition({win.width / 2.f, win.height / 2.f});
    this->addChild(m_root);

    auto* bg = CCScale9Sprite::create("GJ_square01.png");
    bg->setContentSize({kWidth, kHeight});
    m_root->addChild(bg, 0);

    m_menu = CCMenu::create();
    m_menu->setPosition({0.f, 0.f});
    m_menu->setTouchPriority(-701);
    m_root->addChild(m_menu, 3);

    float top = kHeight / 2.f;
    float left = -kWidth / 2.f + 24.f;

    this->addLabel("Level Showcase", {0.f, top - 26.f}, .7f);

    // --- Resolution row -----------------------------------------------------
    this->addLabel("Resolution", {left, 58.f}, .45f, {0.f, .5f});

    auto* prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    prevSpr->setScale(.6f);
    auto* prev = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(ShowcaseWindow::onResPrev));
    prev->setPosition({35.f, 58.f});
    m_menu->addChild(prev);

    auto* nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    nextSpr->setScale(.6f);
    nextSpr->setFlipX(true);
    auto* next = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(ShowcaseWindow::onResNext));
    next->setPosition({140.f, 58.f});
    m_menu->addChild(next);

    m_resLabel = this->addLabel("1080p", {88.f, 58.f}, .5f);

    // --- FPS row --------------------------------------------------------------
    this->addLabel("Frame rate", {left, 26.f}, .45f, {0.f, .5f});
    auto* fpsSpr = ButtonSprite::create("60 FPS", 70, true, "goldFont.fnt", "GJ_button_04.png", 26.f, .6f);
    auto* fpsBtn = CCMenuItemSpriteExtra::create(fpsSpr, this, menu_selector(ShowcaseWindow::onFpsToggle));
    fpsBtn->setPosition({88.f, 26.f});
    m_menu->addChild(fpsBtn);
    m_fpsLabel = nullptr; // the text lives inside the button sprite; rebuilt on toggle

    // --- Toggles -------------------------------------------------------------------
    this->addLabel("Hide HUD in video", {left, -6.f}, .45f, {0.f, .5f});
    auto* hudToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ShowcaseWindow::onHideHud), .7f);
    hudToggle->toggle(m_cfg.hideHud);
    hudToggle->setPosition({140.f, -6.f});
    m_menu->addChild(hudToggle);

    this->addLabel("Level info card", {left, -36.f}, .45f, {0.f, .5f});
    auto* cardToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ShowcaseWindow::onInfoCard), .7f);
    cardToggle->toggle(m_cfg.infoCard);
    cardToggle->setPosition({140.f, -36.f});
    m_menu->addChild(cardToggle);

    // --- Status line ----------------------------------------------------------------
    auto* status = this->addLabel(
        recording ? "Recording... press Stop to export" : "Restarts the level and records your run",
        {0.f, -66.f}, .32f);
    status->setColor(recording ? ccColor3B{255, 110, 110} : ccColor3B{200, 200, 200});

    // --- Buttons --------------------------------------------------------------------
    auto* mainSpr = ButtonSprite::create(recording ? "Stop & Export" : "Start Showcase");
    auto* mainBtn = CCMenuItemSpriteExtra::create(mainSpr, this, menu_selector(ShowcaseWindow::onMain));
    mainBtn->setPosition({-40.f, -98.f});
    m_menu->addChild(mainBtn);

    auto* folderSpr = ButtonSprite::create("Videos", 70, true, "goldFont.fnt", "GJ_button_04.png", 30.f, .7f);
    auto* folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(ShowcaseWindow::onFolder));
    folderBtn->setPosition({110.f, -98.f});
    m_menu->addChild(folderBtn);

    auto* closeSpr = CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
    closeSpr->setScale(.8f);
    auto* closeBtn = CCMenuItemSpriteExtra::create(closeSpr, this, menu_selector(ShowcaseWindow::onClose));
    closeBtn->setPosition({-kWidth / 2.f + 6.f, kHeight / 2.f - 6.f});
    m_menu->addChild(closeBtn);

    this->refreshLabels();
    return true;
}

void ShowcaseWindow::refreshLabels() {
    m_resLabel->setString(fmt::format("{}p", m_cfg.height).c_str());
}

void ShowcaseWindow::show() {
    auto* scene = CCDirector::get()->getRunningScene();
    if (!scene) return;
    if (scene->getChildByType<ShowcaseWindow>(0)) return;

    m_root->setScale(.6f);
    m_root->runAction(CCEaseBackOut::create(CCScaleTo::create(.2f, 1.f)));
    scene->addChild(this, 2000);
}

// ---------------------------------------------------------------------------
//  Callbacks
// ---------------------------------------------------------------------------

void ShowcaseWindow::onClose(CCObject*) {
    Recorder::saveConfig(m_cfg);
    this->removeFromParentAndCleanup(true);
}

void ShowcaseWindow::onResPrev(CCObject*) {
    int i = (heightIndex(m_cfg.height) + kHeightCount - 1) % kHeightCount;
    m_cfg.height = kHeights[i];
    this->refreshLabels();
}

void ShowcaseWindow::onResNext(CCObject*) {
    int i = (heightIndex(m_cfg.height) + 1) % kHeightCount;
    m_cfg.height = kHeights[i];
    this->refreshLabels();
}

void ShowcaseWindow::onFpsToggle(CCObject* sender) {
    m_cfg.fps = (m_cfg.fps == kFpsOptions[1]) ? kFpsOptions[0] : kFpsOptions[1];

    // Swap the button's sprite so its caption matches
    if (auto* item = typeinfo_cast<CCMenuItemSpriteExtra*>(sender)) {
        auto* spr = ButtonSprite::create(fmt::format("{} FPS", m_cfg.fps).c_str(), 70, true, "goldFont.fnt", "GJ_button_04.png", 26.f, .6f);
        item->setNormalImage(spr);
        item->setSelectedImage(spr);
    }
}

void ShowcaseWindow::onHideHud(CCObject* sender) {
    // GD toggles call back *before* flipping, so the new state is the inverse
    if (auto* t = typeinfo_cast<CCMenuItemToggler*>(sender)) m_cfg.hideHud = !t->isToggled();
}

void ShowcaseWindow::onInfoCard(CCObject* sender) {
    if (auto* t = typeinfo_cast<CCMenuItemToggler*>(sender)) m_cfg.infoCard = !t->isToggled();
}

void ShowcaseWindow::onFolder(CCObject*) {
    std::error_code ec;
    std::filesystem::create_directories(toStdPath(Mod::get()->getSaveDir()) / "videos", ec);
    // pass Geode's own path type straight to Geode's API
    auto native = Mod::get()->getSaveDir() / "videos";
    geode::utils::file::openFolder(native);
}

void ShowcaseWindow::onMain(CCObject*) {
    auto& rec = Recorder::get();

    // Already recording -> stop and export
    if (rec.isActive()) {
        rec.stop();
        this->onClose(nullptr);
        return;
    }

    if (!PlayLayer::get()) {
        Notification::create("Open this from inside a level.", NotificationIcon::Error)->show();
        return;
    }

    // Copy everything we need: this window is released as soon as it closes.
    auto cfg = m_cfg;
    Recorder::saveConfig(cfg);

    auto* scene = CCDirector::get()->getRunningScene();
    auto* pause = scene ? scene->getChildByType<PauseLayer>(0) : nullptr;

    this->onClose(nullptr);

    // Restart so the showcase begins at the start of the level, then start capturing.
    if (pause) pause->onRestart(nullptr);
    rec.start(cfg);
}
