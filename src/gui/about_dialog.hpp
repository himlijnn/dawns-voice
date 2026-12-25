// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QDialog>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtGlobal>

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

    class AboutDialog final : public QDialog
    {
    public:
        AboutDialog(dawn::i18n::Lang lang, bool isDark, QWidget *parent = nullptr)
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

            auto *iconLbl = new QLabel(this);
            const QPixmap pm = loadIconPixmap(64);
            if (!pm.isNull())
            {
                iconLbl->setPixmap(pm.scaled(96, 96, Qt::KeepAspectRatio, Qt::FastTransformation));
            }
            iconLbl->setFixedSize(96, 96);
            iconLbl->setAlignment(Qt::AlignCenter);
            header->addWidget(iconLbl, 0, Qt::AlignVCenter);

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
            auto *grid = new QGridLayout(licBox);
            grid->setContentsMargins(12, 10, 12, 10);
            grid->setHorizontalSpacing(16);
            grid->setVerticalSpacing(8);
            grid->setColumnStretch(0, 1);
            grid->setColumnStretch(1, 0);

            struct LibraryEntry
            {
                QString name;
                QString license;
                QString githubUrl;
            };

            const QString qtName = QStringLiteral("Qt").arg(QString::fromLatin1(qVersion()));
            const LibraryEntry entries[] = {
                {qtName,
                 QStringLiteral("LGPL-3.0"),
                 QStringLiteral("https://github.com/qt/qtbase")},

                {QStringLiteral("miniaudio"),
                 QStringLiteral("MIT-0"),
                 QStringLiteral("https://github.com/mackron/miniaudio")},
                {QStringLiteral("RNNoise"),
                 QStringLiteral("BSD-3-Clause"),
                 QStringLiteral("https://github.com/xiph/rnnoise")},
                {QStringLiteral("Signalsmith Linear"),
                 QStringLiteral("MIT"),
                 QStringLiteral("https://github.com/Signalsmith-Audio/linear")},
                {QStringLiteral("Signalsmith Stretch"),
                 QStringLiteral("MIT"),
                 QStringLiteral("https://github.com/Signalsmith-Audio/signalsmith-stretch")},

            };

            const QString linkHex = palette().color(QPalette::Link).name();
            int row = 0;
            for (const auto &e : entries)
            {
                auto *itemCol = new QVBoxLayout();
                itemCol->setContentsMargins(0, 0, 0, 0);
                itemCol->setSpacing(1);

                auto *libLbl = new QLabel(e.name, licBox);
                itemCol->addWidget(libLbl);

                if (!e.githubUrl.isEmpty())
                {
                    auto *urlLbl = new QLabel(
                        QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none;\">%1</a>")
                            .arg(e.githubUrl, linkHex),
                        licBox);
                    urlLbl->setOpenExternalLinks(true);
                    urlLbl->setTextInteractionFlags(Qt::TextBrowserInteraction);
                    itemCol->addWidget(urlLbl);
                }

                auto *licLbl = new QLabel(e.license, licBox);
                licLbl->setAlignment(Qt::AlignRight | Qt::AlignTop);
                applyMutedColor(licLbl);

                grid->addLayout(itemCol, row, 0);
                grid->addWidget(licLbl, row, 1, Qt::AlignRight | Qt::AlignTop);
                ++row;
            }

            root->addWidget(licBox);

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

            setMinimumWidth(460);
            adjustSize();
            setFixedSize(sizeHint());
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
    };

} // namespace dawn::gui
