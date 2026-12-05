// SPDX-License-Identifier: GPL-3.0-or-later
#include "CheckHelpers.h"
#include "Checks.h"

using namespace Qt::StringLiterals;

QList<HostRequest> KexecCheck::requests() const
{
    return {
        HostRequest::read(HostPaths::KexecLoadDisabled),
        HostRequest::read(HostPaths::Cmdline),
    };
}

CheckResult KexecCheck::evaluate(const HostSnapshot &snapshot) const
{
    CheckResult result;
    const HostEntry disabled = snapshot.file(HostPaths::KexecLoadDisabled);

    if (disabled.status == HostEntry::Status::Missing) {
        // The sysctl only exists when the kernel is built with kexec (CONFIG_KEXEC_CORE). The
        // requirement is the sysctl set to 1 from the command line, which such a kernel can't have.
        result.status = CheckStatus::Fail;
        result.detail = u"This kernel has no kexec_load_disabled setting"_s;
        return result;
    }
    if (!disabled.ok()) {
        result.status = CheckStatus::Unknown;
        result.detail = CheckHelpers::unreadable(disabled);
        return result;
    }

    const QByteArray value = disabled.trimmed();
    if (value == "0") {
        result.status = CheckStatus::Fail;
        result.detail = u"Kexec is allowed"_s;
        return result;
    }
    if (value != "1") {
        result.status = CheckStatus::Unknown;
        result.detail = u"Unexpected kexec_load_disabled value \"%1\""_s.arg(QString::fromUtf8(value));
        return result;
    }

    // Set from sysctl.d after boot doesn't count: kexec was allowed until then.
    const HostEntry cmdline = snapshot.file(HostPaths::Cmdline);
    if (!cmdline.ok()) {
        result.status = CheckStatus::Unknown;
        result.detail = CheckHelpers::unreadable(cmdline);
        return result;
    }
    const QStringList missing = CheckHelpers::missingFromCmdline(KernelCmdline::parse(cmdline.data), {u"sysctl.kernel.kexec_load_disabled=1"_s});
    if (!missing.isEmpty()) {
        result.status = CheckStatus::Fail;
        result.detail = CheckHelpers::notOnCmdline(missing);
        return result;
    }
    result.status = CheckStatus::Pass;
    return result;
}
