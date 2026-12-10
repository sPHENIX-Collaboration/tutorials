#!/bin/bash
# Build and install the TrackJetAnalysis module with the fixed build ana.585.
# Installs into $TJA_INSTALL if set, otherwise into ./install next to this script.
here=$(cd "$(dirname "$0")" && pwd)
source /opt/sphenix/core/bin/sphenix_setup.sh -n ana.585
INSTALL=${TJA_INSTALL:-$here/install}
mkdir -p "$here/build" "$INSTALL"
cd "$here/build" || exit 1
[[ -f Makefile ]] || "$here/src/autogen.sh" --prefix="$INSTALL" || exit 1
make -j4 install || exit 1
echo "installed libTrackJetAnalysis.so in $INSTALL/lib"
