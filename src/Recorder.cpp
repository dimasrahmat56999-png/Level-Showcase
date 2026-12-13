#include "Recorder.hpp"
#include "PathUtil.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>

using namespace geode::prelude;
namespace fs = std::filesystem;

Recorder& Recorder::get() {
    static Recorder instance;
    return instance;
}

// ---------------------------------------------------------------------------
//  Config (saved between sessions)
// ---------------------------------------------------------------------------

ShowcaseConfig Recorder::loadConfig() {
    ShowcaseConfig c;
    auto* m = Mod::get();
    c.height = m->getSavedValue<int>("height", 1080);
    c.fps = m->getSavedValue<int>("fps", 60);
    c.hideHud = m->getSavedValue<bool>("hide-hud", true);
    c.infoCard = m->getSavedValue<bool>("info-card", true);
    return c;
}

void Recorder::saveConfig(ShowcaseConfig const& c) {
    auto* m = Mod::get();
    m->setSavedValue<int>("height", c.height);
    m->setSavedValue<int>("fps", c.fps);
    m->setSavedValue<bool>("hide-hud", c.hideHud);
    m->setSavedValue<bool>("info-card", c.infoCard);
}

bool Recorder::gamePaused() {
    auto* scene = CCDirector::get()->getRunningScene();
    return scene && scene->getChildByType<PauseLayer>(0) != nullptr;
}

// ---------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------

namespace {
    int roundUp(int v, int multiple) {
        return ((v + multiple - 1) / multiple) * multiple;
    }

    std::string sanitize(std::string s) {
        for (auto& c : s) {
            if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
        }
        if (s.empty()) s = "level";
        return s;
    }

    std::string timestamp() {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#ifdef GEODE_IS_WINDOWS
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm);
        return buf;
    }

#ifdef GEODE_IS_WINDOWS
    fs::path levelSongPath(GJGameLevel* level) {
        if (!level) return {};
        if (level->m_songID > 0) {
            std::string p = MusicDownloadManager::sharedState()->pathForSong(level->m_songID);
            return fs::path(p);
        }
        std::string name = LevelTools::getAudioFileName(level->m_audioTrack);
        return toStdPath(dirs::getResourcesDir()) / name;
    }
#endif
}

// ---------------------------------------------------------------------------
//  Start / stop
// ---------------------------------------------------------------------------

bool Recorder::start(ShowcaseConfig const& cfg) {
    if (m_active) return false;
    auto* pl = PlayLayer::get();
    if (!pl) return false;

    m_cfg = cfg;
    m_sink = createVideoSink();

    auto* director = CCDirector::get();
    auto win = director->getWinSize();
    double aspect = win.width / win.height;

    int align = std::max(4, m_sink->alignment());
    int h = roundUp(cfg.height, align);
    int w = roundUp(static_cast<int>(std::lround(cfg.height * aspect)), align);

    // CCRenderTexture takes sizes in points; it multiplies by the content scale factor internally.
    float csf = director->getContentScaleFactor();
    int rw = std::max(1, static_cast<int>(std::lround(w / csf)));
    int rh = std::max(1, static_cast<int>(std::lround(h / csf)));

    m_rt = CCRenderTexture::create(rw, rh, kCCTexture2DPixelFormat_RGBA8888);
    if (!m_rt) {
        Notification::create("Showcase: could not create the render target.", NotificationIcon::Error)->show();
        m_sink.reset();
        return false;
    }

    auto px = m_rt->getSprite()->getTexture()->getContentSizeInPixels();
    m_w = static_cast<int>(px.width);
    m_h = static_cast<int>(px.height);

    auto dir = toStdPath(Mod::get()->getSaveDir()) / "videos";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string levelName = pl->m_level ? std::string(pl->m_level->m_levelName) : std::string("level");
    m_out = dir / (sanitize(levelName) + "_" + timestamp() + ".mp4");

    std::string error;
    if (!m_sink->open(m_out, m_w, m_h, cfg.fps, error)) {
        Notification::create("Showcase: " + error, NotificationIcon::Error, 5.f)->show();
        m_sink.reset();
        m_rt = nullptr;
        return false;
    }

    m_audio.clear();
#ifdef GEODE_IS_WINDOWS
    m_audio = levelSongPath(pl->m_level);
#endif

    m_pixels.assign(static_cast<size_t>(m_w) * m_h * 4, 0);
    m_frames = 0;
    m_endTimer = -1.f;
    m_active = true;

    this->addIndicator();
    if (cfg.infoCard) this->addInfoCard();

    Notification::create("Showcase recording started", NotificationIcon::Success, 2.f)->show();
    return true;
}

void Recorder::stop() {
    if (!m_active) return;
    m_active = false;

    this->removeOverlays();
    m_rt = nullptr;

    auto sink = std::move(m_sink);
    if (!sink) return;

    Notification::create("Exporting video...", NotificationIcon::Loading, 2.f)->show();
    sink->finish(m_audio, [](bool ok, std::string msg) {
        if (ok) {
            Notification::create("Saved video: " + msg, NotificationIcon::Success, 6.f)->show();
        } else {
            Notification::create("Export failed: " + msg, NotificationIcon::Error, 6.f)->show();
        }
    });
}

// ---------------------------------------------------------------------------
//  Per-frame work
// ---------------------------------------------------------------------------

void Recorder::onFrame() {
    if (!m_active) return;

    if (!PlayLayer::get()) { // left the level without going through onQuit
        this->stop();
        return;
    }
    if (gamePaused()) return; // nothing is captured while the pause menu is open

    this->capture();
    if (!m_active) return;
    ++m_frames;

    if (m_indicator) {
        int secs = static_cast<int>(static_cast<float>(m_frames) * frameTime());
        m_indicator->setString(fmt::format("REC {:02}:{:02}", secs / 60, secs % 60).c_str());
    }

    if (m_endTimer >= 0.f) {
        m_endTimer -= frameTime();
        if (m_endTimer < 0.f) this->stop();
    }
}

void Recorder::capture() {
    auto* scene = CCDirector::get()->getRunningScene();
    if (!scene || !m_rt || !m_sink) return;

    // Hide things only for the exported frame, the player still sees them on screen.
    std::vector<std::pair<CCNode*, bool>> hidden;
    auto hide = [&](CCNode* n) {
        if (!n) return;
        hidden.emplace_back(n, n->isVisible());
        n->setVisible(false);
    };

    hide(m_indicator);
    if (m_cfg.hideHud) {
        if (auto* pl = PlayLayer::get()) {
            hide(pl->m_uiLayer);
            hide(pl->getChildByIDRecursive("percentage-label"));
            hide(pl->getChildByIDRecursive("progress-bar"));
        }
    }

    m_rt->beginWithClear(0.f, 0.f, 0.f, 1.f);
    scene->visit();
    glReadPixels(0, 0, m_w, m_h, GL_RGBA, GL_UNSIGNED_BYTE, m_pixels.data());
    m_rt->end();

    for (auto& [node, visible] : hidden) node->setVisible(visible);

    if (!m_sink->push(m_pixels.data())) {
        Notification::create("Showcase: the encoder stopped accepting frames.", NotificationIcon::Error, 5.f)->show();
        this->stop();
    }
}

void Recorder::onLevelComplete() {
    if (!m_active || m_endTimer >= 0.f) return;
    m_endTimer = m_cfg.infoCard ? 3.5f : 2.0f;
    if (m_cfg.infoCard) this->showOutro();
}

// ---------------------------------------------------------------------------
//  Overlays (these are part of the scene, so they appear in the video)
// ---------------------------------------------------------------------------

void Recorder::addIndicator() {
    auto* scene = CCDirector::get()->getRunningScene();
    if (!scene) return;
    auto win = CCDirector::get()->getWinSize();

    m_indicator = CCLabelBMFont::create("REC 00:00", "bigFont.fnt");
    m_indicator->setScale(.35f);
    m_indicator->setColor({255, 70, 70});
    m_indicator->setAnchorPoint({1.f, 1.f});
    m_indicator->setPosition({win.width - 8.f, win.height - 8.f});
    scene->addChild(m_indicator, 9999);
}

void Recorder::addInfoCard() {
    auto* scene = CCDirector::get()->getRunningScene();
    auto* pl = PlayLayer::get();
    if (!scene || !pl || !pl->m_level) return;
    auto* level = pl->m_level;

    auto* name = CCLabelBMFont::create(level->m_levelName.c_str(), "bigFont.fnt");
    name->setScale(.5f);
    auto* by = CCLabelBMFont::create(fmt::format("by {}", std::string(level->m_creatorName)).c_str(), "goldFont.fnt");
    by->setScale(.5f);

    std::string meta;
    int id = level->m_levelID.value();
    int stars = level->m_stars.value();
    if (id > 0) meta += fmt::format("ID {}", id);
    if (stars > 0) meta += fmt::format("{}{} stars", meta.empty() ? "" : "   |   ", stars);
    auto* info = CCLabelBMFont::create(meta.empty() ? " " : meta.c_str(), "chatFont.fnt");
    info->setScale(.7f);

    float width = std::max({name->getScaledContentWidth(), by->getScaledContentWidth(), info->getScaledContentWidth()}) + 24.f;
    float height = 58.f;

    auto* card = CCLayerColor::create({0, 0, 0, 150}, width, height);
    card->setCascadeOpacityEnabled(true);
    for (auto* l : {static_cast<CCNode*>(name), static_cast<CCNode*>(by), static_cast<CCNode*>(info)}) {
        l->setAnchorPoint({0.f, .5f});
        l->setCascadeOpacityEnabled(true);
        card->addChild(l);
    }
    name->setPosition({12.f, 44.f});
    by->setPosition({12.f, 28.f});
    info->setPosition({12.f, 12.f});

    card->setPosition({10.f, 10.f});
    card->runAction(CCSequence::create(
        CCDelayTime::create(5.f),
        CCFadeOut::create(.6f),
        CCRemoveSelf::create(),
        nullptr
    ));

    m_card = card;
    scene->addChild(card, 9000);
}

void Recorder::showOutro() {
    auto* scene = CCDirector::get()->getRunningScene();
    if (!scene) return;
    auto win = CCDirector::get()->getWinSize();

    auto* shade = CCLayerColor::create({0, 0, 0, 0}, win.width, win.height);
    shade->setCascadeOpacityEnabled(false);
    shade->runAction(CCFadeTo::create(.5f, 170));

    auto* text = CCLabelBMFont::create("Thanks for watching!", "bigFont.fnt");
    text->setScale(.8f);
    text->setPosition({win.width / 2.f, win.height / 2.f});
    text->setOpacity(0);
    text->runAction(CCFadeIn::create(.5f));
    shade->addChild(text);

    m_outro = shade;
    scene->addChild(shade, 9500);
}

void Recorder::removeOverlays() {
    if (m_indicator) m_indicator->removeFromParent();
    if (m_card) m_card->removeFromParent();
    if (m_outro) m_outro->removeFromParent();
    m_indicator = nullptr;
    m_card = nullptr;
    m_outro = nullptr;
}
