// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppInfo.h"

// Only this file includes the version, which changes with every commit in CI's builds, so the
// compiler cache misses on this file alone.
#include "eacheck_version.h"

#include <string_view>

// CI's CPUs are newer than the minimum, so running a build there doesn't show what it was built for.
#if defined(__SSE4_2__) && !defined(__AVX__)
constexpr bool BuiltForMinimumCpu = true;
#else
constexpr bool BuiltForMinimumCpu = false;
#endif
static_assert(BuiltForMinimumCpu || std::string_view(EACHECK_VERSION_STRING) == "0.0.0-dev", "A build with a version needs -march=x86-64-v2");

QString AppInfo::version()
{
    return QStringLiteral(EACHECK_VERSION_STRING);
}
