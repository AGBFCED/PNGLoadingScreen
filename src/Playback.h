#pragma once
#include "Images.h"
#include <condition_variable>
#include <mutex>
#include <utility>
#include <chrono>
#include <algorithm>

namespace png {
// Time in hundredths of a source millisecond keeps fractional intervals
// across frames. Carry small display jitter, never replay a long stall in a burst.
struct FrameClock {
    uint64_t last = 0;
    int64_t remaining = 0;
    void start(uint64_t now, UINT delay) {
        last = now;
        remaining = int64_t(delay)*100;
    }
    bool ready(uint64_t now, int speed) {
        if (now > last) {
            auto elapsed = std::min<uint64_t>(now-last,UINT32_MAX);
            last = now;
            remaining -= int64_t(elapsed)*std::clamp(speed,minGifSpeed,maxGifSpeed);
        }
        return remaining <= 0;
    }
    void advance(UINT delay) {
        const auto duration = int64_t(delay)*100;
        remaining = duration + (remaining > -duration ? remaining : 0);
    }
};

// The loading renderer owns the texture. This producer only decodes CPU pixels.
// A session lasts for one loading screen and has at most one frame waiting.
class Playback {
    struct Job {
        Playback* owner;
        uint64_t ticket;
        fs::path path;
        Target size;
        bool native;
        GifLayout layout;
        bool preview;
    };
    std::mutex guard;
    std::condition_variable available;
    uint64_t ticket = 0;
    FrameClock clock;
    uint64_t polls = 0;
    Image queued;

    static void CALLBACK run(PTP_CALLBACK_INSTANCE, void* param) noexcept {
        std::unique_ptr<Job> job(static_cast<Job*>(param));
        auto& self = *job->owner;
        try {
            GifReader gif(job->path, job->size, job->native, job->layout);
            // First frame is already on the GPU. Replay it to build the disposal state.
            const bool regionOnly = !job->native && !job->preview;
            if (gif.next(regionOnly).pixels.empty()) return;
            for (;;) {
                std::unique_lock lock(self.guard);
                auto ready = [&] {
                    return self.ticket != job->ticket || self.queued.pixels.empty();
                };
                if (job->preview) {
                    // A slow GIF may hold a frame longer than the hidden-preview timeout.
                    while (!ready()) {
                        const auto before = self.polls;
                        if (!self.available.wait_for(lock,std::chrono::seconds(10),ready) &&
                            self.polls == before) return;
                    }
                } else self.available.wait(lock,ready);
                if (self.ticket != job->ticket) return;
                lock.unlock();
                auto frame = gif.next(regionOnly);
                if (frame.pixels.empty() || !frame.delayMs) return;
                lock.lock();
                if (self.ticket != job->ticket) return;
                self.queued = std::move(frame);
            }
        } catch (...) { /* Retain the last complete frame. */ }
    }
public:
    void stop() {
        std::lock_guard lock(guard);
        ++ticket;
        queued = {};
        available.notify_all();
    }

    bool start(const Image& first, Target size, bool native, uint64_t now, GifLayout layout = {}, bool preview = false) {
        std::lock_guard lock(guard);
        ++ticket;
        queued = {};
        available.notify_all();
        clock.start(now,first.delayMs);
        auto job = std::make_unique<Job>(Job{this, ticket, first.file, size, native, layout, preview});
        if (!TrySubmitThreadpoolCallback(run, job.get(), nullptr)) return false;
        job.release();
        return true;
    }

    Image poll(uint64_t now, int speed = 100) {
        std::unique_lock lock(guard, std::try_to_lock);
        if (!lock) return {};
        ++polls;
        if (!clock.ready(now,speed) || queued.pixels.empty()) return {};
        clock.advance(queued.delayMs);
        auto frame = std::exchange(queued, Image{});
        available.notify_one();
        return frame;
    }
};
}
