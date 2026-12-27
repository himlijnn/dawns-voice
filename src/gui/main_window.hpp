// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "core/audio_host.hpp"
#include "core/config_store.hpp"
#include "core/i18n.hpp"
#include "gui/about_dialog.hpp"
#include "gui/icon_loader.hpp"
#include "gui/theme.hpp"
#include "gui/widgets.hpp"
#include "platform/global_hotkey.hpp"

namespace dawn::gui
{

    inline QString u8(const char *s)
    {
        return QString::fromUtf8(s);
    }

    inline QIcon createAppIcon()
    {
        return loadAppIcon();
    }

    // Build a crisp multi-resolution tray icon with an optional bottom-right status dot:
    //   dotColor invalid -> clean base icon (stopped)
    //   green (#22C55E)  -> live FX active
    //   amber (#F59E0B)  -> bypass active
    inline QIcon createTrayStatusIcon(const QColor &dotColor)
    {
        if (!dotColor.isValid())
            return loadAppIcon();
        const QPixmap src = loadIconPixmap(64);
        if (src.isNull())
            return QIcon();

        QIcon icon;
        for (int sz : {16, 24, 32, 48, 64})
        {
            QPixmap pm(sz, sz);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            const QPixmap scaled = (sz == src.width())
                                       ? src
                                       : src.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawPixmap(0, 0, scaled);

            const qreal d = std::max<qreal>(7.5, sz * 0.48);
            const QRectF dotRect(sz - d, sz - d, d, d);
            p.setPen(Qt::NoPen);
            p.setBrush(dotColor);
            p.drawEllipse(dotRect);
            p.end();
            icon.addPixmap(pm);
        }
        return icon;
    }

    class MainWindow final : public QMainWindow
    {
    public:
        MainWindow(dawn::VoiceFXParams &params,
                   dawn::VoiceFXTelemetry &tel,
                   dawn::AppPreferences &prefs,
                   QWidget *parent = nullptr)
            : QMainWindow(parent), params_(params), tel_(tel), prefs_(prefs), globalHotkeys_(this)
        {
            lang_ = dawn::i18n::parseLang(prefs_.language);
            defaultStyleName_ = QApplication::style() ? QApplication::style()->objectName() : QString();
            defaultSystemPalette_ = QApplication::palette();
            appIcon_ = createAppIcon();
            trayIconLive_ = createTrayStatusIcon(QColor(34, 197, 94));
            trayIconBypass_ = createTrayStatusIcon(QColor(245, 158, 11));
            setWindowIcon(appIcon_);
            QApplication::setWindowIcon(appIcon_);
            setMinimumSize(400, 300);
            resize(560, 440);

            buildMenus();
            buildTrayIcon();

            auto *central = new QWidget(this);
            auto *root = new QVBoxLayout(central);
            root->setSpacing(8);

            // Main 3-tab layout: [General] + [Preset Config] + [Shortcuts]
            mainTabs_ = new QTabWidget(central);
            mainTabs_->addTab(buildGeneralTab(), "");
            mainTabs_->addTab(buildPresetConfigTab(), "");
            mainTabs_->addTab(buildShortcutsTab(), "");
            root->addWidget(mainTabs_, 1);

            statusLbl_ = new QLabel(central);
            statusLbl_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            root->addWidget(statusLbl_);

            setCentralWidget(central);

            setupShortcuts();
            applyTheme(prefs_.theme);

            if (auto *hints = QGuiApplication::styleHints())
            {
                connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme)
                        {
                if (prefs_.theme == "system") {
                    applyTheme("system");
                } });
            }

            refreshPresets();
            refreshDevices();
            retranslateUi();

            auto *timer = new QTimer(this);
            connect(timer, &QTimer::timeout, this, [this]
                    { updateMeters(); });
            timer->start(33);
        }

        ~MainWindow() override
        {
            host_.stop();
            if (trayIcon_)
                trayIcon_->hide();
            dawn::ConfigStore::savePreferences(prefs_);
        }

        void forceQuit() { quitApp(); }
        void bringToFront() { restoreFromTray(); }
        void setBeforeRestartCallback(std::function<void()> cb) { beforeRestart_ = std::move(cb); }
        void selectMainTab(int idx)
        {
            if (mainTabs_ && idx >= 0 && idx < mainTabs_->count())
                mainTabs_->setCurrentIndex(idx);
        }

    protected:
        void showEvent(QShowEvent *event) override
        {
            QMainWindow::showEvent(event);
            applyNativeWindowDarkTitleBar(this, currentIsDark_);
            updateTrayState();
        }

        void hideEvent(QHideEvent *event) override
        {
            QMainWindow::hideEvent(event);
            updateTrayState();
        }

        void closeEvent(QCloseEvent *event) override
        {
            if (!reallyQuit_ && prefs_.minimizeToTray && trayIcon_ && QSystemTrayIcon::isSystemTrayAvailable())
            {
                hide();
                event->ignore();
                return;
            }
            host_.stop();
            if (trayIcon_)
                trayIcon_->hide();
            event->accept();
        }

    private:
        struct ShortcutBinding
        {
            std::string *prefField = nullptr;
            int hotkeyHandle = -1;
            HotkeyEdit *edit = nullptr;
            QLabel *label = nullptr;
            QPushButton *clearBtn = nullptr;
        };

        const dawn::i18n::Strings &S() const noexcept { return dawn::i18n::tr(lang_); }

        static float dbToNorm(float db) noexcept
        {
            return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        }

        void buildMenus()
        {
            // 1. File menu
            fileMenu_ = menuBar()->addMenu("");
            openDirAct_ = fileMenu_->addAction("");
            fileMenu_->addSeparator();
            quitAct_ = fileMenu_->addAction("");

            connect(openDirAct_, &QAction::triggered, this, []
                    { QDesktopServices::openUrl(QUrl::fromLocalFile(
                          QString::fromStdString(dawn::ConfigStore::appDataDir().string()))); });
            connect(quitAct_, &QAction::triggered, this, [this]
                    { quitApp(); });

            // 2. Presets topbar submenu (preset switch list only)
            presetsMenu_ = menuBar()->addMenu("");
            presetSelectGroup_ = new QActionGroup(this);
            presetSelectGroup_->setExclusive(true);

            // 3. Preferences topbar menu (Language submenu, Theme submenu, Tray toggle)
            prefsMenu_ = menuBar()->addMenu("");

            langSubMenu_ = prefsMenu_->addMenu("");
            auto *langGroup = new QActionGroup(this);
            langGroup->setExclusive(true);

            langZhAct_ = langSubMenu_->addAction(QString::fromUtf8("简体中文"));
            langZhAct_->setCheckable(true);
            langEnAct_ = langSubMenu_->addAction("English");
            langEnAct_->setCheckable(true);
            langGroup->addAction(langZhAct_);
            langGroup->addAction(langEnAct_);
            langZhAct_->setChecked(lang_ == dawn::i18n::Lang::ZhCN);
            langEnAct_->setChecked(lang_ == dawn::i18n::Lang::En);

            connect(langZhAct_, &QAction::triggered, this, [this]
                    { setLanguage(dawn::i18n::Lang::ZhCN); });
            connect(langEnAct_, &QAction::triggered, this, [this]
                    { setLanguage(dawn::i18n::Lang::En); });

            themeSubMenu_ = prefsMenu_->addMenu("");
            auto *themeGroup = new QActionGroup(this);
            themeGroup->setExclusive(true);

            themeSystemAct_ = themeSubMenu_->addAction("");
            themeSystemAct_->setCheckable(true);
            themeLightAct_ = themeSubMenu_->addAction("");
            themeLightAct_->setCheckable(true);
            themeDarkAct_ = themeSubMenu_->addAction("");
            themeDarkAct_->setCheckable(true);
            themeGroup->addAction(themeSystemAct_);
            themeGroup->addAction(themeLightAct_);
            themeGroup->addAction(themeDarkAct_);

            themeSystemAct_->setChecked(prefs_.theme == "system");
            themeLightAct_->setChecked(prefs_.theme == "light");
            themeDarkAct_->setChecked(prefs_.theme == "dark");

            connect(themeSystemAct_, &QAction::triggered, this, [this]
                    { setTheme("system"); });
            connect(themeLightAct_, &QAction::triggered, this, [this]
                    { setTheme("light"); });
            connect(themeDarkAct_, &QAction::triggered, this, [this]
                    { setTheme("dark"); });

            prefsMenu_->addSeparator();

            minToTrayAct_ = prefsMenu_->addAction("");
            minToTrayAct_->setCheckable(true);
            minToTrayAct_->setChecked(prefs_.minimizeToTray);
            connect(minToTrayAct_, &QAction::toggled, this, [this](bool checked)
                    { setMinimizeToTray(checked); });

            // 4. Help topbar menu (Check for Updates + About; AboutRole integrates natively on macOS)
            helpMenu_ = menuBar()->addMenu("");
            checkUpdatesAct_ = helpMenu_->addAction("");
            aboutAct_ = helpMenu_->addAction("");
            aboutAct_->setMenuRole(QAction::AboutRole);

            connect(checkUpdatesAct_, &QAction::triggered, this, []
                    { QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/himlijnn/dawns-voice/releases"))); });
            connect(aboutAct_, &QAction::triggered, this, [this]
                    { showAboutDialog(); });
        }

        void showAboutDialog()
        {
            AboutDialog dlg(lang_, currentIsDark_, this);
            dlg.exec();
        }

        void setMinimizeToTray(bool checked)
        {
            prefs_.minimizeToTray = checked;
            dawn::ConfigStore::savePreferences(prefs_);
            if (minToTrayAct_ && minToTrayAct_->isChecked() != checked)
            {
                minToTrayAct_->blockSignals(true);
                minToTrayAct_->setChecked(checked);
                minToTrayAct_->blockSignals(false);
            }
            if (trayMinToTrayAct_ && trayMinToTrayAct_->isChecked() != checked)
            {
                trayMinToTrayAct_->blockSignals(true);
                trayMinToTrayAct_->setChecked(checked);
                trayMinToTrayAct_->blockSignals(false);
            }
            if (trayIcon_)
                trayIcon_->setVisible(checked || !isVisible());
        }

        void buildTrayIcon()
        {
            if (!QSystemTrayIcon::isSystemTrayAvailable())
                return;

            trayIcon_ = new QSystemTrayIcon(appIcon_, this);
            trayMenu_ = new QMenu(this);

            // Layout:
            //   Show / Hide Window (bold, dynamic)
            //   ---
            //   Start / Stop       [hotkey]
            //   Bypass             [hotkey]
            //   Preset: <name>     (all presets expanded inline, checkable)
            //   ---
            //   Minimize to Tray
            //   Restart
            //   Quit
            trayShowAct_ = trayMenu_->addAction("");
            QFont boldFont = trayShowAct_->font();
            boldFont.setBold(true);
            trayShowAct_->setFont(boldFont);

            trayMenu_->addSeparator();

            trayToggleLiveAct_ = trayMenu_->addAction("");
            trayBypassAct_ = trayMenu_->addAction("");
            trayBypassAct_->setCheckable(true);

            trayPresetGroup_ = new QActionGroup(this);
            trayPresetGroup_->setExclusive(true);

            trayPresetSepAfter_ = trayMenu_->addSeparator();

            trayMinToTrayAct_ = trayMenu_->addAction("");
            trayMinToTrayAct_->setCheckable(true);
            trayMinToTrayAct_->setChecked(prefs_.minimizeToTray);
            trayRestartAct_ = trayMenu_->addAction("");
            trayQuitAct_ = trayMenu_->addAction("");

            connect(trayMenu_, &QMenu::aboutToShow, this, [this]
                    { updateTrayState(); });
            connect(trayShowAct_, &QAction::triggered, this, [this]
                    {
            if (isVisible() && !isMinimized()) {
                hide();
            } else {
                restoreFromTray();
            } });
            connect(trayToggleLiveAct_, &QAction::triggered, this, [this]
                    { toggleLive(); });
            connect(trayBypassAct_, &QAction::toggled, this, [this](bool on)
                    {
            if (bypassBtn_->isChecked() != on) bypassBtn_->setChecked(on); });
            connect(trayMinToTrayAct_, &QAction::toggled, this, [this](bool checked)
                    { setMinimizeToTray(checked); });
            connect(trayRestartAct_, &QAction::triggered, this, [this]
                    { restartApp(); });
            connect(trayQuitAct_, &QAction::triggered, this, [this]
                    { quitApp(); });

            connect(trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason)
                    {
            if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
                if (!isVisible() || isMinimized() || !isActiveWindow()) {
                    restoreFromTray();
                } else {
                    hide();
                }
            } });

            trayIcon_->setContextMenu(trayMenu_);
            trayIcon_->setVisible(prefs_.minimizeToTray);
        }

        void updateTrayState()
        {
            const auto &s = S();
            if (trayShowAct_)
            {
                const bool shown = isVisible() && !isMinimized();
                trayShowAct_->setText(u8(shown ? s.trayHide : s.trayShow));
            }
            updateTrayShortcutLabels();
            if (!trayIcon_)
                return;

            const bool running = host_.isRunning();
            const bool bypass = params_.bypass.load(std::memory_order_acquire);
            const int state = !running ? 0 : (bypass ? 2 : 1);
            if (state != trayIconState_)
            {
                trayIconState_ = state;
                trayIcon_->setIcon(state == 0 ? appIcon_ : (state == 1 ? trayIconLive_ : trayIconBypass_));
            }

            const QString preset = QString::fromStdString(prefs_.lastPreset);
            QString tip;
            if (!running)
            {
                tip = QStringLiteral("%1 - %2").arg(u8(s.appTitle), u8(s.trayStatusStopped));
            }
            else if (bypass)
            {
                tip = QStringLiteral("%1 - %2 · %3").arg(u8(s.appTitle), u8(s.trayStatusBypass), preset);
            }
            else
            {
                tip = QStringLiteral("%1 - %2 · %3").arg(u8(s.appTitle), u8(s.trayStatusLive), preset);
            }
            trayIcon_->setToolTip(tip);
        }

        void restoreFromTray()
        {
            showNormal();
            raise();
            activateWindow();
        }

        void restartApp()
        {
            host_.stop();
            if (trayIcon_)
                trayIcon_->hide();
            dawn::ConfigStore::savePreferences(prefs_);
            if (beforeRestart_)
                beforeRestart_();
            QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList{QStringLiteral("--restarting")});
            reallyQuit_ = true;
            close();
            qApp->quit();
        }

        void quitApp()
        {
            reallyQuit_ = true;
            close();
            qApp->quit();
        }

        void setLanguage(dawn::i18n::Lang newLang)
        {
            lang_ = newLang;
            prefs_.language = dawn::i18n::langCode(lang_);
            dawn::ConfigStore::savePreferences(prefs_);
            retranslateUi();
        }

        void setTheme(const std::string &mode)
        {
            prefs_.theme = mode;
            dawn::ConfigStore::savePreferences(prefs_);
            applyTheme(mode);
        }

        void applyTheme(const std::string &mode)
        {
            // NEVER call qApp->setStyleSheet(...) — global QSS overrides native controls.
            const bool isDark = (mode == "dark") || (mode == "system" && detectSystemIsDark());
            currentIsDark_ = isDark;

            if (auto *hints = QGuiApplication::styleHints())
            {
                if (mode == "light")
                    hints->setColorScheme(Qt::ColorScheme::Light);
                else if (mode == "dark")
                    hints->setColorScheme(Qt::ColorScheme::Dark);
                else
                    hints->setColorScheme(Qt::ColorScheme::Unknown);
            }

            // Use the OS default style in Light mode (and on styles that support dark mode like
            // windows11 / macOS / KDE). On Windows 10's `windowsvista` (whose UxTheme bitmaps are
            // light-only and cannot paint dark buttons/menus/combos), follow Qt 6's official dark-mode
            // convention of switching to Fusion for Dark mode, and restoring the native style for Light!
            const bool styleLacksDarkMode =
                defaultStyleName_.compare("windowsvista", Qt::CaseInsensitive) == 0 ||
                defaultStyleName_.compare("windows", Qt::CaseInsensitive) == 0;

            if (isDark && styleLacksDarkMode)
            {
                QApplication::setStyle(new PolishedProxyStyle(QStyleFactory::create("Fusion")));
                QApplication::setPalette(makeModernDarkPalette());
            }
            else
            {
                if (!defaultStyleName_.isEmpty())
                {
                    if (QStyle *s = QStyleFactory::create(defaultStyleName_))
                    {
                        QApplication::setStyle(new PolishedProxyStyle(s));
                    }
                }
                if (isDark)
                {
                    QApplication::setPalette(makeModernDarkPalette());
                }
                else
                {
                    // Restore the true OS startup palette (NOT style()->standardPalette(),
                    // which returns classic Win98 beige #D4D0C8 on Windows!).
                    QApplication::setPalette(defaultSystemPalette_);
                }
            }

            applyNativeWindowDarkTitleBar(this, isDark);
            update();
        }

        static QScrollArea *wrapInScrollArea(QWidget *content)
        {
            content->setBackgroundRole(QPalette::Base);
            content->setAutoFillBackground(false);
            auto *area = new QScrollArea();
            area->setWidget(content);
            area->setWidgetResizable(true);
            area->setFrameShape(QFrame::NoFrame);
            area->setBackgroundRole(QPalette::Base);
            area->setAutoFillBackground(false);
            area->viewport()->setBackgroundRole(QPalette::Base);
            area->viewport()->setAutoFillBackground(false);
            return area;
        }

        // ========================================================================
        // Tab 1: General (Clean Home Page — Routing, Low Latency, Live Meters)
        // ========================================================================
        QWidget *buildGeneralTab()
        {
            auto *page = new QWidget();
            auto *layout = new QVBoxLayout(page);
            layout->setContentsMargins(4, 4, 4, 4);
            layout->setSpacing(8);

            ioBox_ = new QGroupBox(page);
            auto *ioGrid = new QGridLayout(ioBox_);
            inDevLbl_ = new QLabel(ioBox_);
            outDevLbl_ = new QLabel(ioBox_);
            inCombo_ = new QComboBox(ioBox_);
            inCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            inCombo_->setMinimumContentsLength(10);
            outCombo_ = new QComboBox(ioBox_);
            outCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            outCombo_->setMinimumContentsLength(10);
            refreshBtn_ = new QPushButton(ioBox_);
            addOutBtn_ = new QPushButton(ioBox_);
            extraOutLayout_ = new QVBoxLayout();
            extraOutLayout_->setContentsMargins(0, 0, 0, 0);
            extraOutLayout_->setSpacing(6);
            lowLatCheck_ = new QCheckBox(ioBox_);
            lowLatCheck_->setChecked(prefs_.lowLatency);

            startBtn_ = new QPushButton(ioBox_);
            bypassBtn_ = new QPushButton(ioBox_);
            bypassBtn_->setCheckable(true);
            activePresetBadge_ = new QLabel(ioBox_);
            activePresetBadge_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

            ioGrid->addWidget(inDevLbl_, 0, 0);
            ioGrid->addWidget(inCombo_, 0, 1, 1, 2);
            ioGrid->addWidget(refreshBtn_, 0, 3);
            ioGrid->addWidget(outDevLbl_, 1, 0);
            ioGrid->addWidget(outCombo_, 1, 1, 1, 2);
            ioGrid->addWidget(addOutBtn_, 1, 3);
            ioGrid->addLayout(extraOutLayout_, 2, 0, 1, 4);
            ioGrid->addWidget(lowLatCheck_, 3, 0, 1, 4);

            auto *btnRow = new QHBoxLayout();
            btnRow->addWidget(startBtn_);
            btnRow->addWidget(bypassBtn_);
            btnRow->addSpacing(12);
            btnRow->addWidget(activePresetBadge_);
            btnRow->addStretch();
            ioGrid->addLayout(btnRow, 4, 0, 1, 4);
            ioGrid->setColumnStretch(1, 1);
            layout->addWidget(ioBox_);

            // Restore persisted extra output device rows
            for (int devIdx : prefs_.extraPlaybackDeviceIndices)
            {
                addExtraOutputRow(devIdx, false);
            }

            monBox_ = new QGroupBox(page);
            auto *monGrid = new QGridLayout(monBox_);
            inMeterLbl_ = new QLabel(monBox_);
            denMeterLbl_ = new QLabel(monBox_);
            vadMeterLbl_ = new QLabel(monBox_);
            outMeterLbl_ = new QLabel(monBox_);

            inBar_ = new MeterBar(monBox_);
            denBar_ = new MeterBar(monBox_);
            vadBar_ = new MeterBar(monBox_);
            outLBar_ = new MeterBar(monBox_);
            outRBar_ = new MeterBar(monBox_);

            inValLbl_ = new QLabel("-inf dB", monBox_);
            denValLbl_ = new QLabel("-inf dB", monBox_);
            vadValLbl_ = new QLabel("0%", monBox_);
            outValLbl_ = new QLabel("-inf / -inf dB", monBox_);
            pitchLbl_ = new QLabel("F0: -- Hz", monBox_);
            pitchLbl_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

            monGrid->addWidget(inMeterLbl_, 0, 0);
            monGrid->addWidget(inBar_, 0, 1);
            monGrid->addWidget(inValLbl_, 0, 2);

            monGrid->addWidget(denMeterLbl_, 1, 0);
            monGrid->addWidget(denBar_, 1, 1);
            monGrid->addWidget(denValLbl_, 1, 2);

            monGrid->addWidget(vadMeterLbl_, 2, 0);
            monGrid->addWidget(vadBar_, 2, 1);
            monGrid->addWidget(vadValLbl_, 2, 2);

            monGrid->addWidget(outMeterLbl_, 3, 0);
            auto *outBars = new QVBoxLayout();
            outBars->setSpacing(2);
            outBars->addWidget(outLBar_);
            outBars->addWidget(outRBar_);
            monGrid->addLayout(outBars, 3, 1);
            monGrid->addWidget(outValLbl_, 3, 2);

            monGrid->addWidget(pitchLbl_, 4, 0, 1, 3);
            monGrid->setColumnStretch(1, 1);
            layout->addWidget(monBox_);
            layout->addStretch();

            connect(refreshBtn_, &QPushButton::clicked, this, [this]
                    { refreshDevices(); });
            connect(addOutBtn_, &QPushButton::clicked, this, [this]
                    { onAddExtraOutput(); });
            connect(startBtn_, &QPushButton::clicked, this, [this]
                    { toggleLive(); });
            connect(bypassBtn_, &QPushButton::toggled, this, [this](bool on)
                    {
            params_.bypass.store(on, std::memory_order_release);
            if (trayBypassAct_ && trayBypassAct_->isChecked() != on) {
                trayBypassAct_->blockSignals(true);
                trayBypassAct_->setChecked(on);
                trayBypassAct_->blockSignals(false);
            }
            updateBypassVisualState(); });
            connect(lowLatCheck_, &QCheckBox::toggled, this, [this](bool on)
                    {
            prefs_.lowLatency = on;
            dawn::ConfigStore::savePreferences(prefs_);
            restartLiveIfRunning(); });
            connect(inCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int)
                    {
            prefs_.captureDeviceIndex = inCombo_->currentData().toInt();
            dawn::ConfigStore::savePreferences(prefs_);
            restartLiveIfRunning(); });
            connect(outCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int)
                    {
            prefs_.playbackDeviceIndex = outCombo_->currentData().toInt();
            dawn::ConfigStore::savePreferences(prefs_);
            restartLiveIfRunning(); });

            return wrapInScrollArea(page);
        }

        // ========================================================================
        // Tab 2: Preset Config (All Sliders, Switches & 2-Row Preset Bar)
        // ========================================================================
        QWidget *buildPresetConfigTab()
        {
            auto *page = new QWidget();
            page->setBackgroundRole(QPalette::Base);
            page->setAutoFillBackground(false);
            auto *layout = new QVBoxLayout(page);
            layout->setContentsMargins(4, 4, 4, 4);
            layout->setSpacing(6);

            presetBox_ = new QGroupBox(page);
            auto *presetVBox = new QVBoxLayout(presetBox_);
            presetVBox->setSpacing(6);

            auto *presetTopRow = new QHBoxLayout();
            presetLbl_ = new QLabel(presetBox_);
            presetCombo_ = new QComboBox(presetBox_);
            presetCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            presetCombo_->setMinimumContentsLength(10);
            presetTopRow->addWidget(presetLbl_);
            presetTopRow->addWidget(presetCombo_, 1);

            auto *presetBtnRow = new QHBoxLayout();
            presetBtnRow->setSpacing(6);
            savePresetBtn_ = new QPushButton(presetBox_);
            saveAsPresetBtn_ = new QPushButton(presetBox_);
            delPresetBtn_ = new QPushButton(presetBox_);
            resetBtn_ = new QPushButton(presetBox_);
            presetBtnRow->addWidget(savePresetBtn_);
            presetBtnRow->addWidget(saveAsPresetBtn_);
            presetBtnRow->addWidget(delPresetBtn_);
            presetBtnRow->addStretch();
            presetBtnRow->addWidget(resetBtn_);

            presetVBox->addLayout(presetTopRow);
            presetVBox->addLayout(presetBtnRow);
            layout->addWidget(presetBox_);

            paramSubTabs_ = new QTabWidget(page);
            paramSubTabs_->setDocumentMode(true);
            paramSubTabs_->addTab(wrapInScrollArea(buildPreprocTab()), "");
            paramSubTabs_->addTab(wrapInScrollArea(buildPitchTab()), "");
            paramSubTabs_->addTab(wrapInScrollArea(buildFxTab()), "");
            layout->addWidget(paramSubTabs_, 1);

            connect(presetCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx)
                    {
            if (idx < 0) return;
            selectPreset(presetCombo_->currentText().toStdString()); });
            connect(savePresetBtn_, &QPushButton::clicked, this, [this]
                    { onSavePreset(); });
            connect(saveAsPresetBtn_, &QPushButton::clicked, this, [this]
                    { onSavePresetAs(); });
            connect(delPresetBtn_, &QPushButton::clicked, this, [this]
                    { onDeletePreset(); });
            connect(resetBtn_, &QPushButton::clicked, this, [this]
                    { onResetDefaults(); });

            return page;
        }

        // ========================================================================
        // Tab 3: Shortcuts (Customizable Single Keys & Key Combinations)
        // ========================================================================
        QWidget *buildShortcutsTab()
        {
            auto *page = new QWidget();
            auto *layout = new QVBoxLayout(page);
            layout->setContentsMargins(4, 4, 4, 4);
            layout->setSpacing(8);

            shortcutsHintLbl_ = new QLabel(page);
            shortcutsHintLbl_->setWordWrap(true);
            layout->addWidget(shortcutsHintLbl_);

            shortcutsBox_ = new QGroupBox(page);
            auto *form = new QFormLayout(shortcutsBox_);

            auto addRow = [&](std::string &prefField, std::function<void()> action)
            {
                ShortcutBinding b;
                b.prefField = &prefField;
                b.label = new QLabel(shortcutsBox_);
                b.hotkeyHandle = globalHotkeys_.addBinding(
                    QKeySequence(QString::fromStdString(prefField)), std::move(action));

                auto *row = new QWidget(shortcutsBox_);
                row->setAutoFillBackground(false);
                auto *h = new QHBoxLayout(row);
                h->setContentsMargins(0, 0, 0, 0);
                h->setSpacing(6);

                b.edit = new HotkeyEdit(QKeySequence(QString::fromStdString(prefField)), row);
                b.edit->onFocusIn = [this]
                { globalHotkeys_.pauseAll(); };
                b.edit->onFocusOut = [this]
                {
                    const auto failed = globalHotkeys_.resumeAll();
                    if (!failed.empty())
                    {
                        statusLbl_->setText(u8(S().msgHotkeyConflict) +
                                            failed.front().toString(QKeySequence::NativeText));
                    }
                };
                b.clearBtn = new QPushButton(row);
                b.clearBtn->setMaximumWidth(64);

                h->addWidget(b.edit, 1);
                h->addWidget(b.clearBtn);
                form->addRow(b.label, row);

                const size_t idx = shortcutBindings_.size();
                shortcutBindings_.push_back(b);

                connect(b.edit, &QKeySequenceEdit::keySequenceChanged, this, [this, idx](const QKeySequence &seq)
                        {
                auto& item = shortcutBindings_[idx];
                const std::string portable = seq.toString(QKeySequence::PortableText).toStdString();
                *item.prefField = portable;
                const bool ok = globalHotkeys_.updateBinding(item.hotkeyHandle, seq);
                dawn::ConfigStore::savePreferences(prefs_);
                updateShortcutTooltips();
                if (!ok && !seq.isEmpty()) {
                    statusLbl_->setText(u8(S().msgHotkeyConflict) + seq.toString(QKeySequence::NativeText));
                } });
                connect(b.clearBtn, &QPushButton::clicked, this, [this, idx]
                        { shortcutBindings_[idx].edit->clear(); });
            };

            addRow(prefs_.hkToggleLive, [this]
                   { toggleLive(); });
            addRow(prefs_.hkToggleBypass, [this]
                   { bypassBtn_->toggle(); });
            addRow(prefs_.hkNextPreset, [this]
                   { cyclePreset(+1); });
            addRow(prefs_.hkPrevPreset, [this]
                   { cyclePreset(-1); });
            addRow(prefs_.hkAutoCalib, [this]
                   { onAutoCalibratePitch(); });
            addRow(prefs_.hkRefreshDevices, [this]
                   { refreshDevices(); });

            layout->addWidget(shortcutsBox_);

            auto *bottomRow = new QHBoxLayout();
            resetShortcutsBtn_ = new QPushButton(page);
            bottomRow->addStretch();
            bottomRow->addWidget(resetShortcutsBtn_);
            layout->addLayout(bottomRow);
            layout->addStretch();

            connect(resetShortcutsBtn_, &QPushButton::clicked, this, [this]
                    {
            prefs_.resetShortcuts();
            dawn::ConfigStore::savePreferences(prefs_);
            for (auto& b : shortcutBindings_) {
                const QKeySequence seq(QString::fromStdString(*b.prefField));
                b.edit->blockSignals(true);
                b.edit->setKeySequence(seq);
                b.edit->blockSignals(false);
                globalHotkeys_.updateBinding(b.hotkeyHandle, seq);
            }
            updateShortcutTooltips(); });

            return wrapInScrollArea(page);
        }

        void setupShortcuts()
        {
            updateShortcutTooltips();
        }

        static QString withMenuShortcut(const QString &label, const std::string &portableKey)
        {
            if (portableKey.empty())
                return label;
            const QString nativeKey = QKeySequence(QString::fromStdString(portableKey)).toString(QKeySequence::NativeText);
            return nativeKey.isEmpty() ? label : (label + "\t" + nativeKey);
        }

        void updateTrayShortcutLabels()
        {
            const auto &s = S();
            if (trayToggleLiveAct_)
            {
                const QString base = host_.isRunning() ? u8(s.btnStopLive) : u8(s.btnStartLive);
                trayToggleLiveAct_->setText(withMenuShortcut(base, prefs_.hkToggleLive));
            }
            if (trayBypassAct_)
            {
                trayBypassAct_->setText(withMenuShortcut(u8(s.btnBypass), prefs_.hkToggleBypass));
            }
            if (trayQuitAct_)
            {
                trayQuitAct_->setText(u8(s.actionQuit));
            }
        }

        void updateShortcutTooltips()
        {
            auto fmt = [](const std::string &s)
            {
                return s.empty() ? QString() : QKeySequence(QString::fromStdString(s)).toString(QKeySequence::NativeText);
            };
            startBtn_->setToolTip(fmt(prefs_.hkToggleLive));
            bypassBtn_->setToolTip(fmt(prefs_.hkToggleBypass));
            autoCalibBtn_->setToolTip(fmt(prefs_.hkAutoCalib));
            refreshBtn_->setToolTip(fmt(prefs_.hkRefreshDevices));
            updateTrayShortcutLabels();
        }

        void cyclePreset(int delta)
        {
            const auto list = dawn::ConfigStore::listPresets();
            if (list.size() <= 1)
                return;
            int cur = 0;
            for (size_t i = 0; i < list.size(); ++i)
            {
                if (list[i] == prefs_.lastPreset)
                {
                    cur = static_cast<int>(i);
                    break;
                }
            }
            const int next = (cur + delta + static_cast<int>(list.size())) % static_cast<int>(list.size());
            selectPreset(list[static_cast<size_t>(next)]);
        }

        void onAutoCalibratePitch()
        {
            const float avg = tel_.avgVoicePitchHz.load(std::memory_order_relaxed);
            if (avg > 65.0f)
            {
                const float sug = std::round(dawn::PitchMonitor::suggestedOffsetSemitones(avg) * 2.0f) * 0.5f;
                params_.inputPitchOffsetSt.store(sug, std::memory_order_relaxed);
                syncUiFromParams();
                statusLbl_->setText(QString("Input Pitch Offset = %1 st (F0 %2 Hz)")
                                        .arg(sug, 0, 'f', 1)
                                        .arg(avg, 0, 'f', 1));
            }
            else
            {
                statusLbl_->setText(u8(S().statusSpeakFirst));
            }
        }

        void selectPreset(const std::string &name)
        {
            if (dawn::ConfigStore::loadPreset(name, params_))
            {
                prefs_.lastPreset = name;
                dawn::ConfigStore::savePreferences(prefs_);
                syncUiFromParams();
                refreshPresets();
                statusLbl_->setText(u8(S().msgPresetLoaded) + QString::fromStdString(name));
            }
        }

        void onSavePreset()
        {
            const std::string name = prefs_.lastPreset.empty() ? std::string(dawn::kDefaultPresetName) : prefs_.lastPreset;
            if (dawn::ConfigStore::savePreset(name, params_))
            {
                dawn::ConfigStore::savePreferences(prefs_);
                statusLbl_->setText(u8(S().msgPresetSaved) + QString::fromStdString(name));
            }
        }

        void onSavePresetAs()
        {
            bool ok = false;
            const QString name = QInputDialog::getText(
                this, u8(S().dlgSaveAsTitle), u8(S().dlgSaveAsPrompt),
                QLineEdit::Normal, "", &ok);
            if (!ok || name.trimmed().isEmpty())
                return;

            const std::string stdName = name.trimmed().toStdString();
            if (dawn::ConfigStore::savePreset(stdName, params_))
            {
                prefs_.lastPreset = stdName;
                dawn::ConfigStore::savePreferences(prefs_);
                refreshPresets();
                statusLbl_->setText(u8(S().msgPresetSaved) + QString::fromStdString(stdName));
            }
        }

        void onDeletePreset()
        {
            const std::string name = prefs_.lastPreset;
            if (name == dawn::kDefaultPresetName)
            {
                QMessageBox::information(this, u8(S().dlgDeleteTitle), u8(S().msgCannotDeleteDefault));
                return;
            }
            if (QMessageBox::question(this, u8(S().dlgDeleteTitle), u8(S().dlgDeleteConfirm)) != QMessageBox::Yes)
            {
                return;
            }
            if (dawn::ConfigStore::deletePreset(name))
            {
                prefs_.lastPreset = dawn::kDefaultPresetName;
                dawn::ConfigStore::loadPreset(prefs_.lastPreset, params_);
                dawn::ConfigStore::savePreferences(prefs_);
                refreshPresets();
                syncUiFromParams();
                statusLbl_->setText(u8(S().msgPresetDeleted) + QString::fromStdString(name));
            }
        }

        void onResetDefaults()
        {
            params_.resetDefaults();
            syncUiFromParams();
            statusLbl_->setText(u8(S().statusReset));
        }

        void rebuildPresetsMenu(const std::vector<std::string> &list)
        {
            presetsMenu_->clear();
            for (const auto &name : list)
            {
                auto *act = presetsMenu_->addAction(QString::fromStdString(name));
                act->setCheckable(true);
                act->setChecked(name == prefs_.lastPreset);
                presetSelectGroup_->addAction(act);
                connect(act, &QAction::triggered, this, [this, name]
                        { selectPreset(name); });
            }

            if (trayMenu_ && trayPresetSepAfter_)
            {
                for (QAction *oldAct : trayPresetActions_)
                {
                    trayMenu_->removeAction(oldAct);
                    if (trayPresetGroup_)
                        trayPresetGroup_->removeAction(oldAct);
                    delete oldAct;
                }
                trayPresetActions_.clear();

                const QString prefix = u8(S().trayPresetPrefix);
                for (const auto &name : list)
                {
                    auto *act = new QAction(prefix + QString::fromStdString(name), trayMenu_);
                    act->setCheckable(true);
                    act->setChecked(name == prefs_.lastPreset);
                    trayPresetGroup_->addAction(act);
                    trayMenu_->insertAction(trayPresetSepAfter_, act);
                    trayPresetActions_.push_back(act);
                    connect(act, &QAction::triggered, this, [this, name]
                            { selectPreset(name); });
                }
            }
            updateTrayState();
        }

        void refreshPresets()
        {
            const auto list = dawn::ConfigStore::listPresets();

            presetCombo_->blockSignals(true);
            presetCombo_->clear();
            int selIdx = 0;
            for (size_t i = 0; i < list.size(); ++i)
            {
                presetCombo_->addItem(QString::fromStdString(list[i]));
                if (list[i] == prefs_.lastPreset)
                    selIdx = static_cast<int>(i);
            }
            if (presetCombo_->count() > 0)
                presetCombo_->setCurrentIndex(selIdx);
            presetCombo_->blockSignals(false);

            const bool isDef = (prefs_.lastPreset == dawn::kDefaultPresetName);
            delPresetBtn_->setEnabled(!isDef);
            rebuildPresetsMenu(list);
            updateActivePresetBadge();
        }

        void updateActivePresetBadge()
        {
            activePresetBadge_->setText(u8(S().labelPreset) + QString::fromStdString(prefs_.lastPreset));
        }

        QLabel *addSliderRow(QFormLayout *form, std::atomic<float> &atom,
                             float minV, float maxV, float step, const QString &suffix,
                             QWidget *trailingWidget = nullptr)
        {
            auto *lbl = new QLabel();
            auto *row = new QWidget();
            row->setAutoFillBackground(false);
            auto *h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);

            const int steps = std::max(1, static_cast<int>(std::round((maxV - minV) / step)));
            auto *slider = new QSlider(Qt::Horizontal, row);
            slider->setRange(0, steps);

            auto *spin = new QDoubleSpinBox(row);
            spin->setRange(minV, maxV);
            spin->setSingleStep(step);
            spin->setDecimals(step < 0.1f ? 3 : (step < 1.0f ? 1 : 0));
            spin->setSuffix(suffix);
            spin->setMinimumWidth(72);

            auto sync = [slider, spin, &atom, minV, step]()
            {
                const float v = atom.load(std::memory_order_relaxed);
                slider->blockSignals(true);
                spin->blockSignals(true);
                slider->setValue(static_cast<int>(std::round((v - minV) / step)));
                spin->setValue(v);
                slider->blockSignals(false);
                spin->blockSignals(false);
            };
            sync();
            syncCallbacks_.push_back(sync);

            connect(slider, &QSlider::valueChanged, this, [spin, &atom, minV, step](int pos)
                    {
            const float v = minV + pos * step;
            atom.store(v, std::memory_order_relaxed);
            spin->blockSignals(true);
            spin->setValue(v);
            spin->blockSignals(false); });
            connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [slider, &atom, minV, step](double v)
                    {
            atom.store(static_cast<float>(v), std::memory_order_relaxed);
            slider->blockSignals(true);
            slider->setValue(static_cast<int>(std::round((v - minV) / step)));
            slider->blockSignals(false); });

            h->addWidget(slider, 1);
            h->addWidget(spin);
            if (trailingWidget)
            {
                trailingWidget->setParent(row);
                h->addWidget(trailingWidget);
            }
            form->addRow(lbl, row);
            return lbl;
        }

        QCheckBox *addCheckRow(QFormLayout *form, std::atomic<bool> &atom)
        {
            auto *cb = new QCheckBox();
            auto sync = [cb, &atom]()
            {
                cb->blockSignals(true);
                cb->setChecked(atom.load(std::memory_order_relaxed));
                cb->blockSignals(false);
            };
            sync();
            syncCallbacks_.push_back(sync);
            connect(cb, &QCheckBox::toggled, this, [&atom](bool on)
                    { atom.store(on, std::memory_order_relaxed); });
            form->addRow(cb);
            return cb;
        }

        QWidget *buildPreprocTab()
        {
            auto *w = new QWidget();
            auto *form = new QFormLayout(w);
            chkHpf_ = addCheckRow(form, params_.hpfEnabled);
            lblHpfCutoff_ = addSliderRow(form, params_.hpfFreqHz, 30.0f, 250.0f, 5.0f, " Hz");
            chkRnnoise_ = addCheckRow(form, params_.rnnoiseEnabled);
            lblRnnoiseMix_ = addSliderRow(form, params_.rnnoiseMix, 0.0f, 1.0f, 0.05f, "");
            chkVad_ = addCheckRow(form, params_.vadGateEnabled);
            lblVadThresh_ = addSliderRow(form, params_.vadThreshold, 0.0f, 0.98f, 0.02f, "");
            lblVadGrace_ = addSliderRow(form, params_.vadGraceMs, 0.0f, 800.0f, 20.0f, " ms");
            lblVadLook_ = addSliderRow(form, params_.vadLookaheadMs, 0.0f, 50.0f, 5.0f, " ms");
            chkGate_ = addCheckRow(form, params_.gateEnabled);
            lblGateThresh_ = addSliderRow(form, params_.gateThresholdDb, -70.0f, -6.0f, 0.5f, " dB");
            return w;
        }

        QWidget *buildPitchTab()
        {
            auto *w = new QWidget();
            auto *form = new QFormLayout(w);
            lblInGain_ = addSliderRow(form, params_.inputGainDb, -24.0f, 24.0f, 0.5f, " dB");
            autoCalibBtn_ = new QPushButton(w);
            connect(autoCalibBtn_, &QPushButton::clicked, this, [this]
                    { onAutoCalibratePitch(); });
            lblInPitch_ = addSliderRow(form, params_.inputPitchOffsetSt, -12.0f, 12.0f, 0.5f, " st", autoCalibBtn_);
            lblInFormant_ = addSliderRow(form, params_.inputFormantOffsetSt, -6.0f, 6.0f, 0.5f, " st");
            chkPitch1_ = addCheckRow(form, params_.pitch1Enabled);
            lblPitch1_ = addSliderRow(form, params_.pitch1Semitones, -12.0f, 12.0f, 0.5f, " st");
            chkPitch2_ = addCheckRow(form, params_.pitch2Enabled);
            lblPitch2_ = addSliderRow(form, params_.pitch2Semitones, -12.0f, 18.0f, 0.5f, " st");
            lblFormant2_ = addSliderRow(form, params_.pitch2FormantSemitones, -8.0f, 8.0f, 0.5f, " st");
            lblMasterGain_ = addSliderRow(form, params_.masterGainDb, -24.0f, 12.0f, 0.5f, " dB");
            return w;
        }

        QWidget *buildFxTab()
        {
            auto *w = new QWidget();
            auto *form = new QFormLayout(w);
            chkOtt_ = addCheckRow(form, params_.ottEnabled);
            lblOttDepth_ = addSliderRow(form, params_.ottDepth, 0.0f, 1.0f, 0.05f, "");
            lblOttOut_ = addSliderRow(form, params_.ottOutGainDb, -6.0f, 18.0f, 0.5f, " dB");
            chkCrush_ = addCheckRow(form, params_.bitcrushEnabled);
            lblCrushSr_ = addSliderRow(form, params_.bitcrushSampleRateHz, 4000.0f, 32000.0f, 200.0f, " Hz");
            chkReverb_ = addCheckRow(form, params_.reverbEnabled);
            lblRevMix_ = addSliderRow(form, params_.reverbMix, 0.0f, 0.8f, 0.01f, "");
            lblRevDecay_ = addSliderRow(form, params_.reverbDecayS, 0.3f, 5.0f, 0.1f, " s");
            chkDelay_ = addCheckRow(form, params_.delayEnabled);
            lblDelayMs_ = addSliderRow(form, params_.delayMs, 20.0f, 600.0f, 10.0f, " ms");
            lblDelayMix_ = addSliderRow(form, params_.delayMix, 0.0f, 0.6f, 0.01f, "");
            chkHaas_ = addCheckRow(form, params_.haasEnabled);
            lblHaasMs_ = addSliderRow(form, params_.haasDelayMs, 0.0f, 30.0f, 0.5f, " ms");
            return w;
        }

        void retranslateUi()
        {
            const auto &s = S();
            setWindowTitle(u8(s.appTitle));
            if (trayIcon_)
                trayIcon_->setToolTip(u8(s.appTitle));

            fileMenu_->setTitle(u8(s.menuFile));
            openDirAct_->setText(u8(s.actionOpenConfigDir));
            quitAct_->setText(u8(s.actionQuit));

            presetsMenu_->setTitle(u8(s.menuPresets));

            prefsMenu_->setTitle(u8(s.menuPreferences));
            langSubMenu_->setTitle(u8(s.menuLanguage));
            themeSubMenu_->setTitle(u8(s.menuTheme));
            themeSystemAct_->setText(u8(s.themeSystem));
            themeLightAct_->setText(u8(s.themeLight));
            themeDarkAct_->setText(u8(s.themeDark));
            minToTrayAct_->setText(u8(s.actionMinimizeToTray));

            helpMenu_->setTitle(u8(s.menuHelp));
            checkUpdatesAct_->setText(u8(s.actionCheckUpdates));
            aboutAct_->setText(u8(s.actionAbout));

            if (trayMinToTrayAct_)
                trayMinToTrayAct_->setText(u8(s.actionMinimizeToTray));
            if (trayRestartAct_)
                trayRestartAct_->setText(u8(s.actionRestart));
            rebuildPresetsMenu(dawn::ConfigStore::listPresets());
            updateTrayState();

            mainTabs_->setTabText(0, u8(s.tabGeneral));
            mainTabs_->setTabText(1, u8(s.tabPresetConfig));
            mainTabs_->setTabText(2, u8(s.tabShortcuts));

            presetBox_->setTitle(u8(s.groupPresets));
            presetLbl_->setText(u8(s.labelPreset));
            savePresetBtn_->setText(u8(s.btnSave));
            saveAsPresetBtn_->setText(u8(s.btnSaveAs));
            delPresetBtn_->setText(u8(s.btnDelete));
            resetBtn_->setText(u8(s.btnResetDefault));
            updateActivePresetBadge();

            ioBox_->setTitle(u8(s.groupRouting));
            inDevLbl_->setText(u8(s.labelInputMic));
            refreshBtn_->setText(u8(s.btnRefresh));
            addOutBtn_->setText(u8(s.btnAddOutput));
            lowLatCheck_->setText(u8(s.checkLowLatency));
            startBtn_->setText(host_.isRunning() ? u8(s.btnStopLive) : u8(s.btnStartLive));
            updateBypassVisualState();
            if (inCombo_->count() > 0 && inCombo_->itemData(0).toInt() == -1)
                inCombo_->setItemText(0, u8(s.sysDefault));
            if (outCombo_->count() > 0 && outCombo_->itemData(0).toInt() == -1)
                outCombo_->setItemText(0, u8(s.sysDefault));
            for (const auto &row : extraOutRows_)
            {
                if (row.combo->count() > 0 && row.combo->itemData(0).toInt() == -1)
                    row.combo->setItemText(0, u8(s.sysDefault));
            }
            updateOutputRowLabels();

            monBox_->setTitle(u8(s.groupMonitor));
            inMeterLbl_->setText(u8(s.meterInputRaw));
            denMeterLbl_->setText(u8(s.meterPostDenoise));
            vadMeterLbl_->setText(u8(s.meterVad));
            outMeterLbl_->setText(u8(s.meterOutputLR));
            autoCalibBtn_->setText(u8(s.btnAutoCalib));

            paramSubTabs_->setTabText(0, u8(s.tabDenoise));
            paramSubTabs_->setTabText(1, u8(s.tabPitch));
            paramSubTabs_->setTabText(2, u8(s.tabFx));

            chkHpf_->setText(u8(s.chkHpf));
            lblHpfCutoff_->setText(u8(s.lblHpfCutoff));
            chkRnnoise_->setText(u8(s.chkRnnoise));
            lblRnnoiseMix_->setText(u8(s.lblRnnoiseMix));
            chkVad_->setText(u8(s.chkVad));
            lblVadThresh_->setText(u8(s.lblVadThresh));
            lblVadGrace_->setText(u8(s.lblVadGrace));
            lblVadLook_->setText(u8(s.lblVadLookahead));
            chkGate_->setText(u8(s.chkGate));
            lblGateThresh_->setText(u8(s.lblGateThresh));

            lblInGain_->setText(u8(s.lblInputGain));
            lblInPitch_->setText(u8(s.lblInputPitch));
            lblInFormant_->setText(u8(s.lblInputFormant));
            chkPitch1_->setText(u8(s.chkPitch1));
            lblPitch1_->setText(u8(s.lblPitch1Shift));
            chkPitch2_->setText(u8(s.chkPitch2));
            lblPitch2_->setText(u8(s.lblPitch2Shift));
            lblFormant2_->setText(u8(s.lblPitch2Formant));
            lblMasterGain_->setText(u8(s.lblMasterGain));

            chkOtt_->setText(u8(s.chkOtt));
            lblOttDepth_->setText(u8(s.lblOttDepth));
            lblOttOut_->setText(u8(s.lblOttOutGain));
            chkCrush_->setText(u8(s.chkBitcrush));
            lblCrushSr_->setText(u8(s.lblBitcrushSr));
            chkReverb_->setText(u8(s.chkReverb));
            lblRevMix_->setText(u8(s.lblReverbMix));
            lblRevDecay_->setText(u8(s.lblReverbDecay));
            chkDelay_->setText(u8(s.chkDelay));
            lblDelayMs_->setText(u8(s.lblDelayTime));
            lblDelayMix_->setText(u8(s.lblDelayMix));
            chkHaas_->setText(u8(s.chkHaas));
            lblHaasMs_->setText(u8(s.lblHaasDelay));

            // Shortcuts tab labels
            shortcutsBox_->setTitle(u8(s.groupShortcuts));
            shortcutsHintLbl_->setText(u8(s.shortcutsHint));
            resetShortcutsBtn_->setText(u8(s.btnResetShortcuts));
            const char *hkLabels[6] = {
                s.hkToggleLive, s.hkToggleBypass, s.hkNextPreset, s.hkPrevPreset,
                s.hkAutoCalib, s.hkRefreshDevices};
            for (size_t i = 0; i < shortcutBindings_.size() && i < 6; ++i)
            {
                shortcutBindings_[i].label->setText(u8(hkLabels[i]));
                shortcutBindings_[i].clearBtn->setText(u8(s.btnClear));
            }

            updateShortcutTooltips();
            unifyActionButtonWidths();
            if (!host_.isRunning())
                statusLbl_->setText(u8(s.statusReady));
        }

        void unifyActionButtonWidths()
        {
            QPushButton *btns[6] = {
                startBtn_, bypassBtn_, savePresetBtn_, saveAsPresetBtn_, delPresetBtn_, resetBtn_};
            int maxW = 76;
            for (QPushButton *b : btns)
            {
                if (!b)
                    continue;
                b->setMinimumWidth(0);
                b->setMaximumWidth(QWIDGETSIZE_MAX);
                maxW = std::max(maxW, b->sizeHint().width());
            }
            // Round up to a multiple of 4 logical px for crisp DPI alignment
            maxW = (maxW + 3) & ~3;
            for (QPushButton *b : btns)
            {
                if (b)
                    b->setFixedWidth(maxW);
            }
            unifyRoutingControlWidths();
        }

        void unifyRoutingControlWidths()
        {
            int btnW = 72;
            if (refreshBtn_)
            {
                refreshBtn_->setMinimumWidth(0);
                refreshBtn_->setMaximumWidth(QWIDGETSIZE_MAX);
                btnW = std::max(btnW, refreshBtn_->sizeHint().width());
            }
            if (addOutBtn_)
            {
                addOutBtn_->setMinimumWidth(0);
                addOutBtn_->setMaximumWidth(QWIDGETSIZE_MAX);
                btnW = std::max(btnW, addOutBtn_->sizeHint().width());
            }
            for (const auto &r : extraOutRows_)
            {
                r.removeBtn->setMinimumWidth(0);
                r.removeBtn->setMaximumWidth(QWIDGETSIZE_MAX);
                btnW = std::max(btnW, r.removeBtn->sizeHint().width());
            }
            btnW = (btnW + 3) & ~3;
            if (refreshBtn_)
                refreshBtn_->setFixedWidth(btnW);
            if (addOutBtn_)
                addOutBtn_->setFixedWidth(btnW);
            for (const auto &r : extraOutRows_)
                r.removeBtn->setFixedWidth(btnW);

            int lblW = 0;
            if (inDevLbl_)
            {
                inDevLbl_->setMinimumWidth(0);
                lblW = std::max(lblW, inDevLbl_->sizeHint().width());
            }
            if (outDevLbl_)
            {
                outDevLbl_->setMinimumWidth(0);
                lblW = std::max(lblW, outDevLbl_->sizeHint().width());
            }
            for (const auto &r : extraOutRows_)
            {
                r.label->setMinimumWidth(0);
                lblW = std::max(lblW, r.label->sizeHint().width());
            }
            if (lblW > 0)
            {
                if (inDevLbl_)
                    inDevLbl_->setMinimumWidth(lblW);
                if (outDevLbl_)
                    outDevLbl_->setMinimumWidth(lblW);
                for (const auto &r : extraOutRows_)
                    r.label->setMinimumWidth(lblW);
            }
        }

        void updateOutputRowLabels()
        {
            const auto &s = S();
            if (extraOutRows_.empty())
            {
                outDevLbl_->setText(u8(s.labelOutputDev));
            }
            else
            {
                outDevLbl_->setText(u8(s.labelOutputDevN).arg(1));
                for (size_t i = 0; i < extraOutRows_.size(); ++i)
                {
                    extraOutRows_[i].label->setText(u8(s.labelOutputDevN).arg(static_cast<int>(i + 2)));
                    extraOutRows_[i].removeBtn->setText(u8(s.btnRemoveOutput));
                }
            }
            unifyRoutingControlWidths();
        }

        void populatePlaybackCombo(QComboBox *combo, int selectedDevIdx)
        {
            combo->blockSignals(true);
            combo->clear();
            combo->addItem(u8(S().sysDefault), -1);
            int sel = 0;
            for (const auto &d : lastPlaybackDevs_)
            {
                combo->addItem(QString("[%1] %2%3").arg(d.index).arg(QString::fromStdString(d.name)).arg(d.isDefault ? " *" : ""), d.index);
                if (d.index == selectedDevIdx)
                    sel = combo->count() - 1;
            }
            combo->setCurrentIndex(sel);
            combo->blockSignals(false);
        }

        void syncExtraOutputsToPrefs()
        {
            prefs_.extraPlaybackDeviceIndices.clear();
            for (const auto &r : extraOutRows_)
            {
                prefs_.extraPlaybackDeviceIndices.push_back(r.combo->currentData().toInt());
            }
            dawn::ConfigStore::savePreferences(prefs_);
        }

        void addExtraOutputRow(int initialDevIdx, bool saveAndApply)
        {
            auto *rowWidget = new QWidget(ioBox_);
            rowWidget->setAutoFillBackground(false);
            auto *h = new QHBoxLayout(rowWidget);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(6);

            auto *lbl = new QLabel(rowWidget);
            auto *combo = new QComboBox(rowWidget);
            combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            combo->setMinimumContentsLength(10);
            auto *removeBtn = new QPushButton(rowWidget);

            populatePlaybackCombo(combo, initialDevIdx);

            h->addWidget(lbl);
            h->addWidget(combo, 1);
            h->addWidget(removeBtn);
            extraOutLayout_->addWidget(rowWidget);

            extraOutRows_.push_back({rowWidget, lbl, combo, removeBtn});

            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int)
                    {
                        syncExtraOutputsToPrefs();
                        restartLiveIfRunning();
                    });
            connect(removeBtn, &QPushButton::clicked, this, [this, rowWidget]
                    { removeExtraOutputRow(rowWidget); });

            updateOutputRowLabels();
            if (saveAndApply)
            {
                syncExtraOutputsToPrefs();
                restartLiveIfRunning();
            }
        }

        void onAddExtraOutput()
        {
            // Pick the first playback device not already selected, falling back to System Default (-1)
            const auto used = collectAllPlaybackIndices();
            int nextIdx = -1;
            for (const auto &d : lastPlaybackDevs_)
            {
                if (std::find(used.begin(), used.end(), d.index) == used.end())
                {
                    nextIdx = d.index;
                    break;
                }
            }
            addExtraOutputRow(nextIdx, true);
        }

        void removeExtraOutputRow(QWidget *rowWidget)
        {
            auto it = std::find_if(extraOutRows_.begin(), extraOutRows_.end(),
                                   [rowWidget](const ExtraOutputRow &r)
                                   { return r.row == rowWidget; });
            if (it == extraOutRows_.end())
                return;
            extraOutLayout_->removeWidget(rowWidget);
            rowWidget->deleteLater();
            extraOutRows_.erase(it);
            updateOutputRowLabels();
            syncExtraOutputsToPrefs();
            restartLiveIfRunning();
        }

        std::vector<int> collectAllPlaybackIndices() const
        {
            std::vector<int> indices;
            indices.push_back(outCombo_->currentData().toInt());
            for (const auto &r : extraOutRows_)
            {
                indices.push_back(r.combo->currentData().toInt());
            }
            return indices;
        }

        void restartLiveIfRunning()
        {
            if (host_.isRunning())
            {
                toggleLive();
                toggleLive();
            }
        }

        void updateBypassVisualState()
        {
            const bool on = params_.bypass.load(std::memory_order_acquire);
            const bool zh = (lang_ == dawn::i18n::Lang::ZhCN);
            bypassBtn_->setText(u8(S().btnBypass));
            if (host_.isRunning())
            {
                const QString route = QString("%1 -> %2")
                                          .arg(QString::fromStdString(host_.activeCaptureName()))
                                          .arg(QString::fromStdString(host_.activePlaybackName()));
                statusLbl_->setText(on ? (QString::fromUtf8(zh ? "[旁路/原声直通] " : "[BYPASS / DRY] ") + route)
                                       : route);
            }
            else if (on)
            {
                statusLbl_->setText(QString::fromUtf8(
                    zh ? "旁路已开启（点击「启动处理」后将以原声直通输出）。"
                       : "Bypass armed (click Start Processing to pass raw dry audio through)."));
            }
            else
            {
                statusLbl_->setText(u8(S().statusReady));
            }
            updateTrayState();
        }

        void syncUiFromParams()
        {
            const bool b = params_.bypass.load(std::memory_order_acquire);
            if (bypassBtn_->isChecked() != b)
            {
                bypassBtn_->setChecked(b);
            }
            for (auto &fn : syncCallbacks_)
                fn();
        }

        void refreshDevices()
        {
            inCombo_->blockSignals(true);
            inCombo_->clear();

            const auto devs = dawn::enumerateAudioDevices();
            lastPlaybackDevs_ = devs.playback;

            inCombo_->addItem(u8(S().sysDefault), -1);
            int selIn = 0;
            for (const auto &d : devs.capture)
            {
                inCombo_->addItem(QString("[%1] %2%3").arg(d.index).arg(QString::fromStdString(d.name)).arg(d.isDefault ? " *" : ""), d.index);
                if (d.index == prefs_.captureDeviceIndex)
                    selIn = inCombo_->count() - 1;
            }
            inCombo_->setCurrentIndex(selIn);
            inCombo_->blockSignals(false);

            populatePlaybackCombo(outCombo_, prefs_.playbackDeviceIndex);
            for (size_t i = 0; i < extraOutRows_.size(); ++i)
            {
                const int targetIdx = (i < prefs_.extraPlaybackDeviceIndices.size())
                                          ? prefs_.extraPlaybackDeviceIndices[i]
                                          : extraOutRows_[i].combo->currentData().toInt();
                populatePlaybackCombo(extraOutRows_[i].combo, targetIdx);
            }
        }

        void toggleLive()
        {
            if (host_.isRunning())
            {
                host_.stop();
                startBtn_->setText(u8(S().btnStartLive));
                statusLbl_->setText(u8(S().statusStopped));
                updateTrayState();
                return;
            }
            const int inDev = inCombo_->currentData().toInt();
            const auto outDevs = collectAllPlaybackIndices();
            std::string err;
            if (host_.start(inDev, outDevs, 48000, 256, prefs_.lowLatency, params_, tel_, err))
            {
                startBtn_->setText(u8(S().btnStopLive));
                updateBypassVisualState();
            }
            else
            {
                statusLbl_->setText(QString("Error: %1").arg(QString::fromStdString(err)));
                updateTrayState();
            }
        }

        void updateMeters()
        {
            const float inDb = tel_.inputRmsDb.load(std::memory_order_relaxed);
            const float denDb = tel_.denoisedRmsDb.load(std::memory_order_relaxed);
            const float outL = tel_.outputPeakLDb.load(std::memory_order_relaxed);
            const float outR = tel_.outputPeakRDb.load(std::memory_order_relaxed);
            const float vadP = tel_.vadProb.load(std::memory_order_relaxed);
            const bool vadOpen = tel_.vadGateOpen.load(std::memory_order_relaxed);
            const float f0 = tel_.inputPitchHz.load(std::memory_order_relaxed);
            const float avgF0 = tel_.avgVoicePitchHz.load(std::memory_order_relaxed);
            const float cpu = tel_.cpuLoadPct.load(std::memory_order_relaxed);

            inBar_->setValue(dbToNorm(inDb));
            denBar_->setValue(dbToNorm(denDb), dbToNorm(params_.gateThresholdDb.load(std::memory_order_relaxed)));
            vadBar_->setValue(vadP, params_.vadThreshold.load(std::memory_order_relaxed), vadOpen);
            outLBar_->setValue(dbToNorm(outL));
            outRBar_->setValue(dbToNorm(outR));

            inValLbl_->setText(QString("%1 dB").arg(inDb, 0, 'f', 1));
            denValLbl_->setText(QString("%1 dB").arg(denDb, 0, 'f', 1));
            vadValLbl_->setText(QString("%1% (%2)").arg(vadP * 100.0f, 0, 'f', 0).arg(vadOpen ? u8(S().vadOpen) : u8(S().vadMute)));
            outValLbl_->setText(QString("%1 / %2 dB").arg(outL, 0, 'f', 1).arg(outR, 0, 'f', 1));
            pitchLbl_->setText(QString("F0: %1 Hz | Avg: %2 Hz (%3 st) | Latency: %4 ms | CPU: %5%")
                                   .arg(f0, 0, 'f', 1)
                                   .arg(avgF0, 0, 'f', 1)
                                   .arg(dawn::PitchMonitor::suggestedOffsetSemitones(avgF0), 0, 'f', 1)
                                   .arg(host_.isRunning() ? host_.currentLatencyMs(params_) : 0.0, 0, 'f', 1)
                                   .arg(cpu, 0, 'f', 1));
        }

        dawn::VoiceFXParams &params_;
        dawn::VoiceFXTelemetry &tel_;
        dawn::AppPreferences &prefs_;
        dawn::i18n::Lang lang_ = dawn::i18n::Lang::ZhCN;
        dawn::LiveAudioHost host_;
        dawn::platform::GlobalHotkeyManager globalHotkeys_;
        QIcon appIcon_;
        QIcon trayIconLive_;
        QIcon trayIconBypass_;
        int trayIconState_ = -1;
        bool reallyQuit_ = false;
        bool currentIsDark_ = false;
        QString defaultStyleName_;
        QPalette defaultSystemPalette_;

        // Topbar menus
        QMenu *fileMenu_ = nullptr;
        QAction *openDirAct_ = nullptr;
        QAction *quitAct_ = nullptr;

        QMenu *presetsMenu_ = nullptr;
        QActionGroup *presetSelectGroup_ = nullptr;

        QMenu *prefsMenu_ = nullptr;
        QMenu *langSubMenu_ = nullptr;
        QAction *langZhAct_ = nullptr;
        QAction *langEnAct_ = nullptr;
        QMenu *themeSubMenu_ = nullptr;
        QAction *themeSystemAct_ = nullptr;
        QAction *themeLightAct_ = nullptr;
        QAction *themeDarkAct_ = nullptr;
        QAction *minToTrayAct_ = nullptr;

        QMenu *helpMenu_ = nullptr;
        QAction *checkUpdatesAct_ = nullptr;
        QAction *aboutAct_ = nullptr;

        // System tray
        QSystemTrayIcon *trayIcon_ = nullptr;
        QMenu *trayMenu_ = nullptr;
        QAction *trayShowAct_ = nullptr;
        QActionGroup *trayPresetGroup_ = nullptr;
        QAction *trayPresetSepAfter_ = nullptr;
        std::vector<QAction *> trayPresetActions_;
        QAction *trayToggleLiveAct_ = nullptr;
        QAction *trayBypassAct_ = nullptr;
        QAction *trayMinToTrayAct_ = nullptr;
        QAction *trayRestartAct_ = nullptr;
        QAction *trayQuitAct_ = nullptr;

        // Main tabs
        QTabWidget *mainTabs_ = nullptr;

        // General tab
        struct ExtraOutputRow
        {
            QWidget *row = nullptr;
            QLabel *label = nullptr;
            QComboBox *combo = nullptr;
            QPushButton *removeBtn = nullptr;
        };

        QGroupBox *ioBox_ = nullptr;
        QLabel *inDevLbl_ = nullptr;
        QLabel *outDevLbl_ = nullptr;
        QComboBox *inCombo_ = nullptr;
        QComboBox *outCombo_ = nullptr;
        QPushButton *refreshBtn_ = nullptr;
        QPushButton *addOutBtn_ = nullptr;
        QVBoxLayout *extraOutLayout_ = nullptr;
        std::vector<ExtraOutputRow> extraOutRows_;
        std::vector<dawn::AudioDeviceInfo> lastPlaybackDevs_;
        QCheckBox *lowLatCheck_ = nullptr;
        QPushButton *startBtn_ = nullptr;
        QPushButton *bypassBtn_ = nullptr;
        QLabel *activePresetBadge_ = nullptr;

        QGroupBox *monBox_ = nullptr;
        QLabel *inMeterLbl_ = nullptr;
        QLabel *denMeterLbl_ = nullptr;
        QLabel *vadMeterLbl_ = nullptr;
        QLabel *outMeterLbl_ = nullptr;
        MeterBar *inBar_ = nullptr;
        MeterBar *denBar_ = nullptr;
        MeterBar *vadBar_ = nullptr;
        MeterBar *outLBar_ = nullptr;
        MeterBar *outRBar_ = nullptr;
        QLabel *inValLbl_ = nullptr;
        QLabel *denValLbl_ = nullptr;
        QLabel *vadValLbl_ = nullptr;
        QLabel *outValLbl_ = nullptr;
        QLabel *pitchLbl_ = nullptr;
        QPushButton *autoCalibBtn_ = nullptr;

        // Preset Config tab
        QGroupBox *presetBox_ = nullptr;
        QLabel *presetLbl_ = nullptr;
        QComboBox *presetCombo_ = nullptr;
        QPushButton *savePresetBtn_ = nullptr;
        QPushButton *saveAsPresetBtn_ = nullptr;
        QPushButton *delPresetBtn_ = nullptr;
        QPushButton *resetBtn_ = nullptr;

        QTabWidget *paramSubTabs_ = nullptr;
        QCheckBox *chkHpf_ = nullptr, *chkRnnoise_ = nullptr, *chkVad_ = nullptr, *chkGate_ = nullptr;
        QCheckBox *chkPitch1_ = nullptr, *chkPitch2_ = nullptr;
        QCheckBox *chkOtt_ = nullptr, *chkCrush_ = nullptr, *chkReverb_ = nullptr, *chkDelay_ = nullptr, *chkHaas_ = nullptr;
        QLabel *lblHpfCutoff_ = nullptr, *lblRnnoiseMix_ = nullptr, *lblVadThresh_ = nullptr, *lblVadGrace_ = nullptr, *lblVadLook_ = nullptr, *lblGateThresh_ = nullptr;
        QLabel *lblInGain_ = nullptr, *lblInPitch_ = nullptr, *lblInFormant_ = nullptr, *lblPitch1_ = nullptr, *lblPitch2_ = nullptr, *lblFormant2_ = nullptr, *lblMasterGain_ = nullptr;
        QLabel *lblOttDepth_ = nullptr, *lblOttOut_ = nullptr, *lblCrushSr_ = nullptr, *lblRevMix_ = nullptr, *lblRevDecay_ = nullptr, *lblDelayMs_ = nullptr, *lblDelayMix_ = nullptr, *lblHaasMs_ = nullptr;

        // Shortcuts tab
        QGroupBox *shortcutsBox_ = nullptr;
        QLabel *shortcutsHintLbl_ = nullptr;
        QPushButton *resetShortcutsBtn_ = nullptr;
        std::vector<ShortcutBinding> shortcutBindings_;

        QLabel *statusLbl_ = nullptr;
        std::function<void()> beforeRestart_;
        std::vector<std::function<void()>> syncCallbacks_;
    };

} // namespace dawn::gui
