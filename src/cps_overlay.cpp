#include "cps_overlay.h"

#include <windows.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QShowEvent>

CpsOverlay::CpsOverlay(QWidget* parent)
    : QWidget(parent) {
    setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 6, 10, 6);

    cpsLabel_ = new QLabel(QStringLiteral("CPS 0.0"), this);
    cpsLabel_->setAlignment(Qt::AlignCenter);
    cpsLabel_->setStyleSheet(
        "QLabel {"
        "  color: #f8fafc;"
        "  background: rgba(15, 23, 42, 180);"
        "  border: 1px solid rgba(59, 130, 246, 160);"
        "  border-radius: 10px;"
        "  padding: 8px 12px;"
        "  font-size: 18px;"
        "  font-weight: 700;"
        "}"
    );

    layout->addWidget(cpsLabel_);
    setOpacityPercent(opacityPercent_);
    updateFontBySize();
}

void CpsOverlay::setCps(double cps) {
    cpsLabel_->setText(QStringLiteral("CPS %1").arg(cps, 0, 'f', 1));
}

void CpsOverlay::setOpacityPercent(int percent) {
    if (percent < 0) {
        percent = 0;
    } else if (percent > 100) {
        percent = 100;
    }
    opacityPercent_ = percent;

    const int alpha = (opacityPercent_ * 255) / 100;
    cpsLabel_->setStyleSheet(
        QStringLiteral(
            "QLabel {"
            "  color: #f8fafc;"
            "  background: rgba(15, 23, 42, %1);"
            "  border: 1px solid rgba(59, 130, 246, 180);"
            "  border-radius: 10px;"
            "  padding: 8px 12px;"
            "  font-weight: 700;"
            "}"
        ).arg(alpha)
    );
}

void CpsOverlay::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    applyClickThrough();
    updateFontBySize();
}

void CpsOverlay::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateFontBySize();
}

void CpsOverlay::applyClickThrough() {
    HWND hwnd = reinterpret_cast<HWND>(winId());
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    ex |= WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
}

void CpsOverlay::updateFontBySize() {
    const int h = height();
    int point = h / 3;
    if (point < 10) {
        point = 10;
    } else if (point > 48) {
        point = 48;
    }

    QFont f = cpsLabel_->font();
    f.setPointSize(point);
    f.setBold(true);
    cpsLabel_->setFont(f);
}
