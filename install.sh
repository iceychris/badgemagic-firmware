#!/bin/bash
# First installation on a badge that still runs the manufacturer's firmware:
#   ./install.sh build/badgemagic-ch582.bin
# Start it first, then bring the badge into the bootloader (see README.md).
# The bootloader only waits for about ten seconds.
set -euo pipefail

image="${1:?usage: install.sh IMAGE}"
wchisp="${WCHISP:-wchisp}"
[ -f "$image" ] || { echo "no such file: $image"; exit 1; }

echo "waiting for a badge in the bootloader..."
until info="$("$wchisp" info 2>&1)"; do sleep 0.3; done
echo "$info"
grep -q 'Chip: CH582\[' <<< "$info" || { echo "not a CH582, nothing was changed"; exit 1; }

# Needed to tell the manufacturer's firmware builds apart and to go back to one
backup="eeprom-$(date +%Y%m%d-%H%M%S).bin"
"$wchisp" eeprom dump "$backup"
echo "data flash of the badge saved as $backup"

"$wchisp" config reset
# The manufacturer's firmware keeps data of its own where this one stores pairings
"$wchisp" eeprom erase
"$wchisp" flash "$image"
