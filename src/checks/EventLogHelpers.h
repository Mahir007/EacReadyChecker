// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/CheckResult.h"
#include "core/HostSnapshot.h"
#include "core/WellKnownKeys.h"
#include "parsers/TcgEventLog.h"

#include <QJsonArray>

#include <optional>

namespace EventLogHelpers
{
struct Loaded {
    std::optional<TcgEventLog::Log> log;
    // Why there's no log: Needs admin before access is granted, Fail when the log is missing or
    // isn't crypto-agile, Unknown when it can't be read or parsed.
    CheckStatus status = CheckStatus::Unknown;
    QString detail;
};

Loaded load(const HostSnapshot &snapshot);

// PCR 7 EV_EFI_VARIABLE_AUTHORITY events record which db, shim or MOK certificate verified each stage
// of the boot chain. Other authority data, such as shim's SbatLevel, isn't a key and isn't judged, and
// neither are the keys that verified firmware drivers like option ROMs.
SubCheckResult authoritiesWellKnown(const Loaded &loaded, const QString &title, QJsonArray &raw);

// nullptr if the key isn't well-known or the log shows none. The firmware and shim log each key only
// the first time it verifies a stage, so this takes the last key logged for the boot chain: the
// kernel's, or GRUB's when the same key verified both.
const WellKnownKey *kernelAuthority(const TcgEventLog::Log &log);
} // namespace EventLogHelpers
