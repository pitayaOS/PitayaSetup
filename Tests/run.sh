#!/bin/bash
# Copyright 2026 Alex Garcia
# SPDX-License-Identifier: Apache-2.0
# run.sh: all tests, on a Mac, without root and without a kernel. place.cpp: what the kext decides. install.sh and job.sh: on a made-up root and a made-up package, also cut off at any moment
set -euo pipefail; H=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); end=; trap 'rm -rf "${T:?}"; [ -n "$end" ] || exit 1' EXIT
sed '/^#include </d' "$H/../PitayaSetup/PitayaSetup.cpp" > "$T/PitayaSetup.inc"; cp "$H/../PitayaSetup/job.sh" "$T/"; mkdir -p "$T/r/System/Volumes/Data/private/var/"{db,install}
xcrun clang++ -std=gnu++20 -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -fno-sanitize-recover=all -I"$T" "$H/place.cpp" -o "$T/t"; "$T/t" "$T/r"
/bin/bash "$H/install.sh"; end=1
