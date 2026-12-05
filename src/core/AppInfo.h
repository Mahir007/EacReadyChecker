// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

// App metadata for the About dialog, --version and the desktop integration.
namespace AppInfo
{
inline QString id()
{
    return QStringLiteral(EACHECK_APP_ID);
}
inline QString binaryName()
{
    return QStringLiteral("eac-ready-checker");
}
inline QString displayName()
{
    return QStringLiteral("EACheck");
}
QString version();
inline QString description()
{
    return QStringLiteral("Checks whether this PC meets the Easy Anti-Cheat Linux v2 requirements");
}
inline QString copyright()
{
    return QStringLiteral("© 2026 Mahir007");
}
inline QString license()
{
    return QStringLiteral("GNU General Public License v3.0 or later");
}
inline QString homepage()
{
    return QStringLiteral("https://github.com/Mahir007/EacReadyChecker");
}
// Epic's announcement that lists the requirements the checks follow.
inline QString requirementsUrl()
{
    return QStringLiteral("https://onlineservices.epicgames.com/news/introducing-easy-anti-cheat-linux-v2");
}
// Epic's setup steps for each distribution, with the kernel command line the checks expect.
inline QString setupStepsUrl()
{
    return QStringLiteral("https://www.easy.ac/support/articles#linux-setup");
}
} // namespace AppInfo
