// SPDX-License-Identifier: GPL-3.0-or-later
#include "CheckHelpers.h"
#include "Checks.h"
#include "parsers/KernelCmdline.h"

#include <QJsonObject>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace
{
// Epic only exempts handhelds and doesn't say how to tell one, so each SMBIOS chassis type a
// handheld might report counts: Hand Held, Tablet, Convertible and Detachable. Returns the kind of
// machine for the detail, or an empty string if the type isn't exempt.
QString exemptChassis(int type)
{
    switch (type) {
    case 11:
        return u"handhelds"_s;
    case 30:
        return u"tablets"_s;
    case 31:
        return u"convertibles"_s;
    case 32:
        return u"detachables"_s;
    default:
        return {};
    }
}

const QString Amd = u"AuthenticAMD"_s;

// The vendor_id in /proc/cpuinfo, such as "GenuineIntel", or nullopt if there isn't one.
std::optional<QString> cpuVendor(const HostEntry &cpuinfo)
{
    if (!cpuinfo.ok()) {
        return std::nullopt;
    }
    const QList<QByteArray> lines = cpuinfo.data.split('\n');
    for (const QByteArray &line : lines) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed() == "vendor_id") {
            return QString::fromUtf8(line.mid(colon + 1).trimmed());
        }
    }
    return std::nullopt;
}

QStringList names(const QList<HostEntry> &entries)
{
    QStringList out;
    for (const HostEntry &entry : entries) {
        if (entry.status == HostEntry::Status::Present) {
            out.append(entry.path.section(u'/', -1));
        }
    }
    return out;
}

SubCheckResult enabled(const HostSnapshot &snapshot, bool amd)
{
    const QString title = u"IOMMU active"_s;
    const QStringList units = names(snapshot.matches(HostRequest::list(HostPaths::IommuDevices)));
    if (units.isEmpty()) {
        return {title,
                CheckStatus::Fail,
                amd ? u"No AMD IOMMU found (off in the firmware or the kernel)"_s : u"No IOMMU found (off in the firmware or the kernel)"_s};
    }
    // AMD's IOMMU driver names its units ivhd0, ivhd1 and so on.
    if (amd && !std::any_of(units.begin(), units.end(), [](const QString &unit) {
            return unit.startsWith(u"ivhd");
        })) {
        return {title, CheckStatus::Fail, u"No AMD IOMMU found, only %1"_s.arg(units.join(u", "_s))};
    }
    return {title, CheckStatus::Pass, units.join(u", "_s)};
}

SubCheckResult groups(const HostSnapshot &snapshot)
{
    const QString title = u"IOMMU groups exist"_s;
    const qsizetype count = names(snapshot.matches(HostRequest::list(HostPaths::IommuGroups))).size();
    if (count == 0) {
        return {title, CheckStatus::Fail, u"No IOMMU groups"_s};
    }
    return {title, CheckStatus::Pass, count == 1 ? u"1 group"_s : u"%1 groups"_s.arg(count)};
}

SubCheckResult groupTypes(const HostSnapshot &snapshot)
{
    const QString title = u"No passthrough (group types)"_s;
    const qsizetype groupCount = names(snapshot.matches(HostRequest::list(HostPaths::IommuGroups))).size();
    const QList<HostEntry> types = snapshot.matches(HostPaths::IommuGroupTypes);
    if (types.size() < groupCount) {
        // The type attribute appeared in Linux 5.11.
        return {title, CheckStatus::Unknown, u"This kernel doesn't report IOMMU group types"_s};
    }

    QStringList identity;
    QStringList other;
    for (const HostEntry &entry : types) {
        if (!entry.ok()) {
            return {title, CheckStatus::Unknown, CheckHelpers::unreadable(entry)};
        }
        const QString group = entry.path.section(u'/', -2, -2);
        const QByteArray type = entry.trimmed();
        if (type == "identity") {
            identity.append(group);
        } else if (type != "DMA" && type != "DMA-FQ") {
            other.append(u"%1 (%2)"_s.arg(group, QString::fromUtf8(type)));
        }
    }
    // Only system-wide passthrough fails. The kernel puts single devices in identity mode for its own
    // reasons: the AMD IOMMU driver does it for every APU's integrated GPU. So some identity groups
    // alongside translated ones are fine.
    if (identity.size() == types.size()) {
        return {title, CheckStatus::Fail, u"All %1 groups use passthrough (identity)"_s.arg(types.size())};
    }
    // Only DMA and DMA-FQ are known to translate DMA, so anything else doesn't count as passing.
    if (!other.isEmpty()) {
        return {title, CheckStatus::Fail, u"Unexpected group types: %1"_s.arg(other.join(u", "_s))};
    }
    if (!identity.isEmpty()) {
        return {title,
                CheckStatus::Pass,
                identity.size() == 1 ? u"Only group %1 uses passthrough"_s.arg(identity[0])
                                     : u"Only groups %1 use passthrough"_s.arg(CheckHelpers::joinWithAnd(identity))};
    }
    return {title, CheckStatus::Pass, {}};
}

SubCheckResult cmdlineSettings(const HostSnapshot &snapshot, const std::optional<QString> &vendor)
{
    const QString title = u"Kernel command line"_s;
    const HostEntry cmdline = snapshot.file(HostPaths::Cmdline);
    if (!cmdline.ok()) {
        return {title, CheckStatus::Unknown, CheckHelpers::unreadable(cmdline)};
    }

    // Later parameters override earlier ones, as in the kernel.
    bool passthrough = false;
    QString why;
    const KernelCmdline parsed = KernelCmdline::parse(cmdline.data);
    for (const KernelCmdline::Param &param : parsed.params()) {
        if (!param.value) {
            continue;
        }
        if (param.name == u"iommu") {
            const QStringList options = param.value->split(u',');
            for (const QString &option : options) {
                if (option == u"pt") {
                    passthrough = true;
                    why = u"iommu=%1"_s.arg(*param.value);
                } else if (option == u"nopt") {
                    passthrough = false;
                }
            }
        } else if (param.name == u"iommu.passthrough") {
            if (const auto on = KernelCmdline::parseBool(*param.value)) {
                passthrough = *on;
                why = u"iommu.passthrough=%1"_s.arg(*param.value);
            }
        }
    }
    if (passthrough) {
        return {title, CheckStatus::Fail, u"Passthrough requested (%1)"_s.arg(why)};
    }
    // Epic's setup steps add intel_iommu=on on AMD CPUs too, where the kernel ignores it.
    QStringList required{u"iommu.passthrough=0"_s};
    if (vendor && *vendor != Amd) {
        required.append(u"intel_iommu=on"_s);
    }
    const QStringList missing = CheckHelpers::missingFromCmdline(parsed, required);
    if (!missing.isEmpty()) {
        return {title, CheckStatus::Fail, CheckHelpers::notOnCmdline(missing)};
    }
    if (!vendor) {
        const HostEntry cpuinfo = snapshot.file(HostPaths::CpuInfo);
        return {title, CheckStatus::Unknown, cpuinfo.ok() ? u"No vendor_id in /proc/cpuinfo"_s : CheckHelpers::unreadable(cpuinfo)};
    }
    return {title, CheckStatus::Pass, {}};
}
} // namespace

QList<HostRequest> IommuCheck::requests() const
{
    return {
        HostRequest::read(HostPaths::ChassisType),
        HostRequest::list(HostPaths::IommuDevices),
        HostRequest::list(HostPaths::IommuGroups),
        HostRequest::read(HostPaths::IommuGroupTypes),
        HostRequest::read(HostPaths::Cmdline),
        HostRequest::read(HostPaths::CpuInfo),
    };
}

CheckResult IommuCheck::evaluate(const HostSnapshot &snapshot) const
{
    CheckResult result;
    // Only the vendor goes in the report, not the whole file.
    const HostEntry cpuinfo = snapshot.file(HostPaths::CpuInfo);
    const std::optional<QString> vendor = cpuVendor(cpuinfo);
    if (cpuinfo.ok()) {
        result.raw.insert(HostPaths::CpuInfo, vendor ? QJsonObject{{u"vendor_id"_s, *vendor}} : QJsonObject());
    }

    // Missing DMI data means no exemption.
    const HostEntry chassis = snapshot.file(HostPaths::ChassisType);
    bool isNumber = false;
    const int chassisType = chassis.ok() ? chassis.trimmed().toInt(&isNumber) : 0;
    const QString exempt = isNumber ? exemptChassis(chassisType) : QString();
    if (!exempt.isEmpty()) {
        result.status = CheckStatus::NotRequired;
        result.detail = u"Not required on %1"_s.arg(exempt);
        return result;
    }

    // Groups need an IOMMU, and group types need groups. A sub-check whose precondition failed is
    // left out rather than failed again for the same reason. The command line is checked anyway:
    // what it sets is a separate problem.
    result.subChecks = {enabled(snapshot, vendor == Amd)};
    if (result.subChecks.last().status == CheckStatus::Pass) {
        result.subChecks.append(groups(snapshot));
        if (result.subChecks.last().status == CheckStatus::Pass) {
            result.subChecks.append(groupTypes(snapshot));
        }
    }
    result.subChecks.append(cmdlineSettings(snapshot, vendor));
    CheckHelpers::finishFromSubChecks(result);
    return result;
}
