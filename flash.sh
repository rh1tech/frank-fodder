#!/bin/bash
# flash.sh - Flash frank-fodder to RP2350
set -euo pipefail

TARGET="${1:-frank-fodder}"
UF2="build/${TARGET}.uf2"

if [[ ! -f "${UF2}" ]]; then
	echo "UF2 not found: ${UF2}" >&2
	echo "Usage: $0 [frank-fodder|frank-fodder-diag]" >&2
	exit 1
fi

picotool load -f "${UF2}"
picotool reboot
