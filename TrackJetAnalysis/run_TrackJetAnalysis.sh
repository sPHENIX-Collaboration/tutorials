#!/bin/bash
# Run the track-jet tutorial analysis on the skimmed run-79564 DSTs.
# usage: ./run_TrackJetAnalysis.sh [nEvents (0 = all)] [output file]
here=$(cd "$(dirname "$0")" && pwd)
nEvents=${1:-0}
outFile=${2:-$here/trackJetAnalysis.root}

# fixed software build, then the locally installed module on top of it
source /opt/sphenix/core/bin/sphenix_setup.sh -n ana.585
INSTALL=${TJA_INSTALL:-$here/install}
source /opt/sphenix/core/bin/setup_local.sh "$INSTALL"

# skimmed tutorial DSTs (Jet 10 GeV + MBD NS >= 1, raw jet pT > 8 GeV in |eta| < 0.7, 18728 events)
dstDir=/sphenix/tg/tg01/jets/bkimelman/trackJetTutorialDST/ana585/run79564
caloDst=$dstDir/DST_JETCALO_Jet10MBD_rawJet8_run3pp_pro001_2025p012-00079564.root
trackDst=$dstDir/DST_TRKR_TRACKS_SEEDS_Jet10MBD_rawJet8_run3pp_ana585_2026p006-00079564.root

cd "$here/macro" || exit 1
root -b -q "Fun4All_TrackJetAnalysis.C($nEvents,\"$caloDst\",\"$trackDst\",\"$outFile\",79564)"
