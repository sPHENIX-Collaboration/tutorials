# TrackJetAnalysis: a track-in-jet tutorial for Run 3 p+p

This package contains a Fun4All analysis module, `TrackJetAnalysis`, which selects calorimeter jets in triggered p+p events, associates good TPC+silicon tracks with them, and measures the charged-track fragmentation function and jet shape. The module runs on two small skimmed DSTs prepared for the tutorial, so that a complete pass over the sample takes roughly a quarter of an hour.

## Contents

| Path | Purpose |
|---|---|
| `src/TrackJetAnalysis.{h,cc}` | the analysis module (the header documents every cut) |
| `src/Makefile.am`, `configure.ac`, `autogen.sh` | standard sPHENIX autotools build files |
| `macro/Fun4All_TrackJetAnalysis.C` | Fun4All macro: tower calibration, MBD vertex, jet finding, jet calibration, analysis, provenance (`MetaDataTreeWriter`) |
| `macro/plotTrackJet.C` | summarizes the file's provenance, then normalizes the histograms and draws them to a PDF with the PYTHIA8 predictions overlaid |
| `pythia/pythia8TrackJet.cc`, `pythia/build_and_run.sh` | standalone PYTHIA8 + FastJet particle-level reference (already run) |
| `pythia/pythia8_trackJet.root` | the PYTHIA8 histograms drawn by `plotTrackJet.C` |
| `build.sh` | builds the module against `ana.585` and installs it into `./install` |
| `run_TrackJetAnalysis.sh` | sets up `ana.585` + the local install and runs the macro on the skimmed DSTs |

## Input data

The input consists of two DSTs from golden run 79564, which together hold 18,728 events. They contain only events in which the `Jet 10 GeV + MBD NS >= 1` trigger fired, the calorimeter status was complete, and the leading uncalibrated R = 0.4 jet within |η| < 0.7 had pT > 8 GeV. Both files are unmodified subsets of the production DSTs, and only the raw nodes are kept, so that the tower calibration, the MBD vertex and the jets are all reconstructed in the tutorial itself.

```
/sphenix/tg/tg01/jets/bkimelman/trackJetTutorialDST/ana585/run79564/
  DST_JETCALO_Jet10MBD_rawJet8_run3pp_pro001_2025p012-00079564.root      raw towers (TOWERS_*), MBD raw, GL1 packets
  DST_TRKR_TRACKS_SEEDS_Jet10MBD_rawJet8_run3pp_ana585_2026p006-00079564.root
                                                                          SvtxTrackMap, SvtxVertexMap, GL1,
                                                                          Silicon/Tpc/SvtxTrackSeedContainer
```

Fun4All matches the events of the two files by event number.

## Software and calibrations

All steps use the fixed build `ana.585` and the CDB global tag `calo004`. This tag is `calo003`, the calorimeter validation group's recommendation, with per-run IHCal and OHCal calibrations and bad-tower maps in place of the default ones; its EMCal payloads are the same. For this run the tracking payloads of `calo004` are identical to those of the `ana585` production tag (`2026p006`), so the single tag gives the correct calibrations for both the calorimeters and the tracking.

## Quick start

The package is part of the sPHENIX tutorials repository, https://github.com/sPHENIX-Collaboration/tutorials, in the directory `TrackJetAnalysis`. It is run on an SDCC interactive node, where the input DSTs are readable.

```bash
git clone git@github.com:sPHENIX-Collaboration/tutorials.git    # anywhere you can write
cd tutorials/TrackJetAnalysis
./build.sh                      # -> install/lib/libTrackJetAnalysis.so
./run_TrackJetAnalysis.sh 1000  # 1000 events (about 1 min); no argument or 0 = all events
cd macro && root -l -b -q 'plotTrackJet.C("../trackJetAnalysis.root","trackJet_plots.pdf")'
```

After a change to the source, it is enough to rerun `./build.sh`. Cut values can be changed in the macro through the setters listed in the header, without recompiling.

## Provenance of the output (MetaDataTreeWriter)

Besides the histograms, the output file holds a tree called `provenance`, written by the standard `MetaDataTreeWriter` module at the end of the job. It records what produced the histograms: the CDB global tag and timestamp, every CDB payload the job used (its type, file and timestamp), the payloads that only came in with the input DSTs, and every input file with its run and segment. The tree has one entry per job, and `hadd` keeps one entry per input file, so a merged file still records every job that went into it.

The tree and the histograms share one file through `PHTFileServer`, so three things have to be done consistently, and the package is set up this way:

- the analysis module opens its output with `PHTFileServer::open()` and finishes with `PHTFileServer::write()`, instead of creating its own `TFile` (two `TFile` objects writing one file corrupt it);
- the macro registers `MetaDataTreeWriter` with exactly the same file name as the module;
- the macro calls `PHTFileServer::close()` after `se->End()`. Without it the file, although already written, is deleted during ROOT's exit clean-up after `PHTFileServer`'s own bookkeeping, and the job ends in a segmentation fault.

The tree can be inspected with the tools that come with the release, as well as from ROOT:

```bash
check_provenance trackJetAnalysis.root              # same CDB payloads in all jobs (entries)?
extract-cdb-info trackJetAnalysis.root              # payloads per timestamp, as YAML
extract-cdb-info -r 79564 trackJetAnalysis.root     # '<type> <url>' lines for CDBInterface::ReadCalibrationsFromFile
root -l trackJetAnalysis.root -e 'provenance->Scan("cdb_globaltag:cdb_timestamp")'
```

The last form of `extract-cdb-info` gives a file that pins the exact calibrations of a job, so that a later rerun can reproduce it with `CDBInterface::instance()->ReadCalibrationsFromFile(<file>)`, even after the global tag has moved on. `plotTrackJet.C` starts its PDF with a summary of the tree, made with `MetaDataTree::Read()`: the number of jobs, the global tag, the timestamps, the input files, and whether every job used the same payload for every calibration type.

## Selection

**Events.** The first requirement is that one of the requested triggers fired (by default `Jet 10 GeV + MBD NS >= 1`, scaled bit). The event must then have a crossing-0 MBD vertex with |z_MBD| < 10 cm, and the crossing-0 `SvtxVertex` with the most tracks (the highest-occupancy vertex) must lie within |z_vtx| < 10 cm.

**Tracks.** Tracks are taken from `SvtxTrackMap` (TPC+silicon fits). The cuts are applied in order, and each step appears in the histogram `h_trkCutflow`:

1. crossing 0;
2. in the track list of the selected vertex. The list is read from `SvtxVertex::begin_tracks()`, because `GlobalVertexReco` with the MBD vertex resets every `SvtxTrack::get_vertex_id()` to 0;
3. |DCA_xy| < 0.5 cm and |DCA_z| < 0.2 cm with respect to that vertex;
4. n_INTT ≥ 1, n_MVTX ≥ 2, n_TPC ≥ 25;
5. quality (χ²/ndf) < 10;
6. pT > 0.5 GeV;
7. |η| < 1.1 (momentum direction at the vertex);
8. optionally, the silicon-sharing cleanup, which is **off by default** and switched on with `setSiShareCleanup(true)`. Tracks whose silicon seeds are identical or share at least two silicon clusters are grouped, and only the track with the best quality in each group is kept. This removes the duplicate tracks produced when one silicon tracklet is attached to several TPC seeds. With the cleanup off, the last bin of `h_trkCutflow` equals the one before it.

**Jets.** Jets are anti-kT R = 0.4 tower jets built from the retowered EMCal, the IHCal and the OHCal, with no background subtraction, relative to the MBD vertex. The selection is made on the uncalibrated jet:

- raw pT > 10 GeV and |η| < 0.7;
- calorimeter-fraction cleaning computed from the raw jet's constituent towers: 0.1 < f_OHCal < 0.9, f_IHCal < 0.5, and 0.1 < f_EMCal < 0.9;
- at least one selected track in the jet cone with pT ≤ the calibrated jet pT.

The analysis then uses the calibrated jet from `JetCalib`, which carries the same jet id as the raw jet. A track is used with a jet, in its cone, in its perpendicular cones and in the at-least-one-track requirement, only if its pT does not exceed the calibrated jet pT (`setMaxTrackPtFrac(1.0)`; a negative value switches the cut off). This removes the few tracks with a badly mismeasured momentum, which would otherwise dominate the pT-weighted observables.

**Track–jet association.** A track belongs to a jet when its detector-level pseudorapidity and its azimuth lie within ΔR < 0.4 of the jet axis. The pseudorapidity is obtained by projecting the track from its z0 in a straight line to the jet's energy-weighted calorimeter radius (EMCal 1.0 m, IHCal 1.27 m, OHCal 2.25 m), and then computing the pseudorapidity of that point as seen from the MBD vertex. The azimuth is the track's momentum φ at the vertex.

## Observables

All observables are filled in bins of calibrated jet pT (default edges 10, 15, 20, 30 and 50 GeV), and `h_nJet` holds the number of jets used for normalization.

- **Fragmentation function:** `h_z`, with $z = \vec{p}_{\mathrm{trk}} \cdot \vec{p}_{\mathrm{jet}} / \lvert \vec{p}_{\mathrm{jet}} \rvert^2$, and `h_xi`, with $\xi = \ln(1/z)$.
- **Jet shape:** `h_rho`, filled at the track's distance r from the axis with weight pT,trk / pT,jet. After division by N_jet and δr, this gives ρ(r).
- **Track pT in jets:** `h_trkPtJet`. The per-jet track multiplicity is in `h_nTrkInJet`, and the charged fraction Σ pT,trk / pT,jet is in `h_chFrac`.
- **Underlying event:** every observable also has a `_perp` copy, filled for the two cones at φ_jet ± π/2 at the jet's η with a weight of 1/2, so that it represents one cone per jet. `plotTrackJet.C` subtracts this copy from the jet-cone distribution.

## PYTHIA8 comparison

The drawing macro overlays particle-level PYTHIA8 predictions on the data, so that no simulation has to be processed during the tutorial. The predictions were generated in advance with `pythia/build_and_run.sh` (6 × 10⁶ events, about 20 minutes on six cores) and are stored in `pythia/pythia8_trackJet.root`. The macro looks for this file at `../pythia/pythia8_trackJet.root`, and a different file can be given as its fourth argument.

The events are p+p collisions at √s = 200 GeV, generated with `HardQCD:all` and the sPHENIX Detroit tune (`calibrations/Generators/phpythia8_detroitUE.cfg`). They are generated above p̂T = 7 GeV with a p̂T⁴ phase-space bias, and every histogram is filled with the event weight. Particles with cτ > 1 cm (K⁰S, Λ, Σ, Ξ, Ω) are left undecayed, because a track passing |DCA_z| < 0.2 cm cannot come from their decays.

The jets are anti-kT R = 0.4 jets clustered from all visible final-state particles with |η| < 1.1, and they are required to have |η| < 0.7 and at least one charged particle in the cone. They are binned in particle-level jet pT, which corresponds to the calibrated jet pT in data. Charged final-state particles with pT > 0.5 GeV and |η| < 1.1 take the place of the tracks. The observables, the perpendicular-cone subtraction and the histogram names are the same as in `TrackJetAnalysis`.

## Caveats

These distributions are uncorrected, detector-level quantities. No tracking-efficiency correction or unfolding has been applied, so the comparison with the particle-level PYTHIA8 curves is only qualitative. Track losses lower the data relative to PYTHIA8 in every observable, and the jet-pT resolution smears the binning.

The selection is made on raw jet pT > 10 GeV while the binning uses calibrated pT. The lowest calibrated bins are consequently only partially populated, because they are shaped by the raw-pT threshold and by the 8 GeV skim cut, and the trigger is not fully efficient there either.

The highest-occupancy vertex can belong to a pile-up collision rather than to the triggered one. The distribution of z_vtx − z_MBD (`h_dzVtxMbd`) shows how often this happens. A useful exercise is to require |z_vtx − z_MBD| < 6 cm instead.

No jet timing cut is applied, because Run 3 has no `OHCAL_JET_TIME_FRACTION` payload in the CDB.
