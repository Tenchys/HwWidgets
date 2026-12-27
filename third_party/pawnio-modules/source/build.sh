#!/bin/sh
set -eu
cd "$(dirname "$0")"
for module in AMDFamily17.p IntelMSR.p; do
    pawncc "$module" -iinclude -C64 '-;+' '-(+' -p
done
