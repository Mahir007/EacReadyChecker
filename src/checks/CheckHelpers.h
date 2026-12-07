// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/CheckResult.h"
#include "core/HostSnapshot.h"
#include "parsers/KernelCmdline.h"

#include <QStringList>

namespace CheckHelpers
{
// Sets the check's status from its sub-checks. A passing check has no detail, since its icon and
// title already say it. Otherwise the detail is that of the first sub-check that decided the status.
inline void finishFromSubChecks(CheckResult &result)
{
    result.status = combineStatus(result.subChecks);
    if (result.status == CheckStatus::Pass || result.status == CheckStatus::NotRequired) {
        return;
    }
    for (const SubCheckResult &sub : std::as_const(result.subChecks)) {
        if (sub.status == result.status) {
            result.detail = sub.detail;
            return;
        }
    }
}

// "Couldn't read <path>" for entries that are unreadable or weren't read at all.
inline QString unreadable(const HostEntry &entry)
{
    return QStringLiteral("Couldn't read %1").arg(entry.path);
}

// "<first>" or "<first> (+n more)". `items` must not be empty.
inline QString firstAndCount(const QStringList &items)
{
    if (items.size() == 1) {
        return items.first();
    }
    return QStringLiteral("%1 (+%2 more)").arg(items.first()).arg(items.size() - 1);
}

// "Unrecognised key: <first>" or "Unrecognised keys: <first> (+n more)". `keys` must not be empty.
inline QString unrecognisedKeys(const QStringList &keys)
{
    return (keys.size() == 1 ? QStringLiteral("Unrecognised key: %1") : QStringLiteral("Unrecognised keys: %1")).arg(firstAndCount(keys));
}

// Epic's setup steps for Fedora, Debian and Ubuntu put lockdown=integrity,
// sysctl.kernel.kexec_load_disabled=1, iommu.passthrough=0 and intel_iommu=on on the kernel command
// line, and so do Bazzite's, CachyOS's and Nobara's own setups, even where the kernel already
// behaves that way by default. EAC looks for them there. Returns the ones out of `params`
// ("name=value") that the command line doesn't set. A parameter given more than once counts with
// its last value.
inline QStringList missingFromCmdline(const KernelCmdline &cmdline, const QStringList &params)
{
    QStringList missing;
    for (const QString &param : params) {
        const qsizetype eq = param.indexOf(u'=');
        if (cmdline.last(QStringView(param).left(eq)) != QStringView(param).mid(eq + 1)) {
            missing.append(param);
        }
    }
    return missing;
}

// "a", "a and b", or "a, b and c".
inline QString joinWithAnd(const QStringList &items)
{
    if (items.size() < 2) {
        return items.join(QString());
    }
    return items.first(items.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(" and ") + items.last();
}

// "<a> isn't on the kernel command line" or "<a> and <b> aren't on the kernel command line".
inline QString notOnCmdline(const QStringList &params)
{
    if (params.size() == 1) {
        return QStringLiteral("%1 isn't on the kernel command line").arg(params.first());
    }
    return QStringLiteral("%1 aren't on the kernel command line").arg(joinWithAnd(params));
}

// Comma-separated list from a sysfs file such as /sys/kernel/security/lsm.
inline QStringList commaList(const HostEntry &entry)
{
    QStringList items;
    const QList<QByteArray> parts = entry.trimmed().split(',');
    for (const QByteArray &part : parts) {
        if (!part.trimmed().isEmpty()) {
            items.append(QString::fromUtf8(part.trimmed()));
        }
    }
    return items;
}
} // namespace CheckHelpers
