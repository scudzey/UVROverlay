#include "MainWindow.h"
#include "WindowSelectDialog.h"
#include "ui_MainWindow.h"

#include <QMessageBox>
#include <QSignalBlocker>

#include <cmath>

namespace uvr::ui {

MainWindow::MainWindow(OverlayViewModel& viewModel, QWidget* parent)
    : QMainWindow(parent), ui_(new Ui::MainWindow), viewModel_(viewModel) {
    ui_->setupUi(this);

    connect(ui_->actionExit, &QAction::triggered, this, &QWidget::close);
    connect(ui_->addOverlayButton, &QPushButton::clicked, this, &MainWindow::onAddOverlayClicked);
    connect(ui_->remOverlayButton, &QPushButton::clicked, this, &MainWindow::onRemoveOverlayClicked);
    connect(ui_->overlayList, &QListWidget::itemSelectionChanged, this, &MainWindow::onOverlaySelectionChanged);
    connect(&viewModel_, &OverlayViewModel::overlayChanged, this, &MainWindow::onOverlayChanged);

    connect(ui_->xPosSpin, &QDoubleSpinBox::valueChanged, this, &MainWindow::onPositionEdited);
    connect(ui_->yPosSpin, &QDoubleSpinBox::valueChanged, this, &MainWindow::onPositionEdited);
    connect(ui_->zPosSpin, &QDoubleSpinBox::valueChanged, this, &MainWindow::onPositionEdited);

    connect(ui_->xRotationSlider, &QSlider::valueChanged, this, &MainWindow::onRotationEdited);
    connect(ui_->yRotationSlider, &QSlider::valueChanged, this, &MainWindow::onRotationEdited);
    connect(ui_->zRotationSlider, &QSlider::valueChanged, this, &MainWindow::onRotationEdited);

    connect(ui_->widthSpin, &QDoubleSpinBox::valueChanged, this, &MainWindow::onWidthChanged);
    connect(ui_->opacitySlider, &QSlider::valueChanged, this, &MainWindow::onOpacityChanged);
    connect(ui_->curvatureSlider, &QSlider::valueChanged, this, &MainWindow::onCurvatureChanged);
    connect(ui_->trackingSelect, &QComboBox::currentIndexChanged, this, &MainWindow::onTrackingAnchorChanged);
    connect(ui_->rateSelect, &QComboBox::currentIndexChanged, this, &MainWindow::onRefreshRateChanged);
    connect(ui_->moveLockCheck, &QCheckBox::toggled, this, &MainWindow::onMoveLockToggled);

    setInspectorEnabled(false);
    refreshOverlayList();
}

MainWindow::~MainWindow() {
    delete ui_;
}

OverlayId MainWindow::currentOverlayId() const {
    const int row = ui_->overlayList->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= listedIds_.size()) {
        return kInvalidOverlayId;
    }
    return listedIds_[static_cast<size_t>(row)];
}

void MainWindow::onAddOverlayClicked() {
    WindowSelectDialog dialog(viewModel_, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const auto chosen = dialog.selectedWindow();
    if (!chosen.has_value()) {
        return;
    }

    const OverlayId createdId = viewModel_.addWindowOverlay(*chosen);
    if (createdId == kInvalidOverlayId) {
        QMessageBox::warning(
            this, tr("Capture Failed"),
            tr("Could not start Windows.Graphics.Capture for the selected window. Ensure it is not minimized."));
        return;
    }

    refreshOverlayList(createdId);
}

void MainWindow::onRemoveOverlayClicked() {
    const OverlayId id = currentOverlayId();
    if (id == kInvalidOverlayId) {
        return;
    }
    viewModel_.removeOverlay(id);
    refreshOverlayList();
}

void MainWindow::onOverlaySelectionChanged() {
    const OverlayId id = currentOverlayId();
    if (id == kInvalidOverlayId) {
        setInspectorEnabled(false);
        return;
    }

    if (const auto snap = viewModel_.overlay(id)) {
        setInspectorEnabled(true);
        populateInspector(*snap);
    } else {
        setInspectorEnabled(false);
    }
}

void MainWindow::onOverlayChanged(quint64 overlayId) {
    const auto snapshots = viewModel_.overlays();
    if (snapshots.size() != listedIds_.size()) {
        refreshOverlayList(currentOverlayId());
        return;
    }

    const OverlayId cur = currentOverlayId();
    if (cur != kInvalidOverlayId && cur == static_cast<OverlayId>(overlayId)) {
        if (const auto snap = viewModel_.overlay(cur)) {
            populateInspector(*snap);
        }
    }
}

void MainWindow::refreshOverlayList(OverlayId preserveSelection) {
    const QSignalBlocker listBlocker(ui_->overlayList);
    ui_->overlayList->clear();
    listedIds_.clear();

    const auto snapshots = viewModel_.overlays();
    int rowToSelect = -1;
    for (size_t i = 0; i < snapshots.size(); ++i) {
        listedIds_.push_back(snapshots[i].id);
        ui_->overlayList->addItem(QString::fromStdWString(snapshots[i].title));
        if (snapshots[i].id == preserveSelection) {
            rowToSelect = static_cast<int>(i);
        }
    }

    if (rowToSelect >= 0) {
        ui_->overlayList->setCurrentRow(rowToSelect);
    } else if (!listedIds_.empty()) {
        ui_->overlayList->setCurrentRow(0);
    }

    onOverlaySelectionChanged();
}

void MainWindow::populateInspector(const OverlayState& state) {
    syncingUi_ = true;

    const EulerDegrees euler = quatToEulerDegrees(state.pose.orientation);
    ui_->titleBox->setText(QString::fromStdWString(state.title));

    ui_->xPosSpin->setValue(state.pose.position.x);
    ui_->yPosSpin->setValue(state.pose.position.y);
    ui_->zPosSpin->setValue(state.pose.position.z);

    ui_->xRotationSlider->setValue(static_cast<int>(std::lround(euler.pitchX)));
    ui_->yRotationSlider->setValue(static_cast<int>(std::lround(euler.yawY)));
    ui_->zRotationSlider->setValue(static_cast<int>(std::lround(euler.rollZ)));
    ui_->xRotateValueLabel->setText(QString::number(ui_->xRotationSlider->value()) + QStringLiteral("°"));
    ui_->yRotateValueLabel->setText(QString::number(ui_->yRotationSlider->value()) + QStringLiteral("°"));
    ui_->zRotateValueLabel->setText(QString::number(ui_->zRotationSlider->value()) + QStringLiteral("°"));

    ui_->widthSpin->setValue(state.widthMeters);

    const int opacityPct = static_cast<int>(std::lround(state.alpha * 100.0f));
    ui_->opacitySlider->setValue(opacityPct);
    ui_->opacityValueLabel->setText(QString::number(opacityPct) + QStringLiteral("%"));

    const int curvaturePct = static_cast<int>(std::lround(state.curvature * 100.0f));
    ui_->curvatureSlider->setValue(curvaturePct);
    ui_->curvatureValueLabel->setText(QString::number(curvaturePct) + QStringLiteral("%"));

    ui_->trackingSelect->setCurrentIndex(static_cast<int>(state.anchor));

    for (size_t i = 0; i < kSupportedRefreshRatesFps.size(); ++i) {
        if (kSupportedRefreshRatesFps[i] == state.refreshRateFps) {
            ui_->rateSelect->setCurrentIndex(static_cast<int>(i));
            break;
        }
    }

    ui_->moveLockCheck->setChecked(state.moveLocked);
    syncingUi_ = false;
}

void MainWindow::setInspectorEnabled(bool enabled) {
    ui_->settingsGroupBox->setEnabled(enabled);
}

void MainWindow::onPositionEdited() {
    if (syncingUi_) {
        return;
    }
    const OverlayId id = currentOverlayId();
    if (id == kInvalidOverlayId) {
        return;
    }
    viewModel_.setPosition(id, Vec3{
                                   static_cast<float>(ui_->xPosSpin->value()),
                                   static_cast<float>(ui_->yPosSpin->value()),
                                   static_cast<float>(ui_->zPosSpin->value()),
                               });
}

void MainWindow::onRotationEdited() {
    if (syncingUi_) {
        return;
    }
    ui_->xRotateValueLabel->setText(QString::number(ui_->xRotationSlider->value()) + QStringLiteral("°"));
    ui_->yRotateValueLabel->setText(QString::number(ui_->yRotationSlider->value()) + QStringLiteral("°"));
    ui_->zRotateValueLabel->setText(QString::number(ui_->zRotationSlider->value()) + QStringLiteral("°"));

    const OverlayId id = currentOverlayId();
    if (id == kInvalidOverlayId) {
        return;
    }
    viewModel_.setEulerDegrees(id, EulerDegrees{
                                       static_cast<float>(ui_->xRotationSlider->value()),
                                       static_cast<float>(ui_->yRotationSlider->value()),
                                       static_cast<float>(ui_->zRotationSlider->value()),
                                   });
}

void MainWindow::onWidthChanged(double meters) {
    if (syncingUi_) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setWidthMeters(id, static_cast<float>(meters));
    }
}

void MainWindow::onOpacityChanged(int percent) {
    ui_->opacityValueLabel->setText(QString::number(percent) + QStringLiteral("%"));
    if (syncingUi_) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setAlpha(id, static_cast<float>(percent) / 100.0f);
    }
}

void MainWindow::onCurvatureChanged(int percent) {
    ui_->curvatureValueLabel->setText(QString::number(percent) + QStringLiteral("%"));
    if (syncingUi_) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setCurvature(id, static_cast<float>(percent) / 100.0f);
    }
}

void MainWindow::onTrackingAnchorChanged(int index) {
    if (syncingUi_ || index < 0 || index > 3) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setTrackingAnchor(id, static_cast<TrackingAnchor>(index));
    }
}

void MainWindow::onRefreshRateChanged(int index) {
    if (syncingUi_ || index < 0 || static_cast<size_t>(index) >= kSupportedRefreshRatesFps.size()) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setRefreshRateFps(id, kSupportedRefreshRatesFps[static_cast<size_t>(index)]);
    }
}

void MainWindow::onMoveLockToggled(bool checked) {
    if (syncingUi_) {
        return;
    }
    if (const OverlayId id = currentOverlayId(); id != kInvalidOverlayId) {
        viewModel_.setMoveLocked(id, checked);
    }
}

} // namespace uvr::ui
