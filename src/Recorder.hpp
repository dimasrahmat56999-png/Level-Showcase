#pragma once

#include <Geode/Geode.hpp>
#include "VideoSink.hpp"

struct ShowcaseConfig {
    int height = 1080;      // output height in pixels (width follows the game window's aspect ratio)
    int fps = 60;
    bool hideHud = true;    // hide percentage/progress bar/pause button in the exported video only
    bool infoCard = true;   // level name / creator / ID card at the start, "thanks" card at the end
};

class Recorder {
public:
    static Recorder& get();

    static ShowcaseConfig loadConfig();
    static void saveConfig(ShowcaseConfig const& cfg);
    static bool gamePaused();

    bool isActive() const { return m_active; }
    float frameTime() const { return 1.f / static_cast<float>(m_cfg.fps); }

    bool start(ShowcaseConfig const& cfg);
    void stop();

    // Called after every rendered frame / on level completion by the hooks in main.cpp
    void onFrame();
    void onLevelComplete();

private:
    Recorder() = default;

    void capture();
    void addIndicator();
    void addInfoCard();
    void showOutro();
    void removeOverlays();

    bool m_active = false;
    ShowcaseConfig m_cfg;

    std::unique_ptr<VideoSink> m_sink;
    geode::Ref<cocos2d::CCRenderTexture> m_rt;
    std::vector<uint8_t> m_pixels;
    int m_w = 0, m_h = 0;

    uint64_t m_frames = 0;
    float m_endTimer = -1.f;

    std::filesystem::path m_out;
    std::filesystem::path m_audio;

    geode::Ref<cocos2d::CCLabelBMFont> m_indicator;
    geode::Ref<cocos2d::CCNode> m_card;
    geode::Ref<cocos2d::CCNode> m_outro;
};
