// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QKeyCombination>
#include <QKeySequence>
#include <QShortcut>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dawn::platform
{

    // System-wide global hotkey manager:
    //   - Windows: Win32 RegisterHotKey / UnregisterHotKey + WM_HOTKEY native event filter
    //              (works even when minimized to system tray or while other apps/games have focus).
    //   - Linux / macOS: Falls back cleanly to Qt::ApplicationShortcut.
    class GlobalHotkeyManager final : public QAbstractNativeEventFilter
    {
    public:
        explicit GlobalHotkeyManager(QWidget *fallbackParent)
            : fallbackParent_(fallbackParent)
        {
#ifdef _WIN32
            if (auto *app = QCoreApplication::instance())
            {
                app->installNativeEventFilter(this);
            }
#endif
        }

        ~GlobalHotkeyManager() override
        {
#ifdef _WIN32
            unregisterAllWin32();
            if (auto *app = QCoreApplication::instance())
            {
                app->removeNativeEventFilter(this);
            }
#endif
        }

        int addBinding(const QKeySequence &seq, std::function<void()> callback)
        {
            Entry e;
            e.id = nextId_++;
            e.seq = seq;
            e.callback = std::move(callback);
#ifndef _WIN32
            e.fallback = new QShortcut(seq, fallbackParent_);
            e.fallback->setContext(Qt::ApplicationShortcut);
            QObject::connect(e.fallback, &QShortcut::activated, fallbackParent_, e.callback);
#endif
            const int handle = static_cast<int>(entries_.size());
            entries_.push_back(std::move(e));
            if (!paused_ && !entries_[handle].seq.isEmpty())
            {
                registerEntry(entries_[handle]);
            }
            return handle;
        }

        // Returns true if the sequence is empty or was successfully registered with the OS.
        bool updateBinding(int handle, const QKeySequence &seq)
        {
            if (handle < 0 || handle >= static_cast<int>(entries_.size()))
                return false;
            auto &e = entries_[handle];
            unregisterEntry(e);
            e.seq = seq;
#ifndef _WIN32
            if (e.fallback)
                e.fallback->setKey(seq);
            return true;
#else
            if (seq.isEmpty())
                return true;
            if (!paused_)
            {
                return registerEntry(e);
            }
            // While paused (user is editing in HotkeyEdit), probe-register then unregister immediately
            // so conflict detection still reports instantly without stealing keys during editing.
            const bool ok = registerEntry(e);
            unregisterEntry(e);
            return ok;
#endif
        }

        void pauseAll()
        {
            if (paused_)
                return;
            paused_ = true;
#ifdef _WIN32
            unregisterAllWin32();
#else
            for (auto &e : entries_)
            {
                if (e.fallback)
                    e.fallback->setEnabled(false);
            }
#endif
        }

        // Re-registers all non-empty bindings; returns any sequences that failed OS registration.
        std::vector<QKeySequence> resumeAll()
        {
            std::vector<QKeySequence> failed;
            if (!paused_)
                return failed;
            paused_ = false;
#ifdef _WIN32
            for (auto &e : entries_)
            {
                if (!e.seq.isEmpty() && !registerEntry(e))
                {
                    failed.push_back(e.seq);
                }
            }
#else
            for (auto &e : entries_)
            {
                if (e.fallback)
                    e.fallback->setEnabled(true);
            }
#endif
            return failed;
        }

        bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
        {
#ifdef _WIN32
            if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG")
            {
                const auto *msg = static_cast<const MSG *>(message);
                if (msg && msg->message == WM_HOTKEY)
                {
                    const int id = static_cast<int>(msg->wParam);
                    for (auto &e : entries_)
                    {
                        if (e.registered && e.id == id && e.callback)
                        {
                            auto cb = e.callback;
                            QTimer::singleShot(0, QCoreApplication::instance(), std::move(cb));
                            return true;
                        }
                    }
                }
            }
#else
            (void)eventType;
            (void)message;
#endif
            return false;
        }

    private:
        struct Entry
        {
            int id = 0;
            QKeySequence seq;
            std::function<void()> callback;
            bool registered = false;
#ifndef _WIN32
            QShortcut *fallback = nullptr;
#endif
        };

#ifdef _WIN32
        static bool qtKeyToWin32(const QKeySequence &seq, UINT &outMods, UINT &outVk) noexcept
        {
            if (seq.isEmpty())
                return false;
            const QKeyCombination comb = seq[0];
            const Qt::KeyboardModifiers mods = comb.keyboardModifiers();
            const Qt::Key key = comb.key();

            UINT m = MOD_NOREPEAT;
            if (mods & Qt::ControlModifier)
                m |= MOD_CONTROL;
            if (mods & Qt::AltModifier)
                m |= MOD_ALT;
            if (mods & Qt::ShiftModifier)
                m |= MOD_SHIFT;
            if (mods & Qt::MetaModifier)
                m |= MOD_WIN;

            UINT vk = 0;
            if (mods & Qt::KeypadModifier)
            {
                if (key >= Qt::Key_0 && key <= Qt::Key_9)
                {
                    vk = static_cast<UINT>(VK_NUMPAD0 + (key - Qt::Key_0));
                }
                else
                {
                    switch (key)
                    {
                    case Qt::Key_Asterisk:
                        vk = VK_MULTIPLY;
                        break;
                    case Qt::Key_Plus:
                        vk = VK_ADD;
                        break;
                    case Qt::Key_Minus:
                        vk = VK_SUBTRACT;
                        break;
                    case Qt::Key_Period:
                        vk = VK_DECIMAL;
                        break;
                    case Qt::Key_Slash:
                        vk = VK_DIVIDE;
                        break;
                    case Qt::Key_Enter:
                    case Qt::Key_Return:
                        vk = VK_RETURN;
                        break;
                    default:
                        break;
                    }
                }
            }

            if (vk == 0)
            {
                if (key >= Qt::Key_A && key <= Qt::Key_Z)
                {
                    vk = static_cast<UINT>('A' + (key - Qt::Key_A));
                }
                else if (key >= Qt::Key_0 && key <= Qt::Key_9)
                {
                    vk = static_cast<UINT>('0' + (key - Qt::Key_0));
                }
                else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
                {
                    vk = static_cast<UINT>(VK_F1 + (key - Qt::Key_F1));
                }
                else
                {
                    switch (key)
                    {
                    case Qt::Key_Space:
                        vk = VK_SPACE;
                        break;
                    case Qt::Key_Tab:
                        vk = VK_TAB;
                        break;
                    case Qt::Key_Return:
                    case Qt::Key_Enter:
                        vk = VK_RETURN;
                        break;
                    case Qt::Key_Backspace:
                        vk = VK_BACK;
                        break;
                    case Qt::Key_Insert:
                        vk = VK_INSERT;
                        break;
                    case Qt::Key_Delete:
                        vk = VK_DELETE;
                        break;
                    case Qt::Key_Home:
                        vk = VK_HOME;
                        break;
                    case Qt::Key_End:
                        vk = VK_END;
                        break;
                    case Qt::Key_PageUp:
                        vk = VK_PRIOR;
                        break;
                    case Qt::Key_PageDown:
                        vk = VK_NEXT;
                        break;
                    case Qt::Key_Left:
                        vk = VK_LEFT;
                        break;
                    case Qt::Key_Right:
                        vk = VK_RIGHT;
                        break;
                    case Qt::Key_Up:
                        vk = VK_UP;
                        break;
                    case Qt::Key_Down:
                        vk = VK_DOWN;
                        break;
                    case Qt::Key_Pause:
                        vk = VK_PAUSE;
                        break;
                    case Qt::Key_Print:
                        vk = VK_SNAPSHOT;
                        break;
                    case Qt::Key_ScrollLock:
                        vk = VK_SCROLL;
                        break;
                    case Qt::Key_CapsLock:
                        vk = VK_CAPITAL;
                        break;
                    case Qt::Key_NumLock:
                        vk = VK_NUMLOCK;
                        break;
                    case Qt::Key_Minus:
                    case Qt::Key_Underscore:
                        vk = VK_OEM_MINUS;
                        break;
                    case Qt::Key_Equal:
                    case Qt::Key_Plus:
                        vk = VK_OEM_PLUS;
                        break;
                    case Qt::Key_BracketLeft:
                    case Qt::Key_BraceLeft:
                        vk = VK_OEM_4;
                        break;
                    case Qt::Key_BracketRight:
                    case Qt::Key_BraceRight:
                        vk = VK_OEM_6;
                        break;
                    case Qt::Key_Backslash:
                    case Qt::Key_Bar:
                        vk = VK_OEM_5;
                        break;
                    case Qt::Key_Semicolon:
                    case Qt::Key_Colon:
                        vk = VK_OEM_1;
                        break;
                    case Qt::Key_Apostrophe:
                    case Qt::Key_QuoteDbl:
                        vk = VK_OEM_7;
                        break;
                    case Qt::Key_Comma:
                    case Qt::Key_Less:
                        vk = VK_OEM_COMMA;
                        break;
                    case Qt::Key_Period:
                    case Qt::Key_Greater:
                        vk = VK_OEM_PERIOD;
                        break;
                    case Qt::Key_Slash:
                    case Qt::Key_Question:
                        vk = VK_OEM_2;
                        break;
                    case Qt::Key_QuoteLeft:
                    case Qt::Key_AsciiTilde:
                        vk = VK_OEM_3;
                        break;
                    case Qt::Key_MediaPlay:
                    case Qt::Key_MediaTogglePlayPause:
                        vk = VK_MEDIA_PLAY_PAUSE;
                        break;
                    case Qt::Key_MediaStop:
                        vk = VK_MEDIA_STOP;
                        break;
                    case Qt::Key_MediaNext:
                        vk = VK_MEDIA_NEXT_TRACK;
                        break;
                    case Qt::Key_MediaPrevious:
                        vk = VK_MEDIA_PREV_TRACK;
                        break;
                    case Qt::Key_VolumeMute:
                        vk = VK_VOLUME_MUTE;
                        break;
                    case Qt::Key_VolumeDown:
                        vk = VK_VOLUME_DOWN;
                        break;
                    case Qt::Key_VolumeUp:
                        vk = VK_VOLUME_UP;
                        break;
                    default:
                        return false;
                    }
                }
            }

            if (vk == 0)
                return false;
            outMods = m;
            outVk = vk;
            return true;
        }

        bool registerEntry(Entry &e)
        {
            if (e.registered || e.seq.isEmpty())
                return true;
            UINT mods = 0, vk = 0;
            if (!qtKeyToWin32(e.seq, mods, vk))
                return false;
            if (RegisterHotKey(nullptr, e.id, mods, vk) != 0)
            {
                e.registered = true;
                return true;
            }
            return false;
        }

        void unregisterEntry(Entry &e)
        {
            if (e.registered)
            {
                UnregisterHotKey(nullptr, e.id);
                e.registered = false;
            }
        }

        void unregisterAllWin32()
        {
            for (auto &e : entries_)
                unregisterEntry(e);
        }
#else
        bool registerEntry(Entry &) { return true; }
        void unregisterEntry(Entry &) {}
#endif

        QWidget *fallbackParent_ = nullptr;
        std::vector<Entry> entries_;
        int nextId_ = 100;
        bool paused_ = false;
    };

} // namespace dawn::platform
