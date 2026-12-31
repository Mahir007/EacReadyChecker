// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

bool hasWildcard(QStringView path);

// `pattern` is an absolute host path. Any component may use shell wildcards (* ? [...]), as in
// "/sys/kernel/iommu_groups/*/type".
struct HostRequest {
    enum class Kind {
        Read,
        List, // only report which paths match, such as the entries of /sys/class/iommu
    };

    Kind kind = Kind::Read;
    QString pattern;

    static HostRequest read(const QString &pattern) { return {Kind::Read, pattern}; }
    static HostRequest list(const QString &pattern) { return {Kind::List, pattern}; }

    bool isGlob() const;
    QString key() const; // "r:<pattern>" or "l:<pattern>"

    friend bool operator==(const HostRequest &, const HostRequest &) = default;
};

struct HostEntry {
    enum class Status {
        Ok,
        Present, // List: path exists
        Directory,
        Missing,
        Error,   // exists but couldn't be read (usually permissions)
        NotRead, // never requested, or the read as a whole failed / wasn't allowed
    };

    QString path; // host path, without any sysroot prefix
    Status status = Status::NotRead;
    QByteArray data;

    bool ok() const { return status == Status::Ok; }
    QByteArray trimmed() const { return data.trimmed(); }
};

enum class PrivilegedState {
    NotRequested,
    Granted,
    Cancelled, // the user dismissed the password dialog, or wasn't authorised
    NoAgent,   // no polkit agent to ask for the password
    Failed,    // anything else (pkexec missing, spawn failed, ...)
};

QString privilegedStateKey(PrivilegedState state);

class HostSnapshot
{
public:
    void insert(const HostRequest &request, QList<HostEntry> entries);

    // Sorted by path. Empty if nothing matched or it was never read.
    QList<HostEntry> matches(const HostRequest &request) const;
    QList<HostEntry> matches(const QString &readPattern) const { return matches(HostRequest::read(readPattern)); }

    // For a path requested with HostRequest::read(). Status NotRead if it wasn't.
    HostEntry file(const QString &path) const;

    bool contains(const HostRequest &request) const { return m_entries.contains(request.key()); }

    PrivilegedState privilegedState = PrivilegedState::NotRequested;
    QString privilegedError;

private:
    QHash<QString, QList<HostEntry>> m_entries;
};
