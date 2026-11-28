#pragma once

#include "ICaptureBackend.h"
#include "OverlayController.h"

#include <QObject>
#include <QString>

#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace uvr::ui {

// Thread-safe Qt 6 bridge between OverlayController (background VR thread) and MainWindow (Qt GUI thread).
class OverlayViewModel final : public QObject {
    Q_OBJECT

public:
    OverlayViewModel(OverlayController& controller, const IWindowEnumerator& windowEnumerator,
                     QObject* parent = nullptr);
    ~OverlayViewModel() override;

    std::vector<WindowInfo> enumerateWindows() const;
    std::vector<OverlayState> overlays() const;
    std::optional<OverlayState> overlay(OverlayId id) const;

    OverlayId addWindowOverlay(const WindowInfo& window);
    void removeOverlay(OverlayId id);

    void setPosition(OverlayId id, const Vec3& position);
    void setEulerDegrees(OverlayId id, const EulerDegrees& euler);
    void setTrackingAnchor(OverlayId id, TrackingAnchor anchor);
    void setWidthMeters(OverlayId id, float widthMeters);
    void setAlpha(OverlayId id, float alpha);
    void setCurvature(OverlayId id, float curvature);
    void setRefreshRateFps(OverlayId id, int fps);
    void setMoveLocked(OverlayId id, bool locked);
    void setVisible(OverlayId id, bool visible);

signals:
    void overlayChanged(quint64 overlayId);

private:
    struct CallbackGuard {
        std::mutex mutex;
        bool alive = true;
    };

    OverlayController& controller_;
    const IWindowEnumerator& windowEnumerator_;
    std::shared_ptr<CallbackGuard> callbackGuard_;
};

} // namespace uvr::ui
