#include "VideoSink.hpp"
#include "PathUtil.hpp"

#include <thread>
#include <vector>

using namespace geode::prelude;
namespace fs = std::filesystem;

// ============================================================================
//  WINDOWS: pipe raw frames into ffmpeg
// ============================================================================
#if defined(GEODE_IS_WINDOWS)

#include <windows.h>

namespace {
    std::wstring widen(std::string const& s) {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
        return w;
    }

    std::wstring quoted(std::wstring const& s) { return L"\"" + s + L"\""; }

    HANDLE openNul() {
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        return CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           &sa, OPEN_EXISTING, 0, nullptr);
    }

    HANDLE openLog(fs::path const& p) {
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        return CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    // `in` / `out` must be inheritable handles (or nullptr / INVALID_HANDLE_VALUE -> NUL).
    bool startProcess(std::wstring const& cmd, HANDLE in, HANDLE out, PROCESS_INFORMATION& pi) {
        HANDLE nulIn = nullptr, nulOut = nullptr;
        if (!in || in == INVALID_HANDLE_VALUE) in = nulIn = openNul();
        if (!out || out == INVALID_HANDLE_VALUE) out = nulOut = openNul();

        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(L'\0');

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in;
        si.hStdOutput = out;
        si.hStdError = out;

        BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                 nullptr, nullptr, &si, &pi);
        if (nulIn && nulIn != INVALID_HANDLE_VALUE) CloseHandle(nulIn);
        if (nulOut && nulOut != INVALID_HANDLE_VALUE) CloseHandle(nulOut);
        return ok != FALSE;
    }

    bool muxAudio(std::wstring const& ff, fs::path const& video, fs::path const& audio,
                  fs::path const& out, fs::path const& log) {
        std::wstring cmd = quoted(ff) +
            L" -y -nostdin -loglevel warning -i " + quoted(video.wstring()) +
            L" -i " + quoted(audio.wstring()) +
            L" -map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 192k -shortest " + quoted(out.wstring());

        HANDLE logHandle = openLog(log);
        PROCESS_INFORMATION pi{};
        bool started = startProcess(cmd, nullptr, logHandle, pi);
        if (logHandle != INVALID_HANDLE_VALUE) CloseHandle(logHandle);
        if (!started) return false;

        CloseHandle(pi.hThread);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);

        std::error_code ec;
        return code == 0 && fs::exists(out, ec);
    }

    class FfmpegSink : public VideoSink {
        HANDLE m_proc = nullptr;
        HANDLE m_stdin = nullptr;
        fs::path m_final, m_tmp, m_log, m_muxLog;
        std::wstring m_ffmpeg;
        bool m_mux = true;
        size_t m_frameBytes = 0;

    public:
        ~FfmpegSink() override {
            if (m_stdin) CloseHandle(m_stdin);
            if (m_proc) CloseHandle(m_proc);
        }

        bool open(fs::path const& output, int w, int h, int fps, std::string& error) override {
            auto ff = Mod::get()->getSettingValue<std::string>("ffmpeg-path");
            if (ff.empty()) ff = "ffmpeg";
            auto crf = Mod::get()->getSettingValue<int64_t>("crf");
            m_mux = Mod::get()->getSettingValue<bool>("mux-audio");

            m_ffmpeg = widen(ff);
            m_final = output;
            m_tmp = output;
            m_tmp.replace_extension(".tmp.mp4");
            m_log = toStdPath(Mod::get()->getSaveDir()) / "ffmpeg.log";
            m_muxLog = toStdPath(Mod::get()->getSaveDir()) / "ffmpeg-mux.log";
            m_frameBytes = static_cast<size_t>(w) * h * 4;

            SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
            HANDLE rd = nullptr, wr = nullptr;
            if (!CreatePipe(&rd, &wr, &sa, 0)) {
                error = "Could not create a pipe for FFmpeg.";
                return false;
            }
            SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);
            HANDLE log = openLog(m_log);

            std::wstring cmd = quoted(m_ffmpeg) +
                L" -y -loglevel warning -f rawvideo -pix_fmt rgba" +
                L" -s " + std::to_wstring(w) + L"x" + std::to_wstring(h) +
                L" -framerate " + std::to_wstring(fps) +
                L" -i - -vf \"vflip,scale=trunc(iw/2)*2:trunc(ih/2)*2\"" +
                L" -c:v libx264 -preset veryfast -crf " + std::to_wstring(crf) +
                L" -pix_fmt yuv420p -movflags +faststart " + quoted(m_tmp.wstring());

            PROCESS_INFORMATION pi{};
            bool ok = startProcess(cmd, rd, log, pi);
            CloseHandle(rd);
            if (log != INVALID_HANDLE_VALUE) CloseHandle(log);

            if (!ok) {
                CloseHandle(wr);
                error = "Could not start FFmpeg. Install it and set its path in the mod settings.";
                return false;
            }
            CloseHandle(pi.hThread);
            m_proc = pi.hProcess;
            m_stdin = wr;
            return true;
        }

        bool push(uint8_t const* data) override {
            if (!m_stdin) return false;
            size_t total = 0;
            while (total < m_frameBytes) {
                DWORD chunk = static_cast<DWORD>(std::min<size_t>(m_frameBytes - total, 1u << 24));
                DWORD written = 0;
                if (!WriteFile(m_stdin, data + total, chunk, &written, nullptr) || written == 0) {
                    return false; // ffmpeg died or pipe closed
                }
                total += written;
            }
            return true;
        }

        void finish(fs::path const& audio, DoneCallback done) override {
            HANDLE in = m_stdin, proc = m_proc;
            m_stdin = nullptr;
            m_proc = nullptr;

            auto tmp = m_tmp, fin = m_final, muxLog = m_muxLog;
            auto ff = m_ffmpeg;
            std::error_code ec;
            bool mux = m_mux && !audio.empty() && fs::exists(audio, ec);
            auto audioPath = audio;

            std::thread([=]() {
                if (in) CloseHandle(in); // EOF for ffmpeg
                DWORD code = 1;
                if (proc) {
                    WaitForSingleObject(proc, INFINITE);
                    GetExitCodeProcess(proc, &code);
                    CloseHandle(proc);
                }

                std::error_code ec2;
                bool ok = code == 0 && fs::exists(tmp, ec2);
                std::string msg;

                if (!ok) {
                    msg = "FFmpeg failed. Check ffmpeg.log in the mod's save folder.";
                } else {
                    bool muxed = mux && muxAudio(ff, tmp, audioPath, fin, muxLog);
                    if (muxed) {
                        fs::remove(tmp, ec2);
                    } else {
                        fs::remove(fin, ec2);
                        fs::rename(tmp, fin, ec2);
                    }
                    msg = toUtf8(fin.filename());
                }

                geode::queueInMainThread([done, ok, msg]() { done(ok, msg); });
            }).detach();
        }
    };
}

std::unique_ptr<VideoSink> createVideoSink() { return std::make_unique<FfmpegSink>(); }

// ============================================================================
//  ANDROID: hardware H.264 encoder via the NDK media API
// ============================================================================
#elif defined(GEODE_IS_ANDROID)

#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>

namespace {
    constexpr uint32_t kFlagCodecConfig = 2;
    constexpr uint32_t kFlagEndOfStream = 4;

    // COLOR_FormatYUV420SemiPlanar (NV12): the most widely supported byte-buffer input format.
    constexpr int32_t kColorNV12 = 21;

    struct EncState {
        AMediaCodec* codec = nullptr;
        AMediaMuxer* muxer = nullptr;
        int fd = -1;
        ssize_t track = -1;
        bool started = false;
        int w = 0, h = 0, fps = 30;
        int64_t frame = 0;
    };

    // Pull finished packets out of the encoder and into the muxer.
    void drain(EncState& s, bool untilEos) {
        AMediaCodecBufferInfo info;
        int idleTries = 0;
        while (true) {
            ssize_t idx = AMediaCodec_dequeueOutputBuffer(s.codec, &info, untilEos ? 10000 : 0);
            if (idx == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                AMediaFormat* fmt = AMediaCodec_getOutputFormat(s.codec);
                s.track = AMediaMuxer_addTrack(s.muxer, fmt);
                AMediaFormat_delete(fmt);
                AMediaMuxer_start(s.muxer);
                s.started = true;
            } else if (idx >= 0) {
                idleTries = 0;
                size_t size = 0;
                uint8_t* buf = AMediaCodec_getOutputBuffer(s.codec, idx, &size);
                bool config = (info.flags & kFlagCodecConfig) != 0;
                if (buf && info.size > 0 && s.started && !config) {
                    AMediaMuxer_writeSampleData(s.muxer, s.track, buf, &info);
                }
                AMediaCodec_releaseOutputBuffer(s.codec, idx, false);
                if (info.flags & kFlagEndOfStream) break;
            } else if (idx == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
                if (!untilEos || ++idleTries > 500) break;
            }
            // AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED: nothing to do
        }
    }

    void rgbaToNv12(EncState const& s, uint8_t const* rgba, uint8_t* dst) {
        uint8_t* yPlane = dst;
        uint8_t* uvPlane = dst + static_cast<size_t>(s.w) * s.h;
        for (int y = 0; y < s.h; ++y) {
            // glReadPixels is bottom-up, so flip while converting
            uint8_t const* src = rgba + static_cast<size_t>(s.h - 1 - y) * s.w * 4;
            uint8_t* yRow = yPlane + static_cast<size_t>(y) * s.w;
            uint8_t* uvRow = uvPlane + static_cast<size_t>(y / 2) * s.w;
            for (int x = 0; x < s.w; ++x) {
                int r = src[x * 4], g = src[x * 4 + 1], b = src[x * 4 + 2];
                yRow[x] = static_cast<uint8_t>(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
                if (!(y & 1) && !(x & 1)) {
                    uvRow[x]     = static_cast<uint8_t>(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
                    uvRow[x + 1] = static_cast<uint8_t>(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
                }
            }
        }
    }

    void destroy(EncState& s) {
        if (s.codec) { AMediaCodec_stop(s.codec); AMediaCodec_delete(s.codec); s.codec = nullptr; }
        if (s.muxer) {
            if (s.started) AMediaMuxer_stop(s.muxer);
            AMediaMuxer_delete(s.muxer);
            s.muxer = nullptr;
        }
        if (s.fd >= 0) { close(s.fd); s.fd = -1; }
    }

    class MediaCodecSink : public VideoSink {
        std::shared_ptr<EncState> m_s = std::make_shared<EncState>();
        fs::path m_out;
        bool m_finished = false;

    public:
        ~MediaCodecSink() override {
            if (!m_finished && m_s) destroy(*m_s);
        }

        // Hardware encoders want dimensions aligned (stride/slice-height), 32 is the safe choice.
        int alignment() const override { return 32; }

        bool open(fs::path const& output, int w, int h, int fps, std::string& error) override {
            auto& s = *m_s;
            s.w = w; s.h = h; s.fps = fps;
            m_out = output;

            s.fd = ::open(output.string().c_str(), O_CREAT | O_RDWR | O_TRUNC, 0644);
            if (s.fd < 0) { error = "Could not create the output file."; return false; }

            s.muxer = AMediaMuxer_new(s.fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
            s.codec = AMediaCodec_createEncoderByType("video/avc");
            if (!s.muxer || !s.codec) { error = "This device has no H.264 hardware encoder."; destroy(s); return false; }

            auto bitrate = Mod::get()->getSettingValue<int64_t>("android-bitrate");
            AMediaFormat* f = AMediaFormat_new();
            AMediaFormat_setString(f, "mime", "video/avc");
            AMediaFormat_setInt32(f, "width", w);
            AMediaFormat_setInt32(f, "height", h);
            AMediaFormat_setInt32(f, "bitrate", static_cast<int32_t>(bitrate * 1000 * 1000));
            AMediaFormat_setInt32(f, "frame-rate", fps);
            AMediaFormat_setInt32(f, "i-frame-interval", 1);
            AMediaFormat_setInt32(f, "color-format", kColorNV12);

            media_status_t st = AMediaCodec_configure(s.codec, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
            AMediaFormat_delete(f);
            if (st != AMEDIA_OK) { error = "The video encoder rejected this resolution/format."; destroy(s); return false; }
            if (AMediaCodec_start(s.codec) != AMEDIA_OK) { error = "Could not start the video encoder."; destroy(s); return false; }
            return true;
        }

        bool push(uint8_t const* rgba) override {
            auto& s = *m_s;
            ssize_t idx = -1;
            for (int tries = 0; tries < 200 && idx < 0; ++tries) {
                idx = AMediaCodec_dequeueInputBuffer(s.codec, 10000);
                if (idx < 0) drain(s, false);
            }
            if (idx < 0) return false;

            size_t cap = 0;
            uint8_t* in = AMediaCodec_getInputBuffer(s.codec, idx, &cap);
            size_t need = static_cast<size_t>(s.w) * s.h * 3 / 2;
            if (!in || cap < need) {
                AMediaCodec_queueInputBuffer(s.codec, idx, 0, 0, 0, 0);
                return false;
            }
            rgbaToNv12(s, rgba, in);
            AMediaCodec_queueInputBuffer(s.codec, idx, 0, need, s.frame * 1000000ll / s.fps, 0);
            ++s.frame;
            drain(s, false);
            return true;
        }

        void finish(fs::path const&, DoneCallback done) override {
            m_finished = true;
            auto st = m_s;
            auto out = m_out;

            std::thread([st, out, done]() {
                bool ok = true;
                ssize_t idx = -1;
                for (int tries = 0; tries < 200 && idx < 0; ++tries) {
                    idx = AMediaCodec_dequeueInputBuffer(st->codec, 10000);
                    if (idx < 0) drain(*st, false);
                }
                if (idx >= 0) {
                    AMediaCodec_queueInputBuffer(st->codec, idx, 0, 0, st->frame * 1000000ll / st->fps, kFlagEndOfStream);
                } else {
                    ok = false;
                }
                drain(*st, true);
                if (!st->started) ok = false;
                destroy(*st);

                std::string msg = ok ? toUtf8(out.filename()) : "The encoder produced no video.";
                geode::queueInMainThread([done, ok, msg]() { done(ok, msg); });
            }).detach();
        }
    };
}

std::unique_ptr<VideoSink> createVideoSink() { return std::make_unique<MediaCodecSink>(); }

// ============================================================================
//  OTHER PLATFORMS: not supported
// ============================================================================
#else

namespace {
    class UnsupportedSink : public VideoSink {
    public:
        bool open(fs::path const&, int, int, int, std::string& error) override {
            error = "Video export is only supported on Windows and Android.";
            return false;
        }
        bool push(uint8_t const*) override { return false; }
        void finish(fs::path const&, DoneCallback done) override { done(false, "Unsupported platform"); }
    };
}

std::unique_ptr<VideoSink> createVideoSink() { return std::make_unique<UnsupportedSink>(); }

#endif
