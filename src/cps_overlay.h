#pragma once

#include <QWidget>

class QLabel;

class CpsOverlay : public QWidget {
    Q_OBJECT

public:
    explicit CpsOverlay(QWidget* parent = nullptr);
    void setCps(double cps);
    void setOpacityPercent(int percent);

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void applyClickThrough();
    void updateFontBySize();

    QLabel* cpsLabel_ = nullptr;
    int opacityPercent_ = 70;
};
