/**
 * @file user_display_name.h
 * @ingroup Protocol
 * @brief The name to show for a user: their display name, or their login name when they have none.
 */

#ifndef COCKATRICE_USER_DISPLAY_NAME_H
#define COCKATRICE_USER_DISPLAY_NAME_H

#include <QString>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>

/**
 * Display names are only for showing. Commands, buddy and ignore lists, private
 * messages and every other lookup keep using ServerInfo_User::name(), the login name.
 */
inline QString userDisplayName(const ServerInfo_User &user)
{
    if (!user.display_name().empty()) {
        return QString::fromStdString(user.display_name());
    }
    return QString::fromStdString(user.name());
}

/** Whether the user shows a name other than their login name. */
inline bool userHasDisplayName(const ServerInfo_User &user)
{
    return !user.display_name().empty() && user.display_name() != user.name();
}

#endif // COCKATRICE_USER_DISPLAY_NAME_H
