// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QDialog>
#include <QFile>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>

#include <functional>
#include <vector>

#include "core/audio_host.hpp"
#include "core/i18n.hpp"
#include "gui/icon_loader.hpp"
#include "gui/theme.hpp"

#ifndef DAWN_APP_VERSION
#define DAWN_APP_VERSION "1.0.0"
#endif

namespace dawn::gui
{

    inline const char *buildPlatformArch() noexcept
    {
#if defined(_WIN32)
#if defined(_M_ARM64) || defined(__aarch64__)
        return "Windows ARM64";
#elif defined(_M_X64) || defined(__x86_64__)
        return "Windows x64";
#else
        return "Windows x86";
#endif
#elif defined(__APPLE__)
#if defined(__aarch64__)
        return "macOS ARM64";
#else
        return "macOS x64";
#endif
#else
#if defined(__aarch64__)
        return "Linux ARM64";
#elif defined(__x86_64__)
        return "Linux x64";
#else
        return "Linux";
#endif
#endif
    }

    class ClickableEggIcon final : public QWidget
    {
    public:
        explicit ClickableEggIcon(const QPixmap &normalPm,
                                  const QPixmap &altPm,
                                  std::function<void()> onClick,
                                  QWidget *parent = nullptr)
            : QWidget(parent),
              normalPixmap_(prepareSupersampled(normalPm)),
              altPixmap_(prepareSupersampled(altPm)),
              onClick_(std::move(onClick))
        {
            setFixedSize(96, 96);
            setCursor(Qt::PointingHandCursor);
        }

        void setAltActive(bool active)
        {
            if (altActive_ != active)
            {
                altActive_ = active;
                update();
            }
        }

    protected:
        void mousePressEvent(QMouseEvent *event) override
        {
            if (event->button() == Qt::LeftButton)
            {
                if (onClick_)
                    onClick_();
                event->accept();
                return;
            }
            QWidget::mousePressEvent(event);
        }

        void paintEvent(QPaintEvent *) override
        {
            const QPixmap &pm = (altActive_ && !altPixmap_.isNull()) ? altPixmap_ : normalPixmap_;
            if (pm.isNull())
                return;
            QPainter p(this);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawPixmap(rect(), pm);
        }

    private:
        // Upscale pixel art by an integer factor first, then downscale smoothly to avoid 1.5x mixel aliasing
        static QPixmap prepareSupersampled(const QPixmap &src)
        {
            if (src.isNull())
                return src;
            if (src.width() < 256)
                return src.scaled(256, 256, Qt::KeepAspectRatio, Qt::FastTransformation);
            return src;
        }

        QPixmap normalPixmap_;
        QPixmap altPixmap_;
        std::function<void()> onClick_;
        bool altActive_ = false;
    };

    class AboutDialog final : public QDialog
    {
    public:
        AboutDialog(dawn::i18n::Lang lang, bool isDark,
                    const std::vector<int> &playbackDevIndices,
                    QWidget *parent = nullptr)
            : QDialog(parent), isDark_(isDark)
        {
            const auto &s = dawn::i18n::tr(lang);
            setWindowTitle(QString::fromUtf8(s.aboutTitle));
            setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
            setModal(true);

            auto *root = new QVBoxLayout(this);
            root->setContentsMargins(16, 16, 16, 14);
            root->setSpacing(12);

            // 1. Header: 96x96 pixel-art icon + 4-line info block aligned on true text baseline
            auto *header = new QHBoxLayout();
            header->setSpacing(14);

            // Pre-warm audio devices for zero-latency easter egg playback
            {
                QFile f(QStringLiteral(":/lock.ogg"));
                if (f.open(QIODevice::ReadOnly))
                {
                    const QByteArray bytes = f.readAll();
                    if (!bytes.isEmpty())
                        eggPlayer_.prepare(bytes.constData(), static_cast<size_t>(bytes.size()), playbackDevIndices);
                }
            }

            eggPollTimer_ = new QTimer(this);
            eggPollTimer_->setInterval(16);
            connect(eggPollTimer_, &QTimer::timeout, this, [this]
                    {
                        const bool playing = eggPlayer_.isPlaying();
                        if (iconWidget_)
                            iconWidget_->setAltActive(playing);
                        if (!playing)
                            eggPollTimer_->stop(); });

            const QPixmap pm = loadIconPixmap(256);
            const QPixmap altPm(QStringLiteral(":/icon_alt.png"));
            iconWidget_ = new ClickableEggIcon(pm, altPm, [this]
                                               {
                                                   eggPlayer_.trigger();
                                                   if (iconWidget_)
                                                       iconWidget_->setAltActive(true);
                                                   eggPollTimer_->start(); }, this);
            header->addWidget(iconWidget_, 0, Qt::AlignVCenter);

            auto *titleCol = new QVBoxLayout();
            titleCol->setContentsMargins(0, 0, 0, 0);
            titleCol->setSpacing(3);
            titleCol->setAlignment(Qt::AlignVCenter);

            const QString mutedHex = palette().color(QPalette::Disabled, QPalette::WindowText).name();
            const int basePt = font().pointSize() > 0 ? font().pointSize() : 9;
            auto *titleLbl = new QLabel(
                QStringLiteral("<span style=\"font-size:%1pt; font-weight:700;\">%2</span>"
                               "&nbsp;&nbsp;<span style=\"font-size:%3pt; color:%4;\">by lijnn</span>")
                    .arg(basePt + 4)
                    .arg(QString::fromUtf8(s.appTitle))
                    .arg(basePt)
                    .arg(mutedHex),
                this);
            titleCol->addWidget(titleLbl);

            auto *subLbl = new QLabel(QString::fromUtf8(s.aboutSubtitle), this);
            subLbl->setWordWrap(true);
            titleCol->addWidget(subLbl);
            titleCol->addSpacing(8);

            auto *verLbl = new QLabel(
                QStringLiteral("Version %1 %2")
                    .arg(QStringLiteral(DAWN_APP_VERSION), QString::fromLatin1(buildPlatformArch())),
                this);
            applyMutedColor(verLbl);
            titleCol->addWidget(verLbl);

            auto *mplLbl = new QLabel(QStringLiteral("Mozilla Public License 2.0"), this);
            applyMutedColor(mplLbl);
            titleCol->addWidget(mplLbl);

            header->addLayout(titleCol, 1);
            root->addLayout(header);

            // 2. Open Source Licenses
            auto *licBox = new QGroupBox(QString::fromUtf8(s.aboutLicensesGroup), this);
            auto *licBoxLayout = new QVBoxLayout(licBox);
            licBoxLayout->setContentsMargins(6, 6, 6, 6);

            auto *licContent = new QWidget();
            licContent->setBackgroundRole(QPalette::Window);
            licContent->setAutoFillBackground(false);
            auto *listLayout = new QVBoxLayout(licContent);
            listLayout->setContentsMargins(6, 4, 12, 4);
            listLayout->setSpacing(8);

            struct LibraryEntry
            {
                QString name;
                QString license;
                QString githubUrl;
            };

            const LibraryEntry entries[] = {
                {QStringLiteral("Qt"),
                 QStringLiteral("LGPL-3.0"),
                 QStringLiteral("https://github.com/qt/qtbase")},
                {QStringLiteral("Free Lossless Audio Codec"),
                 QStringLiteral("BSD-3-Clause"),
                 QStringLiteral("https://github.com/xiph/flac")},
                {QStringLiteral("miniaudio"),
                 QStringLiteral("MIT-0"),
                 QStringLiteral("https://github.com/mackron/miniaudio")},
                {QStringLiteral("Ogg"),
                 QStringLiteral("BSD-3-Clause"),
                 QStringLiteral("https://github.com/xiph/ogg")},
                {QStringLiteral("RNNoise"),
                 QStringLiteral("BSD-3-Clause"),
                 QStringLiteral("https://github.com/xiph/rnnoise")},
                {QStringLiteral("Shine"),
                 QStringLiteral("LGPL-2.0"),
                 QStringLiteral("https://github.com/toots/shine")},
                {QStringLiteral("Signalsmith Linear"),
                 QStringLiteral("MIT"),
                 QStringLiteral("https://github.com/Signalsmith-Audio/linear")},
                {QStringLiteral("Signalsmith Stretch"),
                 QStringLiteral("MIT"),
                 QStringLiteral("https://github.com/Signalsmith-Audio/signalsmith-stretch")},
                {QStringLiteral("stb"),
                 QStringLiteral("MIT"),
                 QStringLiteral("https://github.com/nothings/stb")},
                {QStringLiteral("Vorbis"),
                 QStringLiteral("BSD-3-Clause"),
                 QStringLiteral("https://github.com/xiph/vorbis")},
            };

            const QString linkHex = palette().color(QPalette::Link).name();
            for (const auto &e : entries)
            {
                auto *itemCol = new QVBoxLayout();
                itemCol->setContentsMargins(0, 0, 0, 0);
                itemCol->setSpacing(1);

                auto *topRow = new QHBoxLayout();
                topRow->setContentsMargins(0, 0, 0, 0);
                topRow->setSpacing(8);
                auto *libLbl = new QLabel(e.name, licContent);
                auto *licLbl = new QLabel(e.license, licContent);
                licLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                applyMutedColor(licLbl);
                topRow->addWidget(libLbl);
                topRow->addStretch();
                topRow->addWidget(licLbl);
                itemCol->addLayout(topRow);

                if (!e.githubUrl.isEmpty())
                {
                    auto *urlLbl = new QLabel(
                        QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none;\">%1</a>")
                            .arg(e.githubUrl, linkHex),
                        licContent);
                    urlLbl->setOpenExternalLinks(true);
                    urlLbl->setTextInteractionFlags(Qt::TextBrowserInteraction);
                    urlLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
                    itemCol->addWidget(urlLbl);
                }

                listLayout->addLayout(itemCol);
            }
            listLayout->addStretch();

            auto *licScroll = new QScrollArea(licBox);
            licScroll->setWidget(licContent);
            licScroll->setWidgetResizable(true);
            licScroll->setFrameShape(QFrame::NoFrame);
            licScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            licScroll->setBackgroundRole(QPalette::Window);
            licScroll->setAutoFillBackground(false);
            licScroll->viewport()->setBackgroundRole(QPalette::Window);
            licScroll->viewport()->setAutoFillBackground(false);
            licBoxLayout->addWidget(licScroll);

            root->addWidget(licBox, 1);

            // 3. Icon credit line below Open Source Licenses
            auto *iconCreditLbl = new QLabel(QString::fromUtf8(s.aboutIconCredit), this);
            iconCreditLbl->setWordWrap(true);
            applyMutedColor(iconCreditLbl);
            root->addWidget(iconCreditLbl);

            // 4. Footer
            auto *footer = new QHBoxLayout();
            auto *buildLbl = new QLabel(
                QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion())), this);
            applyMutedColor(buildLbl);

            auto *okBtn = new QPushButton(QString::fromUtf8(s.btnOk), this);
            okBtn->setDefault(true);
            okBtn->setMinimumWidth(84);
            connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);

            footer->addWidget(buildLbl);
            footer->addStretch();
            footer->addWidget(okBtn);
            root->addLayout(footer);

            setFixedSize(560, 560);
        }

    protected:
        void showEvent(QShowEvent *event) override
        {
            QDialog::showEvent(event);
            applyNativeWindowDarkTitleBar(this, isDark_);
        }

    private:
        static void applyMutedColor(QLabel *lbl)
        {
            QPalette pal = lbl->palette();
            pal.setColor(QPalette::WindowText, pal.color(QPalette::Disabled, QPalette::WindowText));
            lbl->setPalette(pal);
        }

        bool isDark_ = false;
        dawn::OneShotAudioPlayer eggPlayer_;
        ClickableEggIcon *iconWidget_ = nullptr;
        QTimer *eggPollTimer_ = nullptr;
    };

} // namespace dawn::gui
