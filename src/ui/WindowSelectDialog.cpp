#include "WindowSelectDialog.h"
#include "ui_WindowSelectDialog.h"

namespace uvr::ui {

WindowSelectDialog::WindowSelectDialog(const OverlayViewModel& viewModel, QWidget* parent)
    : QDialog(parent), ui_(new Ui::WindowSelectDialog), viewModel_(viewModel) {
    ui_->setupUi(this);
    connect(ui_->windowRefreshButton, &QPushButton::clicked, this, &WindowSelectDialog::refreshWindowList);
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    refreshWindowList();
}

WindowSelectDialog::~WindowSelectDialog() {
    delete ui_;
}

void WindowSelectDialog::refreshWindowList() {
    ui_->windowCombo->clear();
    windows_ = viewModel_.enumerateWindows();
    for (const auto& win : windows_) {
        QString label = QString::fromStdWString(win.title);
        if (!win.executableName.empty()) {
            label += QStringLiteral("  [") + QString::fromStdWString(win.executableName) + QStringLiteral("]");
        }
        ui_->windowCombo->addItem(label);
    }
}

std::optional<WindowInfo> WindowSelectDialog::selectedWindow() const {
    const int idx = ui_->windowCombo->currentIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= windows_.size()) {
        return std::nullopt;
    }
    return windows_[static_cast<size_t>(idx)];
}

} // namespace uvr::ui
