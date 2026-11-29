#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Prints a Markdown table of files with their size and the SHA-256 from their .sha256 file, for
# $GITHUB_STEP_SUMMARY.
#
# Usage: summary.sh FILE...
set -eu
echo '| Archive | Size | SHA-256 |'
echo '| --- | --- | --- |'
for file; do
    size=$(numfmt --to=iec-i --suffix=B "$(stat -c %s "$file")")
    echo "| $(basename "$file") | $size | \`$(cut -d' ' -f1 "$file.sha256")\` |"
done
