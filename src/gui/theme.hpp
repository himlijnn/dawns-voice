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
#include <QWidget>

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

    // Native style wrapper that preserves Windows smooth hover fade animations while fixing:
    //   1. 1-pixel horizontal jitter during QWindowsVistaTransition at fractional HiDPI (125%/150%/175%)
    //      by snapping animated button/combo widths to a multiple of 4 logical px (exact integer
    //      physical px across 100%/125%/150%/175%/200% DPI!).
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

            QProxyStyle::drawPrimitive(element, option, painter, widget);
        }

        void drawControl(ControlElement element, const QStyleOption *option,
                         QPainter *painter, const QWidget *widget = nullptr) const override
        {
            // Snap button bevel width to a multiple of 4 logical px so QWindowsVistaTransition's
            // ceil(w * dpr) buffer matches GDI's DrawThemeBackground rect to 0 physical px at all DPIs!
            if (option && element == CE_PushButtonBevel)
            {
                if (const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(option))
                {
                    const int rem = btn->rect.width() & 3;
                    if (rem != 0 && btn->rect.width() > 8)
                    {
                        QStyleOptionButton copy = *btn;
                        copy.rect.adjust(rem / 2, 0, -(rem - rem / 2), 0);
                        QProxyStyle::drawControl(element, &copy, painter, widget);
                        return;
                    }
                }
            }
            QProxyStyle::drawControl(element, option, painter, widget);
        }

        void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                QPainter *painter, const QWidget *widget = nullptr) const override
        {
            // Apply the exact same 4-logical-px width alignment to QComboBox so smooth Windows hover
            // fade transitions never jitter by 1 physical px at 125%/150%/175% DPI!
            if (option && control == CC_ComboBox)
            {
                if (const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(option))
                {
                    const int rem = cb->rect.width() & 3;
                    if (rem != 0 && cb->rect.width() > 16)
                    {
                        QStyleOptionComboBox copy = *cb;
                        copy.rect.setWidth(cb->rect.width() - rem);
                        QProxyStyle::drawComplexControl(control, &copy, painter, widget);
                        return;
                    }
                }
            }
            QProxyStyle::drawComplexControl(control, option, painter, widget);
        }
    };

} // namespace dawn::gui
