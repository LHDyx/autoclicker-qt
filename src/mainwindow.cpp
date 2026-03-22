#include "mainwindow.h"

#include <windows.h>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "runtime_utils.h"

namespace {

QString HotkeyText(const QKeySequence& sequence) {
    return sequence.toString(QKeySequence::NativeText);
}

}  // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setupUi();
    applyTheme();
    setupTray();

    engine_.setAutoStopCallback([this] {
        QMetaObject::invokeMethod(this, [this] {
            syncUiState();
            updateOverlayVisibility();
            QMessageBox::information(
                this,
                QStringLiteral("提醒"),
                QStringLiteral("0ms 模式已运行 30 秒并自动停止。\n如需持续 0ms，请将间隔设置为 -1。")
            );
        }, Qt::QueuedConnection);
    });

    loadSettings();
    Runtime::LogEvent(QStringLiteral("settings loaded from %1").arg(Runtime::SettingsFilePath()));

    if (!registerHotkey(hotkeyEdit_->keySequence(), false)) {
        hotkeyEdit_->setKeySequence(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Z));
        onApplyHotkeyClicked();
    } else {
        hotkeyStatusLabel_->setText(QStringLiteral("热键生效中: %1").arg(HotkeyText(hotkeyEdit_->keySequence())));
    }

    canPersistSettings_ = true;
    Runtime::LogEvent("settings persistence enabled");

    cpsTimer_ = new QTimer(this);
    connect(cpsTimer_, &QTimer::timeout, this, &MainWindow::updateCps);
    cpsElapsed_.start();
    cpsTimer_->start(1000);
}

MainWindow::~MainWindow() {
    if (hotkeyRegistered_) {
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotKeyId);
    }
    Runtime::LogEvent("mainwindow destroyed");
}

void MainWindow::startHiddenToTray() {
    trayHidden_ = true;
    hide();
    updateOverlayVisibility();
    Runtime::LogEvent("start hidden to tray");
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#else
bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, long* result) {
#endif
    Q_UNUSED(eventType);
    MSG* msg = static_cast<MSG*>(message);
    if (msg && msg->message == WM_HOTKEY && msg->wParam == kHotKeyId) {
        if (!hotkeyCaptureMode_) {
            onStartStopClicked();
        }
        if (result) {
            *result = 0;
        }
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        QTimer::singleShot(0, this, [this] { updateOverlayVisibility(); });
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveSettings(QStringLiteral("closeEvent"));

    if (!forceQuit_ && closeToTrayCheck_->isChecked()) {
        hide();
        trayHidden_ = true;
        updateOverlayVisibility();
        if (trayIcon_ && trayIcon_->isVisible()) {
            trayIcon_->showMessage(
                QStringLiteral("Auto Clicker"),
                QStringLiteral("程序已最小化到托盘。"),
                QSystemTrayIcon::Information,
                2000
            );
        }
        event->ignore();
        return;
    }

    engine_.stop();
    trayHidden_ = false;
    if (overlay_) {
        overlay_->hide();
    }
    if (trayIcon_) {
        trayIcon_->hide();
    }
    QMainWindow::closeEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == hotkeyEdit_) {
        if (event->type() == QEvent::FocusIn) {
            setHotkeyCaptureMode(true);
        } else if (event->type() == QEvent::FocusOut) {
            setHotkeyCaptureMode(false);
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onStartStopClicked() {
    engine_.toggle();
    syncUiState();
    Runtime::LogEvent(engine_.isRunning() ? "clicker started" : "clicker stopped");
}

void MainWindow::onIntervalChanged(int value) {
    ClickerEngine::Config cfg = engine_.getConfig();
    cfg.intervalMs = value;
    engine_.setConfig(cfg);
    saveSettings(QStringLiteral("onIntervalChanged"));

    if (value == 0) {
        hintLabel_->setText(QStringLiteral("0ms 会在 30 秒后自动停止；持续 0ms 请设为 -1。"));
    } else if (value == -1) {
        hintLabel_->setText(QStringLiteral("-1 表示持续 0ms，请注意资源占用。"));
    } else {
        hintLabel_->setText(QStringLiteral("%1 可全局开始/停止连点。")
                                .arg(HotkeyText(hotkeyEdit_->keySequence())));
    }
}

void MainWindow::onButtonChanged(int index) {
    ClickerEngine::Config cfg = engine_.getConfig();
    cfg.rightButton = (index == 1);
    engine_.setConfig(cfg);
    saveSettings(QStringLiteral("onButtonChanged"));
}

void MainWindow::onApplyHotkeyClicked() {
    if (registerHotkey(hotkeyEdit_->keySequence(), true)) {
        hotkeyStatusLabel_->setText(QStringLiteral("热键生效中: %1").arg(HotkeyText(hotkeyEdit_->keySequence())));
        if (intervalSpin_->value() > 0) {
            hintLabel_->setText(QStringLiteral("%1 可全局开始/停止连点。")
                                    .arg(HotkeyText(hotkeyEdit_->keySequence())));
        }
        saveSettings(QStringLiteral("onApplyHotkeyClicked"));
        setHotkeyCaptureMode(false);
        Runtime::LogEvent(QStringLiteral("hotkey applied: %1").arg(hotkeyEdit_->keySequence().toString(QKeySequence::PortableText)));
    }
}

void MainWindow::onAutoStartChanged(int) {
    if (loadingSettings_) {
        return;
    }

    const bool enabled = autoStartCheck_ && autoStartCheck_->isChecked();
    if (!setAutoStartEnabled(enabled)) {
        QMessageBox::warning(this,
                             QStringLiteral("设置失败"),
                             QStringLiteral("开机自启动设置失败，请检查权限后重试。"));
        QSignalBlocker blocker(autoStartCheck_);
        autoStartCheck_->setChecked(!enabled);
        return;
    }

    saveSettings(QStringLiteral("onAutoStartChanged"));
}

void MainWindow::onAutoStartMinimizedChanged(int) {
    if (loadingSettings_) {
        return;
    }

    if (autoStartCheck_ && autoStartCheck_->isChecked()) {
        if (!setAutoStartEnabled(true)) {
            QMessageBox::warning(this,
                                 QStringLiteral("设置失败"),
                                 QStringLiteral("更新开机自启动参数失败，请检查权限后重试。"));
            return;
        }
    }

    saveSettings(QStringLiteral("onAutoStartMinimizedChanged"));
}

void MainWindow::onCloseToTrayChanged(int) {
    if (loadingSettings_) {
        return;
    }
    saveSettings(QStringLiteral("onCloseToTrayChanged"));
}

void MainWindow::onOverlayGeometryChanged(int) {
    if (loadingSettings_) {
        return;
    }
    applyOverlayGeometryFromUi();
    saveSettings(QStringLiteral("onOverlayGeometryChanged"));
}

void MainWindow::onOverlayEnabledChanged(int) {
    if (loadingSettings_) {
        return;
    }
    updateOverlayVisibility();
    saveSettings(QStringLiteral("onOverlayEnabledChanged"));
}

void MainWindow::onOverlayOpacityChanged(int value) {
    if (loadingSettings_) {
        return;
    }
    if (overlay_) {
        overlay_->setOpacityPercent(value);
    }
    saveSettings(QStringLiteral("onOverlayOpacityChanged"));
}

void MainWindow::onTrayActivated(int reason) {
    if (reason == static_cast<int>(QSystemTrayIcon::Trigger) ||
        reason == static_cast<int>(QSystemTrayIcon::DoubleClick)) {
        onTrayRestoreRequested();
    }
}

void MainWindow::onTrayRestoreRequested() {
    trayHidden_ = false;
    showNormal();
    raise();
    activateWindow();
    updateOverlayVisibility();
    Runtime::LogEvent("window restored from tray");
}

void MainWindow::onTrayQuitRequested() {
    forceQuit_ = true;
    saveSettings(QStringLiteral("onTrayQuitRequested"));
    trayHidden_ = false;
    engine_.stop();
    if (overlay_) {
        overlay_->hide();
    }
    if (trayIcon_) {
        trayIcon_->hide();
    }
    Runtime::LogEvent("tray quit requested");
    QCoreApplication::quit();
}

void MainWindow::updateCps() {
    const std::uint64_t current = engine_.clickCount();
    const std::uint64_t deltaCount = current - lastClickCount_;
    lastClickCount_ = current;

    const qint64 elapsedMs = cpsElapsed_.restart();
    const double seconds = elapsedMs > 0 ? static_cast<double>(elapsedMs) / 1000.0 : 1.0;
    const double cps = engine_.isRunning() ? static_cast<double>(deltaCount) / seconds : 0.0;

    cpsLabel_->setText(QStringLiteral("CPS: %1").arg(cps, 0, 'f', 1));
    if (overlay_) {
        overlay_->setCps(cps);
    }
    updateOverlayVisibility();
}

void MainWindow::setupUi() {
    setWindowTitle(QStringLiteral("Auto Clicker"));
    resize(680, 520);

    central_ = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central_);
    rootLayout->setContentsMargins(20, 20, 20, 20);
    rootLayout->setSpacing(14);

    auto* titleLabel = new QLabel(QStringLiteral("Auto Clicker"), central_);
    QFont titleFont;
    titleFont.setPointSize(20);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);

    auto* subtitleLabel = new QLabel(QStringLiteral("支持热键、托盘和实时 CPS 监控"), central_);

    auto* topCard = new QFrame(central_);
    topCard->setObjectName(QStringLiteral("topCard"));
    auto* topLayout = new QVBoxLayout(topCard);
    topLayout->setContentsMargins(16, 16, 16, 16);
    topLayout->addWidget(titleLabel);
    topLayout->addWidget(subtitleLabel);

    auto* settingsGroup = new QGroupBox(QStringLiteral("连点设置"), central_);
    auto* settingsLayout = new QVBoxLayout(settingsGroup);
    settingsLayout->setSpacing(10);

    auto* intervalLayout = new QHBoxLayout();
    auto* intervalTitle = new QLabel(QStringLiteral("间隔(ms):"), central_);
    intervalSpin_ = new QSpinBox(central_);
    intervalSpin_->setRange(-1, 10000);
    intervalSpin_->setValue(10);
    intervalSpin_->setSingleStep(1);
    intervalLayout->addWidget(intervalTitle);
    intervalLayout->addWidget(intervalSpin_);

    auto* buttonLayout = new QHBoxLayout();
    auto* buttonTitle = new QLabel(QStringLiteral("按钮:"), central_);
    buttonCombo_ = new QComboBox(central_);
    buttonCombo_->addItem(QStringLiteral("left"));
    buttonCombo_->addItem(QStringLiteral("right"));
    buttonLayout->addWidget(buttonTitle);
    buttonLayout->addWidget(buttonCombo_);

    auto* hotkeyLayout = new QHBoxLayout();
    auto* hotkeyTitle = new QLabel(QStringLiteral("全局热键:"), central_);
    hotkeyEdit_ = new QKeySequenceEdit(central_);
    applyHotkeyBtn_ = new QPushButton(QStringLiteral("应用热键"), central_);
    hotkeyStatusLabel_ = new QLabel(QStringLiteral("热键生效中: Ctrl+Alt+Z"), central_);
    hotkeyLayout->addWidget(hotkeyTitle);
    hotkeyLayout->addWidget(hotkeyEdit_, 1);
    hotkeyLayout->addWidget(applyHotkeyBtn_);

    settingsLayout->addLayout(intervalLayout);
    settingsLayout->addLayout(buttonLayout);
    settingsLayout->addLayout(hotkeyLayout);
    settingsLayout->addWidget(hotkeyStatusLabel_);

    advancedToggleBtn_ = new QToolButton(central_);
    advancedToggleBtn_->setText(QStringLiteral("高级设置"));
    advancedToggleBtn_->setCheckable(true);
    advancedToggleBtn_->setChecked(false);
    advancedToggleBtn_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedToggleBtn_->setArrowType(Qt::RightArrow);

    advancedPanel_ = new QWidget(central_);
    auto* advancedLayout = new QVBoxLayout(advancedPanel_);
    advancedLayout->setSpacing(10);
    advancedPanel_->setVisible(false);

    autoStartCheck_ = new QCheckBox(QStringLiteral("开机自启动（当前用户）"), central_);
    autoStartCheck_->setChecked(false);

    autoStartMinimizedCheck_ = new QCheckBox(QStringLiteral("开机启动时最小化到托盘"), central_);
    autoStartMinimizedCheck_->setChecked(true);

    closeToTrayCheck_ = new QCheckBox(QStringLiteral("关闭窗口后最小化到托盘"), central_);
    closeToTrayCheck_->setChecked(false);

    overlayEnabledCheck_ = new QCheckBox(QStringLiteral("启用最小化/托盘 CPS 悬浮窗"), central_);
    overlayEnabledCheck_->setChecked(true);

    auto* overlayOpacityLayout = new QHBoxLayout();
    auto* overlayOpacityTitle = new QLabel(QStringLiteral("悬浮窗不透明度(%):"), central_);
    overlayOpacitySpin_ = new QSpinBox(central_);
    overlayOpacitySpin_->setRange(0, 100);
    overlayOpacitySpin_->setValue(70);
    overlayOpacityLayout->addWidget(overlayOpacityTitle);
    overlayOpacityLayout->addWidget(overlayOpacitySpin_);

    auto* overlayLayout1 = new QHBoxLayout();
    auto* overlayTitle = new QLabel(QStringLiteral("悬浮窗位置/大小:"), central_);
    overlayXSpin_ = new QSpinBox(central_);
    overlayYSpin_ = new QSpinBox(central_);
    overlayWSpin_ = new QSpinBox(central_);
    overlayHSpin_ = new QSpinBox(central_);
    overlayXSpin_->setRange(-10000, 10000);
    overlayYSpin_->setRange(-10000, 10000);
    overlayWSpin_->setRange(80, 1500);
    overlayHSpin_->setRange(40, 800);
    overlayXSpin_->setValue(40);
    overlayYSpin_->setValue(40);
    overlayWSpin_->setValue(180);
    overlayHSpin_->setValue(64);
    overlayLayout1->addWidget(overlayTitle);
    overlayLayout1->addWidget(new QLabel(QStringLiteral("X"), central_));
    overlayLayout1->addWidget(overlayXSpin_);
    overlayLayout1->addWidget(new QLabel(QStringLiteral("Y"), central_));
    overlayLayout1->addWidget(overlayYSpin_);
    overlayLayout1->addWidget(new QLabel(QStringLiteral("W"), central_));
    overlayLayout1->addWidget(overlayWSpin_);
    overlayLayout1->addWidget(new QLabel(QStringLiteral("H"), central_));
    overlayLayout1->addWidget(overlayHSpin_);

    auto* overlayHint = new QLabel(QStringLiteral("当主窗口最小化或在托盘状态时，显示透明且不拦截鼠标的 CPS 悬浮窗。"), central_);
    overlayHint->setWordWrap(true);

    advancedLayout->addWidget(autoStartCheck_);
    advancedLayout->addWidget(autoStartMinimizedCheck_);
    advancedLayout->addWidget(closeToTrayCheck_);
    advancedLayout->addWidget(overlayEnabledCheck_);
    advancedLayout->addLayout(overlayOpacityLayout);
    advancedLayout->addLayout(overlayLayout1);
    advancedLayout->addWidget(overlayHint);

    startStopBtn_ = new QPushButton(QStringLiteral("开始"), central_);
    statusLabel_ = new QLabel(QStringLiteral("状态: 已停止"), central_);
    cpsLabel_ = new QLabel(QStringLiteral("CPS: 0.0"), central_);
    QFont cpsFont;
    cpsFont.setPointSize(18);
    cpsFont.setBold(true);
    cpsLabel_->setFont(cpsFont);

    hintLabel_ = new QLabel(QStringLiteral("Ctrl+Alt+Z 可全局开始/停止连点。"), central_);
    hintLabel_->setWordWrap(true);

    rootLayout->addWidget(topCard);
    rootLayout->addWidget(settingsGroup);
    rootLayout->addWidget(advancedToggleBtn_);
    rootLayout->addWidget(advancedPanel_);
    rootLayout->addWidget(startStopBtn_);
    rootLayout->addWidget(statusLabel_);
    rootLayout->addWidget(cpsLabel_);
    rootLayout->addWidget(hintLabel_);
    rootLayout->addStretch();

    setCentralWidget(central_);

    overlay_ = new CpsOverlay();

    connect(startStopBtn_, &QPushButton::clicked, this, &MainWindow::onStartStopClicked);
    connect(intervalSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onIntervalChanged);
    connect(buttonCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onButtonChanged);
    connect(applyHotkeyBtn_, &QPushButton::clicked,
            this, &MainWindow::onApplyHotkeyClicked);
    connect(autoStartCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        onAutoStartChanged(checked ? Qt::Checked : Qt::Unchecked);
    });
    connect(autoStartMinimizedCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        onAutoStartMinimizedChanged(checked ? Qt::Checked : Qt::Unchecked);
    });
    connect(closeToTrayCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        onCloseToTrayChanged(checked ? Qt::Checked : Qt::Unchecked);
    });
    connect(overlayEnabledCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        onOverlayEnabledChanged(checked ? Qt::Checked : Qt::Unchecked);
    });
    connect(overlayOpacitySpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onOverlayOpacityChanged);
    connect(overlayXSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onOverlayGeometryChanged);
    connect(overlayYSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onOverlayGeometryChanged);
    connect(overlayWSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onOverlayGeometryChanged);
    connect(overlayHSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &MainWindow::onOverlayGeometryChanged);

    hotkeyEdit_->installEventFilter(this);
    connect(hotkeyEdit_, &QKeySequenceEdit::editingFinished, this, [this] {
        setHotkeyCaptureMode(false);
    });
    connect(advancedToggleBtn_, &QToolButton::toggled, this, [this](bool checked) {
        advancedPanel_->setVisible(checked);
        advancedToggleBtn_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
        if (!loadingSettings_) {
            saveSettings(QStringLiteral("advancedToggle"));
        }
    });

    ClickerEngine::Config cfg;
    cfg.intervalMs = intervalSpin_->value();
    cfg.rightButton = false;
    engine_.setConfig(cfg);

    applyOverlayGeometryFromUi();
    overlay_->setOpacityPercent(overlayOpacitySpin_->value());
    syncUiState();
}

void MainWindow::syncUiState() {
    if (engine_.isRunning()) {
        startStopBtn_->setText(QStringLiteral("停止"));
        statusLabel_->setText(QStringLiteral("状态: 运行中"));
        startStopBtn_->setProperty("running", true);
    } else {
        startStopBtn_->setText(QStringLiteral("开始"));
        statusLabel_->setText(QStringLiteral("状态: 已停止"));
        startStopBtn_->setProperty("running", false);
    }

    style()->unpolish(startStopBtn_);
    style()->polish(startStopBtn_);
}

void MainWindow::applyTheme() {
    setStyleSheet(
        "QWidget {"
        "  background: #0f172a;"
        "  color: #e2e8f0;"
        "  font-family: 'Segoe UI';"
        "  font-size: 13px;"
        "}"
        "QFrame#topCard {"
        "  background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #1d4ed8, stop:1 #0ea5e9);"
        "  border-radius: 12px;"
        "}"
        "QGroupBox {"
        "  border: 1px solid #334155;"
        "  border-radius: 10px;"
        "  margin-top: 10px;"
        "  padding-top: 12px;"
        "  background: #111827;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 10px;"
        "  padding: 0 6px;"
        "  color: #93c5fd;"
        "}"
        "QPushButton {"
        "  background: #2563eb;"
        "  border: 0;"
        "  border-radius: 8px;"
        "  padding: 8px 14px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover { background: #3b82f6; }"
        "QPushButton[running=\"true\"] { background: #dc2626; }"
        "QPushButton[running=\"true\"]:hover { background: #ef4444; }"
        "QSpinBox, QComboBox, QKeySequenceEdit {"
        "  background: #0b1220;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 6px;"
        "}"
        "QCheckBox { padding: 4px 0; }"
        "QLabel { background: transparent; }"
    );
}

bool MainWindow::registerHotkey(const QKeySequence& sequence, bool showError) {
    if (sequence.count() < 1) {
        if (showError) {
            QMessageBox::warning(this, QStringLiteral("热键无效"), QStringLiteral("请至少输入一个有效按键组合。"));
        }
        return false;
    }

    Qt::KeyboardModifiers mods = Qt::NoModifier;
    int qtKey = 0;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QKeyCombination kc = sequence[0];
    mods = kc.keyboardModifiers();
    qtKey = kc.key();
    if (qtKey == Qt::Key_unknown) {
        if (showError) {
            QMessageBox::warning(this, QStringLiteral("热键无效"), QStringLiteral("请至少输入一个有效按键组合。"));
        }
        return false;
    }
#else
    if (sequence[0] == 0) {
        if (showError) {
            QMessageBox::warning(this, QStringLiteral("热键无效"), QStringLiteral("请至少输入一个有效按键组合。"));
        }
        return false;
    }
    const int combined = sequence[0];
    mods = static_cast<Qt::KeyboardModifiers>(combined & Qt::KeyboardModifierMask);
    qtKey = (combined & ~Qt::KeyboardModifierMask);
#endif

    unsigned int vk = 0;
    if (!qtKeyToVirtualKey(qtKey, vk)) {
        if (showError) {
            QMessageBox::warning(this, QStringLiteral("热键不支持"), QStringLiteral("当前只支持字母、数字、功能键和部分控制键。"));
        }
        return false;
    }

    UINT mod = MOD_NOREPEAT;
    if (mods & Qt::ControlModifier) {
        mod |= MOD_CONTROL;
    }
    if (mods & Qt::AltModifier) {
        mod |= MOD_ALT;
    }
    if (mods & Qt::ShiftModifier) {
        mod |= MOD_SHIFT;
    }
    if (mods & Qt::MetaModifier) {
        mod |= MOD_WIN;
    }

    if (mod == MOD_NOREPEAT) {
        if (showError) {
            QMessageBox::warning(this, QStringLiteral("热键无效"), QStringLiteral("请至少包含一个修饰键，如 Ctrl/Alt/Shift/Win。"));
        }
        return false;
    }

    if (hotkeyRegistered_) {
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotKeyId);
        hotkeyRegistered_ = false;
    }

    if (!RegisterHotKey(reinterpret_cast<HWND>(winId()), kHotKeyId, mod, vk)) {
        if (showError) {
            QMessageBox::warning(this,
                                 QStringLiteral("注册失败"),
                                 QStringLiteral("热键 %1 注册失败，可能已被其他程序占用。")
                                     .arg(HotkeyText(sequence)));
        }
        return false;
    }

    hotkeyModifiers_ = mod;
    hotkeyVirtualKey_ = vk;
    hotkeyRegistered_ = true;
    return true;
}

void MainWindow::loadSettings() {
    loadingSettings_ = true;

    QSignalBlocker b1(intervalSpin_);
    QSignalBlocker b2(buttonCombo_);
    QSignalBlocker b3(hotkeyEdit_);
    QSignalBlocker b4(autoStartCheck_);
    QSignalBlocker b5(autoStartMinimizedCheck_);
    QSignalBlocker b6(closeToTrayCheck_);
    QSignalBlocker b7(overlayEnabledCheck_);
    QSignalBlocker b8(overlayOpacitySpin_);
    QSignalBlocker b9(overlayXSpin_);
    QSignalBlocker b10(overlayYSpin_);
    QSignalBlocker b11(overlayWSpin_);
    QSignalBlocker b12(overlayHSpin_);
    QSignalBlocker b13(advancedToggleBtn_);

    QSettings s = Runtime::CreateSettings();

    const int interval = s.value(QStringLiteral("click/intervalMs"), 10).toInt();
    const int safeInterval = (interval < -1 || interval > 10000) ? 10 : interval;
    intervalSpin_->setValue(safeInterval);

    const QString button = s.value(QStringLiteral("click/button"), QStringLiteral("left")).toString();
    buttonCombo_->setCurrentIndex(button == QStringLiteral("right") ? 1 : 0);

    const QString hotkey = s.value(QStringLiteral("hotkey/sequence"), QStringLiteral("Ctrl+Alt+Z")).toString();
    const QKeySequence seq = QKeySequence::fromString(hotkey, QKeySequence::PortableText);
    hotkeyEdit_->setKeySequence(seq.isEmpty() ? QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Z) : seq);

    autoStartCheck_->setChecked(isAutoStartEnabled());
    autoStartMinimizedCheck_->setChecked(s.value(QStringLiteral("ui/autoStartMinimized"), true).toBool());
    closeToTrayCheck_->setChecked(s.value(QStringLiteral("ui/closeToTray"), false).toBool());
    overlayEnabledCheck_->setChecked(s.value(QStringLiteral("overlay/enabled"), true).toBool());
    overlayOpacitySpin_->setValue(s.value(QStringLiteral("overlay/opacity"), 70).toInt());
    const bool advancedExpanded = s.value(QStringLiteral("ui/advancedExpanded"), false).toBool();
    advancedToggleBtn_->setChecked(advancedExpanded);
    advancedPanel_->setVisible(advancedExpanded);
    advancedToggleBtn_->setArrowType(advancedExpanded ? Qt::DownArrow : Qt::RightArrow);
    overlayXSpin_->setValue(s.value(QStringLiteral("overlay/x"), 40).toInt());
    overlayYSpin_->setValue(s.value(QStringLiteral("overlay/y"), 40).toInt());
    overlayWSpin_->setValue(s.value(QStringLiteral("overlay/w"), 180).toInt());
    overlayHSpin_->setValue(s.value(QStringLiteral("overlay/h"), 64).toInt());
    overlay_->setOpacityPercent(overlayOpacitySpin_->value());
    applyOverlayGeometryFromUi();

    ClickerEngine::Config cfg = engine_.getConfig();
    cfg.intervalMs = intervalSpin_->value();
    cfg.rightButton = (buttonCombo_->currentIndex() == 1);
    engine_.setConfig(cfg);

    if (cfg.intervalMs == 0) {
        hintLabel_->setText(QStringLiteral("0ms 会在 30 秒后自动停止；持续 0ms 请设为 -1。"));
    } else if (cfg.intervalMs == -1) {
        hintLabel_->setText(QStringLiteral("-1 表示持续 0ms，请注意资源占用。"));
    } else {
        hintLabel_->setText(QStringLiteral("%1 可全局开始/停止连点。")
                                .arg(HotkeyText(hotkeyEdit_->keySequence())));
    }

    Runtime::LogEvent(
        QStringLiteral("settings loaded: interval=%1 button=%2 hotkey=%3 autoStart=%4 autoStartMinimized=%5 closeToTray=%6 overlayEnabled=%7 overlayOpacity=%8 overlayRect=%9,%10,%11,%12 advancedExpanded=%13")
            .arg(intervalSpin_->value())
            .arg(buttonCombo_->currentIndex() == 1 ? QStringLiteral("right") : QStringLiteral("left"))
            .arg(hotkeyEdit_->keySequence().toString(QKeySequence::PortableText))
            .arg(autoStartCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(autoStartMinimizedCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(closeToTrayCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(overlayEnabledCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(overlayOpacitySpin_->value())
            .arg(overlayXSpin_->value())
            .arg(overlayYSpin_->value())
            .arg(overlayWSpin_->value())
            .arg(overlayHSpin_->value())
            .arg(advancedToggleBtn_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
    );

    loadingSettings_ = false;
}

void MainWindow::saveSettings(const QString& reason) const {
    if (!canPersistSettings_ || loadingSettings_) {
        Runtime::LogEvent(
            QStringLiteral("settings save skipped: reason=%1 canPersist=%2 loading=%3")
                .arg(reason)
                .arg(canPersistSettings_ ? QStringLiteral("true") : QStringLiteral("false"))
                .arg(loadingSettings_ ? QStringLiteral("true") : QStringLiteral("false"))
        );
        return;
    }

    QSettings s = Runtime::CreateSettings();
    s.setValue(QStringLiteral("click/intervalMs"), intervalSpin_->value());
    s.setValue(QStringLiteral("click/button"), buttonCombo_->currentIndex() == 1 ? QStringLiteral("right") : QStringLiteral("left"));
    s.setValue(QStringLiteral("hotkey/sequence"), hotkeyEdit_->keySequence().toString(QKeySequence::PortableText));
    s.setValue(QStringLiteral("ui/autoStart"), autoStartCheck_->isChecked());
    s.setValue(QStringLiteral("ui/autoStartMinimized"), autoStartMinimizedCheck_->isChecked());
    s.setValue(QStringLiteral("ui/closeToTray"), closeToTrayCheck_->isChecked());
    s.setValue(QStringLiteral("ui/advancedExpanded"), advancedToggleBtn_->isChecked());
    s.setValue(QStringLiteral("overlay/enabled"), overlayEnabledCheck_->isChecked());
    s.setValue(QStringLiteral("overlay/opacity"), overlayOpacitySpin_->value());
    s.setValue(QStringLiteral("overlay/x"), overlayXSpin_->value());
    s.setValue(QStringLiteral("overlay/y"), overlayYSpin_->value());
    s.setValue(QStringLiteral("overlay/w"), overlayWSpin_->value());
    s.setValue(QStringLiteral("overlay/h"), overlayHSpin_->value());
    s.sync();

    Runtime::LogEvent(
        QStringLiteral("settings saved: reason=%14 interval=%1 button=%2 hotkey=%3 autoStart=%4 autoStartMinimized=%5 closeToTray=%6 overlayEnabled=%7 overlayOpacity=%8 overlayRect=%9,%10,%11,%12 advancedExpanded=%13")
            .arg(intervalSpin_->value())
            .arg(buttonCombo_->currentIndex() == 1 ? QStringLiteral("right") : QStringLiteral("left"))
            .arg(hotkeyEdit_->keySequence().toString(QKeySequence::PortableText))
            .arg(autoStartCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(autoStartMinimizedCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(closeToTrayCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(overlayEnabledCheck_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(overlayOpacitySpin_->value())
            .arg(overlayXSpin_->value())
            .arg(overlayYSpin_->value())
            .arg(overlayWSpin_->value())
            .arg(overlayHSpin_->value())
            .arg(advancedToggleBtn_->isChecked() ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(reason)
    );
}

bool MainWindow::setAutoStartEnabled(bool enabled) {
    QSettings runKey(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
        QSettings::NativeFormat
    );
    const QString valueName = QStringLiteral("LHDyxAutoClickerQt");

    if (enabled) {
        runKey.setValue(valueName, autoStartCommand());
    } else {
        runKey.remove(valueName);
    }
    runKey.sync();

    const bool regOk = (runKey.status() == QSettings::NoError);
    const bool startupOk = setStartupFolderEnabled(enabled);
    const bool ok = regOk && startupOk;

    const QString currentRegValue = runKey.value(valueName).toString();
    Runtime::LogEvent(
        QStringLiteral("autoStart set: enabled=%1 status=%2 regOk=%3 startupOk=%4 regValue=%5 scriptPath=%6")
            .arg(enabled ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(ok ? QStringLiteral("ok") : QStringLiteral("error"))
            .arg(regOk ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(startupOk ? QStringLiteral("true") : QStringLiteral("false"))
            .arg(currentRegValue)
            .arg(startupScriptPath())
    );
    return ok;
}

bool MainWindow::isAutoStartEnabled() const {
    QSettings runKey(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
        QSettings::NativeFormat
    );
    const QString valueName = QStringLiteral("LHDyxAutoClickerQt");
    const QString value = runKey.value(valueName).toString();
    return !value.trimmed().isEmpty() || hasStartupFolderEntry();
}

QString MainWindow::autoStartCommand() const {
    const QString exePath = QCoreApplication::applicationFilePath();
    QString command = QStringLiteral("\"%1\"").arg(exePath);
    if (autoStartMinimizedCheck_ && autoStartMinimizedCheck_->isChecked()) {
        command += QStringLiteral(" --startup-minimized");
    }
    return command;
}

bool MainWindow::setStartupFolderEnabled(bool enabled) {
    const QString scriptPath = startupScriptPath();
    QFile scriptFile(scriptPath);

    if (!enabled) {
        if (!scriptFile.exists()) {
            return true;
        }
        return scriptFile.remove();
    }

    const QFileInfo info(scriptPath);
    QDir dir = info.dir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        return false;
    }

    if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return false;
    }

    const QByteArray content =
        QByteArray("@echo off\r\n") +
        QByteArray("start \"\" ") + autoStartCommand().toUtf8() + QByteArray("\r\n");
    const qint64 written = scriptFile.write(content);
    scriptFile.close();
    return written == content.size();
}

bool MainWindow::hasStartupFolderEntry() const {
    return QFile::exists(startupScriptPath());
}

QString MainWindow::startupScriptPath() const {
    const QString appData = qEnvironmentVariable("APPDATA");
    return QDir(appData).filePath(QStringLiteral("Microsoft/Windows/Start Menu/Programs/Startup/LHDyxAutoClickerQt.cmd"));
}

void MainWindow::setHotkeyCaptureMode(bool enabled) {
    if (hotkeyCaptureMode_ == enabled) {
        return;
    }
    hotkeyCaptureMode_ = enabled;

    if (enabled) {
        if (hotkeyRegistered_) {
            UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotKeyId);
            hotkeyRegistered_ = false;
        }
        hotkeyStatusLabel_->setText(QStringLiteral("正在录入热键... 此时不会触发连点"));
        Runtime::LogEvent("hotkey capture enabled");
    } else {
        if (!hotkeyRegistered_) {
            registerHotkey(hotkeyEdit_->keySequence(), false);
        }
        hotkeyStatusLabel_->setText(QStringLiteral("热键生效中: %1").arg(HotkeyText(hotkeyEdit_->keySequence())));
        Runtime::LogEvent("hotkey capture disabled");
    }
}

void MainWindow::setupTray() {
    trayIcon_ = new QSystemTrayIcon(this);
    QIcon icon = windowIcon();
    if (icon.isNull()) {
        icon = style()->standardIcon(QStyle::SP_ComputerIcon);
        setWindowIcon(icon);
    }
    trayIcon_->setIcon(icon);
    trayIcon_->setToolTip(QStringLiteral("Auto Clicker"));

    trayMenu_ = new QMenu(this);
    trayRestoreAction_ = trayMenu_->addAction(QStringLiteral("显示主窗口"));
    trayQuitAction_ = trayMenu_->addAction(QStringLiteral("退出"));
    trayIcon_->setContextMenu(trayMenu_);

    connect(trayRestoreAction_, &QAction::triggered, this, &MainWindow::onTrayRestoreRequested);
    connect(trayQuitAction_, &QAction::triggered, this, &MainWindow::onTrayQuitRequested);
    connect(trayIcon_, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);

    trayIcon_->show();
}

void MainWindow::updateOverlayVisibility() {
    if (!overlay_) {
        return;
    }

    const bool shouldShow = overlayEnabledCheck_ && overlayEnabledCheck_->isChecked() && (trayHidden_ || isMinimized());
    if (shouldShow) {
        applyOverlayGeometryFromUi();
        overlay_->setOpacityPercent(overlayOpacitySpin_->value());
        if (!overlay_->isVisible()) {
            overlay_->show();
        }
    } else {
        overlay_->hide();
    }
}

void MainWindow::applyOverlayGeometryFromUi() {
    if (!overlay_) {
        return;
    }
    overlay_->setGeometry(overlayXSpin_->value(), overlayYSpin_->value(),
                          overlayWSpin_->value(), overlayHSpin_->value());
}

bool MainWindow::qtKeyToVirtualKey(int qtKey, unsigned int& virtualKey) {
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        virtualKey = static_cast<UINT>('A' + (qtKey - Qt::Key_A));
        return true;
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        virtualKey = static_cast<UINT>('0' + (qtKey - Qt::Key_0));
        return true;
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) {
        virtualKey = static_cast<UINT>(VK_F1 + (qtKey - Qt::Key_F1));
        return true;
    }

    switch (qtKey) {
    case Qt::Key_Escape:
        virtualKey = VK_ESCAPE;
        return true;
    case Qt::Key_Tab:
        virtualKey = VK_TAB;
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        virtualKey = VK_RETURN;
        return true;
    case Qt::Key_Space:
        virtualKey = VK_SPACE;
        return true;
    case Qt::Key_Insert:
        virtualKey = VK_INSERT;
        return true;
    case Qt::Key_Delete:
        virtualKey = VK_DELETE;
        return true;
    case Qt::Key_Home:
        virtualKey = VK_HOME;
        return true;
    case Qt::Key_End:
        virtualKey = VK_END;
        return true;
    case Qt::Key_PageUp:
        virtualKey = VK_PRIOR;
        return true;
    case Qt::Key_PageDown:
        virtualKey = VK_NEXT;
        return true;
    case Qt::Key_Left:
        virtualKey = VK_LEFT;
        return true;
    case Qt::Key_Up:
        virtualKey = VK_UP;
        return true;
    case Qt::Key_Right:
        virtualKey = VK_RIGHT;
        return true;
    case Qt::Key_Down:
        virtualKey = VK_DOWN;
        return true;
    default:
        return false;
    }
}
