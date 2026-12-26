#!/bin/bash
# Makes Downhill-Setup-<version>.exe from a staging folder (stage.py). Needs NSIS 3 (apt install nsis).
#   windows/installer/build.sh STAGE [OUT]
#   windows/installer/build.sh STAGE OUT --update-from 1.0.0 --from-manifest maps-1.0.0.txt
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
exec python3 -B "$here/make.py" "$@"
