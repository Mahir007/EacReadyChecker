// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "HostSnapshot.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

// Inside Flatpak the sandbox can't see /sys/firmware, /sys/kernel/security or
// /sys/kernel/iommu_groups, so the reads run on the host through `flatpak-spawn --host`. All requests
// go in one command, so an admin read asks for the password once.
class HostAccess
{
public:
    enum class Transport { Direct, Shell };
    enum class Privilege { User, Admin };

    struct Result {
        bool ok = true;
        PrivilegedState privilegedState = PrivilegedState::NotRequested; // Admin reads only
        QString error;
    };

    HostAccess(Transport transport, const QStringList &hostCommandPrefix = {}, const QString &sysroot = {});

    static HostAccess forCurrentEnvironment(const QString &sysroot = {});
    static bool isFlatpak();

    // If the read as a whole fails, the requests are inserted with status NotRead and the error is
    // returned. Setting `cancelled` aborts a pending read, such as one waiting on the password dialog.
    Result read(const QList<HostRequest> &requests, Privilege privilege, HostSnapshot &snapshot, const std::atomic_bool *cancelled = nullptr) const;

    Transport transport() const { return m_transport; }
    QString transportName() const;
    QString sysroot() const { return m_sysroot; }

private:
    Result readDirect(const QList<HostRequest> &requests, HostSnapshot &snapshot) const;
    Result readShell(const QList<HostRequest> &requests, Privilege privilege, HostSnapshot &snapshot, const std::atomic_bool *cancelled) const;

    Transport m_transport;
    QStringList m_prefix;
    QString m_sysroot;
};
