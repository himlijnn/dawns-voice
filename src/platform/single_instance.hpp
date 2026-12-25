// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QTimer>

#include <chrono>
#include <functional>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <string>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace dawn::platform
{

    // Cross-platform single-instance lock (zero extra Qt modules):
    //   - Windows: Per-session named Win32 Mutex + registered broadcast wakeup message so a second
    //              launch restores the existing window (even when hidden in the system tray).
    //   - Linux / macOS: Kernel-managed POSIX flock() lock file (auto-released even on crash).
    class SingleInstanceGuard final : public QAbstractNativeEventFilter
    {
    public:
        SingleInstanceGuard()
        {
#ifdef _WIN32
            wakeupMsg_ = RegisterWindowMessageW(L"DawnsVoice_SingleInstance_Wakeup");
#endif
        }

        ~SingleInstanceGuard() override
        {
            release();
        }

        // Attempts to acquire the primary instance lock.
        // If waitForRestart is true, retries briefly so an in-progress restart can release the lock.
        bool tryAcquire(bool waitForRestart = false)
        {
            const int maxAttempts = waitForRestart ? 40 : 1;
            for (int attempt = 0; attempt < maxAttempts; ++attempt)
            {
                if (tryAcquireOnce())
                    return true;
                if (attempt + 1 < maxAttempts)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
            }
            return false;
        }

        // Notify the already-running primary instance to restore & bring its window to the front.
        void notifyExistingInstance() const
        {
#ifdef _WIN32
            if (wakeupMsg_ != 0)
            {
                AllowSetForegroundWindow(ASFW_ANY);
                PostMessageW(HWND_BROADCAST, wakeupMsg_, 0, 0);
            }
#endif
        }

        // Install wakeup listener on QCoreApplication after QApplication is constructed.
        void setWakeupCallback(std::function<void()> cb)
        {
            wakeupCallback_ = std::move(cb);
#ifdef _WIN32
            if (!filterInstalled_)
            {
                if (auto *app = QCoreApplication::instance())
                {
                    app->installNativeEventFilter(this);
                    filterInstalled_ = true;
                }
            }
#endif
        }

        void release()
        {
#ifdef _WIN32
            if (filterInstalled_)
            {
                if (auto *app = QCoreApplication::instance())
                {
                    app->removeNativeEventFilter(this);
                }
                filterInstalled_ = false;
            }
            if (mutex_ != nullptr)
            {
                CloseHandle(mutex_);
                mutex_ = nullptr;
            }
#else
            if (lockFd_ >= 0)
            {
                flock(lockFd_, LOCK_UN);
                close(lockFd_);
                lockFd_ = -1;
            }
#endif
        }

        bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
        {
#ifdef _WIN32
            if (wakeupMsg_ != 0 &&
                (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG"))
            {
                const auto *msg = static_cast<const MSG *>(message);
                if (msg && msg->message == wakeupMsg_)
                {
                    if (wakeupCallback_)
                    {
                        auto cb = wakeupCallback_;
                        QTimer::singleShot(0, QCoreApplication::instance(), std::move(cb));
                    }
                    return true;
                }
            }
#else
            (void)eventType;
            (void)message;
#endif
            return false;
        }

    private:
        bool tryAcquireOnce()
        {
#ifdef _WIN32
            if (mutex_ != nullptr)
                return true;
            HANDLE h = CreateMutexW(nullptr, FALSE, L"Local\\DawnsVoice_SingleInstance_Mutex");
            if (h == nullptr)
                return true; // Fail open if OS denies mutex creation
            if (GetLastError() == ERROR_ALREADY_EXISTS)
            {
                CloseHandle(h);
                return false;
            }
            mutex_ = h;
            return true;
#else
            if (lockFd_ >= 0)
                return true;
            const std::string path = "/tmp/dawns-voice-" + std::to_string(static_cast<unsigned long>(getuid())) + ".lock";
            const int fd = open(path.c_str(), O_CREAT | O_RDWR, 0600);
            if (fd < 0)
                return true;
            if (flock(fd, LOCK_EX | LOCK_NB) != 0)
            {
                close(fd);
                return false;
            }
            lockFd_ = fd;
            return true;
#endif
        }

        std::function<void()> wakeupCallback_;
#ifdef _WIN32
        HANDLE mutex_ = nullptr;
        UINT wakeupMsg_ = 0;
        bool filterInstalled_ = false;
#else
        int lockFd_ = -1;
#endif
    };

} // namespace dawn::platform
