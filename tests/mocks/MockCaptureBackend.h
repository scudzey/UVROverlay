#pragma once

#include "ICaptureBackend.h"

#include <map>
#include <mutex>

namespace uvr::test {

class MockCaptureBackend final : public ICaptureBackend {
public:
    bool startCapture(
        WindowHandle window,
        int targetFps,
        FrameCallback onFrame,
        ClosedCallback onClosed) override {
        std::scoped_lock lock(mutex_);
        if (!allowStart_) {
            return false;
        }
        sessions_[window] = Session{targetFps, std::move(onFrame), std::move(onClosed)};
        return true;
    }

    void stopCapture(WindowHandle window) override {
        std::scoped_lock lock(mutex_);
        sessions_.erase(window);
    }

    void setTargetFps(WindowHandle window, int targetFps) override {
        std::scoped_lock lock(mutex_);
        if (auto it = sessions_.find(window); it != sessions_.end()) {
            it->second.targetFps = targetFps;
        }
    }

    void stopAll() override {
        std::scoped_lock lock(mutex_);
        sessions_.clear();
    }

    void emitFrame(WindowHandle window, const CapturedFrame& frame) {
        FrameCallback cb;
        {
            std::scoped_lock lock(mutex_);
            if (auto it = sessions_.find(window); it != sessions_.end()) {
                cb = it->second.onFrame;
            }
        }
        if (cb) {
            cb(window, frame);
        }
    }

    void emitClosed(WindowHandle window) {
        ClosedCallback cb;
        {
            std::scoped_lock lock(mutex_);
            if (auto it = sessions_.find(window); it != sessions_.end()) {
                cb = it->second.onClosed;
            }
        }
        if (cb) {
            cb(window);
        }
    }

    struct Session {
        int targetFps = 60;
        FrameCallback onFrame;
        ClosedCallback onClosed;
    };

    mutable std::mutex mutex_;
    bool allowStart_ = true;
    std::map<WindowHandle, Session> sessions_;
};

} // namespace uvr::test
