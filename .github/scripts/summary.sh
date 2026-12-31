#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
echo '| Archive | Size | SHA-256 |'
echo '| --- | --- | --- |'
for file; do
    size=$(numfmt --to=iec-i --suffix=B "$(stat -c %s "$file")")
    echo "| $(basename "$file") | $size | \`$(cut -d' ' -f1 "$file.sha256")\` |"
done
