#ifndef SERVATRICE_AVATAR_RULES_H
#define SERVATRICE_AVATAR_RULES_H

#include <QByteArray>

namespace AvatarRules
{
// Profile pictures are shown with QPixmap::loadFromData, so only take the picture formats that
// every client can read. An empty picture clears the avatar.
inline bool isAcceptedImage(const QByteArray &data)
{
    if (data.isEmpty()) {
        return true;
    }
    if (data.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8))) {
        return true;
    }
    if (data.startsWith(QByteArray("\xff\xd8\xff", 3))) { // JPEG
        return true;
    }
    if (data.startsWith("GIF87a") || data.startsWith("GIF89a")) {
        return true;
    }
    if (data.startsWith("BM")) {
        return true;
    }
    return data.size() >= 12 && data.startsWith("RIFF") && data.mid(8, 4) == "WEBP";
}
} // namespace AvatarRules

#endif
