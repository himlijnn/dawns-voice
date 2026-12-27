// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QColor>
#include <QFrame>
#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QProxyStyle>
#include <QRectF>
#include <QStyle>
#include <QStyleHints>
#include <QStyleOption>
#include <QStyleOptionButton>
#include <QStyleOptionComboBox>
#include <QStyleOptionFrame>
#include <QStyleOptionSlider>
#include <QStyleOptionSpinBox>
#include <QWidget>

#include <cmath>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dawn::gui
{

    inline bool detectSystemIsDark()
    {
#ifdef _WIN32
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                          L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                          0, KEY_READ, &hKey) == ERROR_SUCCESS)
        {
            DWORD val = 1;
            DWORD sz = sizeof(val);
            const LONG rc = RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr,
                                             reinterpret_cast<LPBYTE>(&val), &sz);
            RegCloseKey(hKey);
            if (rc == ERROR_SUCCESS)
                return (val == 0);
        }
#endif
        if (const auto *hints = QGuiApplication::styleHints())
        {
            return hints->colorScheme() == Qt::ColorScheme::Dark;
        }
        return false;
    }

    inline void applyNativeWindowDarkTitleBar(QWidget *w, bool dark)
    {
#ifdef _WIN32
        if (!w)
            return;
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
        {
            using DwmSetAttrFn = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
            if (auto fn = reinterpret_cast<DwmSetAttrFn>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmSetWindowAttribute"))))
            {
                const HWND hwnd = reinterpret_cast<HWND>(w->winId());
                const BOOL useDark = dark ? TRUE : FALSE;
                // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win11 & Win10 2004+), fallback 19
                if (FAILED(fn(hwnd, 20, &useDark, sizeof(useDark))))
                {
                    fn(hwnd, 19, &useDark, sizeof(useDark));
                }
            }
            FreeLibrary(dwm);
        }
#else
        (void)w;
        (void)dark;
#endif
    }

    inline QPalette makeModernDarkPalette()
    {
        QPalette pal;
        pal.setColor(QPalette::Window, QColor(32, 32, 32));
        pal.setColor(QPalette::WindowText, QColor(242, 242, 242));
        pal.setColor(QPalette::Base, QColor(43, 43, 43));
        pal.setColor(QPalette::AlternateBase, QColor(38, 38, 38));
        pal.setColor(QPalette::ToolTipBase, QColor(48, 48, 48));
        pal.setColor(QPalette::ToolTipText, QColor(242, 242, 242));
        pal.setColor(QPalette::Text, QColor(242, 242, 242));
        pal.setColor(QPalette::Button, QColor(50, 50, 50));
        pal.setColor(QPalette::ButtonText, QColor(242, 242, 242));
        pal.setColor(QPalette::BrightText, QColor(255, 100, 100));
        pal.setColor(QPalette::Link, QColor(96, 180, 255));
        pal.setColor(QPalette::Highlight, QColor(0, 120, 212));
        pal.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
        pal.setColor(QPalette::Mid, QColor(74, 74, 74));
        pal.setColor(QPalette::Dark, QColor(24, 24, 24));
        pal.setColor(QPalette::Shadow, QColor(16, 16, 16));
        pal.setColor(QPalette::Disabled, QPalette::Text, QColor(135, 135, 135));
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(135, 135, 135));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(135, 135, 135));
        return pal;
    }

    inline QPalette makeModernLightPalette()
    {
        QPalette pal;
        pal.setColor(QPalette::Window, QColor(243, 243, 243));
        pal.setColor(QPalette::WindowText, QColor(24, 24, 24));
        pal.setColor(QPalette::Base, QColor(255, 255, 255));
        pal.setColor(QPalette::AlternateBase, QColor(248, 248, 248));
        pal.setColor(QPalette::ToolTipBase, QColor(255, 255, 255));
        pal.setColor(QPalette::ToolTipText, QColor(24, 24, 24));
        pal.setColor(QPalette::Text, QColor(24, 24, 24));
        pal.setColor(QPalette::Button, QColor(248, 248, 248));
        pal.setColor(QPalette::ButtonText, QColor(24, 24, 24));
        pal.setColor(QPalette::BrightText, QColor(200, 40, 40));
        pal.setColor(QPalette::Link, QColor(0, 103, 192));
        pal.setColor(QPalette::Highlight, QColor(0, 103, 192));
        pal.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
        pal.setColor(QPalette::Mid, QColor(208, 208, 208));
        pal.setColor(QPalette::Dark, QColor(175, 175, 175));
        pal.setColor(QPalette::Shadow, QColor(140, 140, 140));
        pal.setColor(QPalette::Disabled, QPalette::Text, QColor(150, 150, 150));
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(150, 150, 150));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(150, 150, 150));
        return pal;
    }

    // Native style wrapper that preserves Windows smooth hover/check fade animations while fixing:
    //   1. 1-pixel jitter during QWindowsVistaTransition at fractional HiDPI (125%/150%/175%)
    //      across all 7 animated QWindowsVistaStyle elements (CheckBox, RadioButton, LineEdit,
    //      PushButton, ComboBox, SpinBox, ScrollBar) by snapping transition rects to exact
    //      physical-pixel multiples for the active DPR.
    //   2. Missing 1px border on QComboBox dropdown popups.
    class PolishedProxyStyle final : public QProxyStyle
    {
    public:
        explicit PolishedProxyStyle(QStyle *base) : QProxyStyle(base) {}

        int styleHint(StyleHint hint, const QStyleOption *option = nullptr,
                      const QWidget *widget = nullptr, QStyleHintReturn *returnData = nullptr) const override
        {
            if (hint == SH_ComboBox_PopupFrameStyle)
            {
                return QFrame::StyledPanel | QFrame::Plain;
            }
            return QProxyStyle::styleHint(hint, option, widget, returnData);
        }

        void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                           QPainter *painter, const QWidget *widget = nullptr) const override
        {
            if (element == PE_Frame && widget && widget->inherits("QComboBoxPrivateContainer"))
            {
                QProxyStyle::drawPrimitive(element, option, painter, widget);
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, false);
                const bool dark = option->palette.color(QPalette::Window).lightness() < 128;
                painter->setPen(QPen(dark ? QColor(85, 85, 85) : QColor(130, 135, 144), 0));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5));
                painter->restore();
                return;
            }

            if (option && painter)
            {
                const int step = dprSnapStep(painter);
                if (step > 1)
                {
                    if (element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton)
                    {
                        const QRect snapped = snapRect(option->rect, step, true);
                        if (snapped != option->rect)
                        {
                            if (const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(option))
                            {
                                QStyleOptionButton copy = *btn;
                                copy.rect = snapped;
                                QProxyStyle::drawPrimitive(element, &copy, painter, widget);
                                return;
                            }
                            QStyleOption copy = *option;
                            copy.rect = snapped;
                            QProxyStyle::drawPrimitive(element, &copy, painter, widget);
                            return;
                        }
                    }
                    else if (element == PE_FrameLineEdit)
                    {
                        const QRect snapped = snapRect(option->rect, step, false);
                        if (snapped != option->rect)
                        {
                            if (const auto *frm = qstyleoption_cast<const QStyleOptionFrame *>(option))
                            {
                                QStyleOptionFrame copy = *frm;
                                copy.rect = snapped;
                                QProxyStyle::drawPrimitive(element, &copy, painter, widget);
                                return;
                            }
                            QStyleOption copy = *option;
                            copy.rect = snapped;
                            QProxyStyle::drawPrimitive(element, &copy, painter, widget);
                            return;
                        }
                    }
                }
            }

            QProxyStyle::drawPrimitive(element, option, painter, widget);
        }

        void drawControl(ControlElement element, const QStyleOption *option,
                         QPainter *painter, const QWidget *widget = nullptr) const override
        {
            if (option && painter && element == CE_PushButtonBevel)
            {
                const int step = dprSnapStep(painter);
                if (step > 1)
                {
                    if (const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(option))
                    {
                        const QRect snapped = snapRect(btn->rect, step, false);
                        if (snapped != btn->rect)
                        {
                            QStyleOptionButton copy = *btn;
                            copy.rect = snapped;
                            QProxyStyle::drawControl(element, &copy, painter, widget);
                            return;
                        }
                    }
                }
            }
            QProxyStyle::drawControl(element, option, painter, widget);
        }

        void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                QPainter *painter, const QWidget *widget = nullptr) const override
        {
            if (option && painter)
            {
                const int step = dprSnapStep(painter);
                if (step > 1)
                {
                    if (control == CC_ComboBox)
                    {
                        if (const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(option))
                        {
                            const QRect snapped = snapRect(cb->rect, step, false);
                            if (snapped != cb->rect)
                            {
                                QStyleOptionComboBox copy = *cb;
                                copy.rect = snapped;
                                QProxyStyle::drawComplexControl(control, &copy, painter, widget);
                                return;
                            }
                        }
                    }
                    else if (control == CC_SpinBox)
                    {
                        if (const auto *sb = qstyleoption_cast<const QStyleOptionSpinBox *>(option))
                        {
                            const QRect snapped = snapRect(sb->rect, step, false);
                            if (snapped != sb->rect)
                            {
                                QStyleOptionSpinBox copy = *sb;
                                copy.rect = snapped;
                                QProxyStyle::drawComplexControl(control, &copy, painter, widget);
                                return;
                            }
                        }
                    }
                    else if (control == CC_ScrollBar)
                    {
                        if (const auto *sl = qstyleoption_cast<const QStyleOptionSlider *>(option))
                        {
                            const QRect snapped = snapRect(sl->rect, step, false);
                            if (snapped != sl->rect)
                            {
                                QStyleOptionSlider copy = *sl;
                                copy.rect = snapped;
                                QProxyStyle::drawComplexControl(control, &copy, painter, widget);
                                return;
                            }
                        }
                    }
                }
            }
            QProxyStyle::drawComplexControl(control, option, painter, widget);
        }

    private:
        // Smallest logical pixel multiple that produces exact integer physical pixels at `dpr`:
        //   100% / 200% -> 1 (no adjustment needed)
        //   150% / 250% -> 2
        //   125% / 175% -> 4
        static int dprSnapStep(const QPainter *painter) noexcept
        {
            if (!painter || !painter->device())
                return 1;
            const qreal dpr = painter->device()->devicePixelRatioF();
            if (std::abs(dpr - std::round(dpr)) < 1e-3)
                return 1;
            if (std::abs(dpr * 2.0 - std::round(dpr * 2.0)) < 1e-3)
                return 2;
            if (std::abs(dpr * 4.0 - std::round(dpr * 4.0)) < 1e-3)
                return 4;
            return 4;
        }

        static QRect snapRect(const QRect &r, int step, bool alwaysSnapHeight) noexcept
        {
            int remW = (r.width() > step * 2) ? (r.width() % step) : 0;
            int remH = (r.height() > step * 2) ? (r.height() % step) : 0;
            // For tall controls (buttons/combos/spinboxes), avoid shrinking height by 3px (e.g. 23->20);
            // at 125% DPI rem==3 already rounds identically to ceil, while rem==1/2 causes 1px jitter.
            if (!alwaysSnapHeight && remH > 2)
                remH = 0;
            if (remW == 0 && remH == 0)
                return r;
            return r.adjusted(remW / 2, remH / 2, -(remW - remW / 2), -(remH - remH / 2));
        }
    };

} // namespace dawn::gui
