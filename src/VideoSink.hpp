#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

// A VideoSink receives raw RGBA frames (bottom-up, straight from glReadPixels)
// and turns them into an .mp4 file. One implementation per platform:
//   Windows -> pipes frames to an external ffmpeg process
//   Android -> hardware H.264 encoder (AMediaCodec) + AMediaMuxer
class VideoSink {
public:
    using DoneCallback = std::function<void(bool ok, std::string message)>;

    virtual ~VideoSink() = default;

    // Width/height must be a multiple of this value.
    virtual int alignment() const { return 4; }

    virtual bool open(std::filesystem::path const& output, int width, int height, int fps, std::string& error) = 0;
    virtual bool push(uint8_t const* rgbaBottomUp) = 0;

    // Finishes the file asynchronously. `audio` may be empty. `done` runs on the main thread.
    virtual void finish(std::filesystem::path const& audio, DoneCallback done) = 0;
};

std::unique_ptr<VideoSink> createVideoSink();
