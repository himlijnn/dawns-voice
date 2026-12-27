// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QColor>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QLinearGradient>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>

namespace dawn::gui
{

    // Format shortcut text with clean spaces around '+' (e.g. "Alt + ,", "Ctrl + Shift + B").
    inline QString formatSpacedShortcut(const QKeySequence &seq)
    {
        if (seq.isEmpty())
            return QString();
        QString s = seq.toString(QKeySequence::NativeText);
        if (s.isEmpty() || s == QStringLiteral("+"))
            return s;
        const bool endsWithPlusKey = s.endsWith(QStringLiteral("++"));
        if (endsWithPlusKey)
        {
            s.chop(2);
            s.replace(QStringLiteral("+"), QStringLiteral(" + "));
            return s + QStringLiteral(" + +");
        }
        s.replace(QStringLiteral("+"), QStringLiteral(" + "));
        return s;
    }

    // Shortcut capture box: bare Esc clears the binding; Backspace and Delete remain bindable.
    class HotkeyEdit final : public QKeySequenceEdit
    {
    public:
        explicit HotkeyEdit(const QKeySequence &seq, QWidget *parent = nullptr)
            : QKeySequenceEdit(seq, parent)
        {
            setMaximumSequenceLength(1);
            if (auto *le = findChild<QLineEdit *>())
            {
                le->installEventFilter(this);
            }
            applyFormattedText();
            connect(this, &QKeySequenceEdit::keySequenceChanged, this, [this](const QKeySequence &)
                    { applyFormattedText(); });
            connect(this, &QKeySequenceEdit::editingFinished, this, [this]
                    {
            applyFormattedText();
            if (auto* le = findChild<QLineEdit*>()) le->clearFocus();
            clearFocus(); });
        }

        std::function<void()> onFocusIn;
        std::function<void()> onFocusOut;

        void setPlaceholder(const QString &text)
        {
            placeholder_ = text;
            applyPlaceholder();
        }

        void refreshDisplay()
        {
            applyFormattedText();
            applyPlaceholder();
        }

    protected:
        void applyFormattedText()
        {
            if (auto *le = findChild<QLineEdit *>())
            {
                const QString formatted = formatSpacedShortcut(keySequence());
                if (le->text() != formatted)
                    le->setText(formatted);
            }
        }

        void applyPlaceholder()
        {
            if (auto *le = findChild<QLineEdit *>())
            {
                if (!placeholder_.isEmpty())
                    le->setPlaceholderText(placeholder_);
            }
        }

        bool handleSpecialKey(QKeyEvent *event)
        {
            const auto mods = event->modifiers() &
                              (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
            if (mods == Qt::NoModifier && event->key() == Qt::Key_Escape)
            {
                clear();
                applyPlaceholder();
                if (auto *le = findChild<QLineEdit *>())
                    le->clearFocus();
                clearFocus();
                event->accept();
                return true;
            }
            // Qt's QKeySequenceEdit treats Backspace on selected text as "clear" instead of binding it;
            // capture Backspace directly so bare or modified Backspace can always be bound.
            if (event->key() == Qt::Key_Backspace)
            {
                setKeySequence(QKeySequence(QKeyCombination(mods, Qt::Key_Backspace)));
                if (auto *le = findChild<QLineEdit *>())
                    le->clearFocus();
                clearFocus();
                event->accept();
                return true;
            }
            return false;
        }

        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (event->type() == QEvent::KeyPress)
            {
                if (handleSpecialKey(static_cast<QKeyEvent *>(event)))
                    return true;
            }
            else if (event->type() == QEvent::FocusIn)
            {
                if (onFocusIn)
                    onFocusIn();
            }
            else if (event->type() == QEvent::FocusOut)
            {
                applyPlaceholder();
                if (onFocusOut)
                    onFocusOut();
            }
            return QKeySequenceEdit::eventFilter(watched, event);
        }

        void focusInEvent(QFocusEvent *event) override
        {
            if (onFocusIn)
                onFocusIn();
            QKeySequenceEdit::focusInEvent(event);
        }

        void focusOutEvent(QFocusEvent *event) override
        {
            QKeySequenceEdit::focusOutEvent(event);
            applyPlaceholder();
            if (onFocusOut)
                onFocusOut();
        }

        void keyPressEvent(QKeyEvent *event) override
        {
            if (handleSpecialKey(event))
                return;
            QKeySequenceEdit::keyPressEvent(event);
        }

    private:
        QString placeholder_;
    };

    // Green -> Yellow -> Red gradient audio level / VAD meter (pure QPainter, LGPLv3-friendly).
    class MeterBar final : public QWidget
    {
    public:
        explicit MeterBar(QWidget *parent = nullptr) : QWidget(parent)
        {
            setMinimumHeight(14);
            setMaximumHeight(16);
        }

        void setValue(float norm01, float marker = -1.0f, bool active = true)
        {
            norm_ = std::clamp(norm01, 0.0f, 1.0f);
            if (norm_ >= peakHold_)
            {
                peakHold_ = norm_;
            }
            else
            {
                peakHold_ = std::max(norm_, peakHold_ - 0.015f);
            }
            marker_ = marker;
            active_ = active;
            update();
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter p(this);
            const QRect r = rect().adjusted(0, 1, -1, -2);
            p.fillRect(r, palette().color(QPalette::Base));
            p.setPen(palette().color(QPalette::Mid));
            p.drawRect(r);

            const QRect inner = r.adjusted(1, 1, 0, 0);
            const int fillW = static_cast<int>(std::round(inner.width() * norm_));

            if (fillW > 0)
            {
                if (active_)
                {
                    QLinearGradient grad(inner.left(), 0, inner.right(), 0);
                    grad.setColorAt(0.00, QColor(34, 197, 94));  // Green  (-60 dB)
                    grad.setColorAt(0.60, QColor(132, 204, 22)); // Lime   (-24 dB)
                    grad.setColorAt(0.76, QColor(234, 179, 8));  // Yellow (-14 dB)
                    grad.setColorAt(0.89, QColor(249, 115, 22)); // Orange ( -7 dB)
                    grad.setColorAt(1.00, QColor(239, 68, 68));  // Red    (  0 dB)
                    p.fillRect(QRect(inner.left(), inner.top(), fillW, inner.height()), grad);
                }
                else
                {
                    p.fillRect(QRect(inner.left(), inner.top(), fillW, inner.height()),
                               palette().color(QPalette::Mid));
                }
            }

            if (active_ && peakHold_ > 0.02f)
            {
                const int px = inner.left() + static_cast<int>(std::round((inner.width() - 1) * peakHold_));
                const QColor peakCol = (peakHold_ > 0.88f)   ? QColor(239, 68, 68)
                                       : (peakHold_ > 0.72f) ? QColor(234, 179, 8)
                                                             : QColor(22, 163, 74);
                p.setPen(QPen(peakCol, 2));
                p.drawLine(px, inner.top(), px, inner.bottom());
            }

            if (marker_ >= 0.0f && marker_ <= 1.0f)
            {
                const int mx = inner.left() + static_cast<int>(std::round((inner.width() - 1) * marker_));
                p.setPen(QPen(palette().color(QPalette::WindowText), 2));
                p.drawLine(mx, r.top(), mx, r.bottom());
            }
        }

    private:
        float norm_ = 0.0f;
        float peakHold_ = 0.0f;
        float marker_ = -1.0f;
        bool active_ = true;
    };

} // namespace dawn::gui
