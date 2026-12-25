// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <QByteArray>
#include <QFile>
#include <QIcon>
#include <QPixmap>

#include <cstdint>
#include <vector>

namespace dawn::gui
{

    struct IcoFrame
    {
        int size = 0;
        QPixmap pixmap;
    };

    // Decode PNG-encoded frames embedded inside `:/icon.ico` using Qt's built-in PNG decoder
    // (requires no external qico imageformat plugin, works identically on Windows/macOS/Linux).
    inline std::vector<IcoFrame> loadIcoFrames(const QString &resPath = QStringLiteral(":/icon.ico"))
    {
        std::vector<IcoFrame> frames;
        QFile f(resPath);
        if (!f.open(QIODevice::ReadOnly))
            return frames;
        const QByteArray data = f.readAll();
        if (data.size() < 6)
            return frames;

        auto u16 = [&](int off) -> uint16_t
        {
            return static_cast<uint16_t>(static_cast<uint8_t>(data[off]) |
                                         (static_cast<uint8_t>(data[off + 1]) << 8));
        };
        auto u32 = [&](int off) -> uint32_t
        {
            return static_cast<uint32_t>(static_cast<uint8_t>(data[off])) |
                   (static_cast<uint32_t>(static_cast<uint8_t>(data[off + 1])) << 8) |
                   (static_cast<uint32_t>(static_cast<uint8_t>(data[off + 2])) << 16) |
                   (static_cast<uint32_t>(static_cast<uint8_t>(data[off + 3])) << 24);
        };

        const uint16_t count = u16(4);
        if (6 + static_cast<int>(count) * 16 > data.size())
            return frames;

        for (uint16_t i = 0; i < count; ++i)
        {
            const int entry = 6 + static_cast<int>(i) * 16;
            const int w = static_cast<uint8_t>(data[entry]) == 0 ? 256 : static_cast<uint8_t>(data[entry]);
            const uint32_t bytesInRes = u32(entry + 8);
            const uint32_t imageOffset = u32(entry + 12);
            if (bytesInRes < 8 || imageOffset + bytesInRes > static_cast<uint32_t>(data.size()))
                continue;

            const uchar *ptr = reinterpret_cast<const uchar *>(data.constData() + imageOffset);
            if (ptr[0] == 0x89 && ptr[1] == 'P' && ptr[2] == 'N' && ptr[3] == 'G')
            {
                QPixmap pm;
                if (pm.loadFromData(ptr, static_cast<uint>(bytesInRes), "PNG"))
                {
                    frames.push_back({w, std::move(pm)});
                }
            }
        }
        return frames;
    }

    inline QPixmap loadIconPixmap(int preferredSize = 64)
    {
        const auto frames = loadIcoFrames();
        if (!frames.empty())
        {
            const IcoFrame *best = &frames.front();
            int bestDiff = std::abs(best->size - preferredSize);
            for (const auto &fr : frames)
            {
                const int diff = std::abs(fr.size - preferredSize);
                if (diff < bestDiff)
                {
                    best = &fr;
                    bestDiff = diff;
                }
            }
            return best->pixmap;
        }
        return QPixmap(QStringLiteral(":/icon.ico"));
    }

    inline QIcon loadAppIcon()
    {
        const auto frames = loadIcoFrames();
        if (!frames.empty())
        {
            QIcon icon;
            for (const auto &fr : frames)
                icon.addPixmap(fr.pixmap);
            return icon;
        }
        return QIcon(QStringLiteral(":/icon.ico"));
    }

} // namespace dawn::gui
