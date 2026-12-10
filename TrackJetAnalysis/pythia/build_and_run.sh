#!/bin/bash
# Build the PYTHIA8 reference and run it in nJobs parallel jobs, then merge to pythia8_trackJet.root.
# usage: ./build_and_run.sh [eventsPerJob=500000] [nJobs=6]
here=$(cd "$(dirname "$0")" && pwd)
source /opt/sphenix/core/bin/sphenix_setup.sh -n ana.585
cd "$here" || exit 1
g++ -O2 -std=c++20 -o pythia8TrackJet pythia8TrackJet.cc $(pythia8-config --cxxflags --libs) $(fastjet-config --cxxflags --libs) $(root-config --cflags --libs) || exit 1
nev=${1:-500000}; nj=${2:-6}
mkdir -p jobs
for i in $(seq 1 $nj); do
  ./pythia8TrackJet $nev $((1000 + i)) jobs/pythia8_trackJet_$i.root > jobs/job_$i.log 2>&1 &
done
wait
hadd -f pythia8_trackJet.root jobs/pythia8_trackJet_*.root
