#pragma once

#include <QMainWindow>
#include <QElapsedTimer>
#include <QKeySequence>
#include <QSystemTrayIcon>
#include <QtGlobal>

#include <cstdint>

#include "clicker_engine.h"
#include "cps_overlay.h"

class QLabel;
class QPushButton;
class QSpinBox;
class QComboBox;
class QKeySequenceEdit;
class QCheckBox;
class QToolButton;
class QTimer;
class QSystemTrayIcon;
class QMenu;
class QAction;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    void startHiddenToTray();

protected:
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
#else
    bool nativeEvent(const QByteArray& eventType, void* message, long* result) override;
#endif
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onStartStopClicked();
    void onIntervalChanged(int value);
    void onButtonChanged(int index);
    void onApplyHotkeyClicked();
    void onAutoStartChanged(int state);
    void onAutoStartMinimizedChanged(int state);
    void onCloseToTrayChanged(int state);
    void onOverlayGeometryChanged(int);
    void onOverlayEnabledChanged(int state);
    void onOverlayOpacityChanged(int value);
    void updateCps();
    void onTrayActivated(int reason);
    void onTrayRestoreRequested();
    void onTrayQuitRequested();

private:
    void setupUi();
    void syncUiState();
    void applyTheme();
    bool registerHotkey(const QKeySequence& sequence, bool showError);
    static bool qtKeyToVirtualKey(int qtKey, unsigned int& virtualKey);
    void loadSettings();
    void saveSettings(const QString& reason = QString()) const;
    void setHotkeyCaptureMode(bool enabled);
    void setupTray();
    void updateOverlayVisibility();
    void applyOverlayGeometryFromUi();
    bool setAutoStartEnabled(bool enabled);
    bool isAutoStartEnabled() const;
    QString autoStartCommand() const;
    bool setStartupFolderEnabled(bool enabled);
    bool hasStartupFolderEntry() const;
    QString startupScriptPath() const;

    static constexpr int kHotKeyId = 1001;

    ClickerEngine engine_;

    QWidget* central_ = nullptr;
    QSpinBox* intervalSpin_ = nullptr;
    QComboBox* buttonCombo_ = nullptr;
    QKeySequenceEdit* hotkeyEdit_ = nullptr;
    QPushButton* applyHotkeyBtn_ = nullptr;
    QToolButton* advancedToggleBtn_ = nullptr;
    QWidget* advancedPanel_ = nullptr;
    QCheckBox* autoStartCheck_ = nullptr;
    QCheckBox* autoStartMinimizedCheck_ = nullptr;
    QCheckBox* closeToTrayCheck_ = nullptr;
    QCheckBox* overlayEnabledCheck_ = nullptr;
    QSpinBox* overlayOpacitySpin_ = nullptr;
    QSpinBox* overlayXSpin_ = nullptr;
    QSpinBox* overlayYSpin_ = nullptr;
    QSpinBox* overlayWSpin_ = nullptr;
    QSpinBox* overlayHSpin_ = nullptr;
    QPushButton* startStopBtn_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* cpsLabel_ = nullptr;
    QLabel* hintLabel_ = nullptr;
    QLabel* hotkeyStatusLabel_ = nullptr;

    QTimer* cpsTimer_ = nullptr;
    QElapsedTimer cpsElapsed_;
    std::uint64_t lastClickCount_ = 0;
    unsigned int hotkeyModifiers_ = 0;
    unsigned int hotkeyVirtualKey_ = 0;
    bool hotkeyRegistered_ = false;
    bool hotkeyCaptureMode_ = false;
    bool loadingSettings_ = false;
    bool canPersistSettings_ = false;
    bool trayHidden_ = false;
    bool forceQuit_ = false;

    CpsOverlay* overlay_ = nullptr;
    QSystemTrayIcon* trayIcon_ = nullptr;
    QMenu* trayMenu_ = nullptr;
    QAction* trayRestoreAction_ = nullptr;
    QAction* trayQuitAction_ = nullptr;
};
