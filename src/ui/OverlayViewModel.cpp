#include "OverlayViewModel.h"

#include <QMetaObject>

namespace uvr::ui {

OverlayViewModel::OverlayViewModel(OverlayController& controller, const IWindowEnumerator& windowEnumerator,
                                   QObject* parent)
    : QObject(parent), controller_(controller), windowEnumerator_(windowEnumerator),
      callbackGuard_(std::make_shared<CallbackGuard>()) {
    controller_.setStateChangedCallback([this, guard = callbackGuard_](OverlayId id) {
        std::scoped_lock lock(guard->mutex);
        if (!guard->alive) {
            return;
        }
        QMetaObject::invokeMethod(
            this, [this, id]() { emit overlayChanged(static_cast<quint64>(id)); }, Qt::QueuedConnection);
    });
}

OverlayViewModel::~OverlayViewModel() {
    controller_.setStateChangedCallback(nullptr);
    std::scoped_lock lock(callbackGuard_->mutex);
    callbackGuard_->alive = false;
}

std::vector<WindowInfo> OverlayViewModel::enumerateWindows() const {
    return windowEnumerator_.enumerateWindows();
}

std::vector<OverlayState> OverlayViewModel::overlays() const {
    return controller_.getOverlaySnapshots();
}

std::optional<OverlayState> OverlayViewModel::overlay(OverlayId id) const {
    return controller_.getOverlaySnapshot(id);
}

OverlayId OverlayViewModel::addWindowOverlay(const WindowInfo& window) {
    return controller_.addWindowOverlay(window);
}

void OverlayViewModel::removeOverlay(OverlayId id) {
    controller_.removeOverlay(id);
}

void OverlayViewModel::setPosition(OverlayId id, const Vec3& position) {
    controller_.setPosition(id, position);
}

void OverlayViewModel::setEulerDegrees(OverlayId id, const EulerDegrees& euler) {
    controller_.setEulerDegrees(id, euler);
}

void OverlayViewModel::setTrackingAnchor(OverlayId id, TrackingAnchor anchor) {
    controller_.setTrackingAnchor(id, anchor);
}

void OverlayViewModel::setWidthMeters(OverlayId id, float widthMeters) {
    controller_.setWidthMeters(id, widthMeters);
}

void OverlayViewModel::setAlpha(OverlayId id, float alpha) {
    controller_.setAlpha(id, alpha);
}

void OverlayViewModel::setCurvature(OverlayId id, float curvature) {
    controller_.setCurvature(id, curvature);
}

void OverlayViewModel::setRefreshRateFps(OverlayId id, int fps) {
    controller_.setRefreshRateFps(id, fps);
}

void OverlayViewModel::setMoveLocked(OverlayId id, bool locked) {
    controller_.setMoveLocked(id, locked);
}

void OverlayViewModel::setVisible(OverlayId id, bool visible) {
    controller_.setVisible(id, visible);
}

} // namespace uvr::ui
