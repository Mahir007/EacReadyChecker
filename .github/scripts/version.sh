#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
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
