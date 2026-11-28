#pragma once

#include "OverlayModel.h"
#include "OverlayViewModel.h"

#include <QMainWindow>

#include <vector>

namespace Ui {
class MainWindow;
}

namespace uvr::ui {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(OverlayViewModel& viewModel, QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void onAddOverlayClicked();
    void onRemoveOverlayClicked();
    void onOverlaySelectionChanged();
    void onOverlayChanged(quint64 overlayId);

    void onPositionEdited();
    void onRotationEdited();
    void onWidthChanged(double meters);
    void onOpacityChanged(int percent);
    void onCurvatureChanged(int percent);
    void onTrackingAnchorChanged(int index);
    void onRefreshRateChanged(int index);
    void onMoveLockToggled(bool checked);

private:
    OverlayId currentOverlayId() const;
    void refreshOverlayList(OverlayId preserveSelection = kInvalidOverlayId);
    void populateInspector(const OverlayState& state);
    void setInspectorEnabled(bool enabled);

    Ui::MainWindow* ui_ = nullptr;
    OverlayViewModel& viewModel_;
    std::vector<OverlayId> listedIds_;
    bool syncingUi_ = false;
};

} // namespace uvr::ui
