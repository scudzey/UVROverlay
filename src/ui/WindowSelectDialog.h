#pragma once

#include "OverlayModel.h"
#include "OverlayViewModel.h"

#include <QDialog>

#include <optional>
#include <vector>

namespace Ui {
class WindowSelectDialog;
}

namespace uvr::ui {

class WindowSelectDialog final : public QDialog {
    Q_OBJECT

public:
    explicit WindowSelectDialog(const OverlayViewModel& viewModel, QWidget* parent = nullptr);
    ~WindowSelectDialog() override;

    std::optional<WindowInfo> selectedWindow() const;

private slots:
    void refreshWindowList();

private:
    Ui::WindowSelectDialog* ui_ = nullptr;
    const OverlayViewModel& viewModel_;
    std::vector<WindowInfo> windows_;
};

} // namespace uvr::ui
