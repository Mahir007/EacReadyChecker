#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Prints VERSION, BUILD_TYPE and SOURCE_DATE_EPOCH lines for $GITHUB_ENV. A release has its bare
# version, a pre-release adds +<short commit>, and a build without a version is
# 0.0.0-dev+<short commit>. Dev, alpha and beta builds use the fast build profile (Debug), release
# candidates and releases the release profile (Release). SOURCE_DATE_EPOCH is the commit's time.
#
# Usage: version.sh [VERSION]
set -eu
version=${1:-0.0.0-dev}
case $version in
*-*) version=$version+$(git rev-parse HEAD | cut -c1-7) ;;
esac
case $version in
*-dev+* | *-alpha.* | *-beta.*) build_type=Debug ;;
*) build_type=Release ;;
esac
echo "VERSION=$version"
echo "BUILD_TYPE=$build_type"
echo "SOURCE_DATE_EPOCH=$(git log -1 --format=%ct)"
