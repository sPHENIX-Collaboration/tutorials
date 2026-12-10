/*
 * Track-jet tutorial: Fun4All macro running TrackJetAnalysis on the skimmed Run 3 p+p DSTs
 * (run 79564, "Jet 10 GeV + MBD NS >= 1" events with a raw jet above 8 GeV):
 *   calo  : DST_JETCALO_Jet10MBD_rawJet8_run3pp_pro001_2025p012-00079564.root   (raw towers, MBD, GL1)
 *   track : DST_TRKR_TRACKS_SEEDS_Jet10MBD_rawJet8_run3pp_ana585_2026p006-00079564.root (SvtxTrackMap,
 *           SvtxVertexMap, silicon/TPC/Svtx seed containers)
 * Software: the fixed build ana.585. Calibrations: CDB global tag calo004 (calo003 plus per-run IHCal/OHCal
 * calibrations and bad-tower maps; for this run its tracking payloads are identical to the ana585 tag 2026p006,
 * so one tag serves both).
 *
 * Chain: trigger info -> calo tower status + calibration -> MBD vertex -> retowered EMCal -> anti-kT R = 0.4 tower
 * jets (raw) -> JetCalib (calibrated) -> TrackJetAnalysis -> MetaDataTreeWriter (provenance tree in the output file).
 */
#include <fun4all/Fun4AllDstInputManager.h>
#include <fun4all/Fun4AllRunNodeInputManager.h>
#include <fun4all/Fun4AllServer.h>
#include <fun4all/PHTFileServer.h>

#include <ffamodules/CDBInterface.h>
#include <phool/recoConsts.h>

#include <calotrigger/TriggerRunInfoReco.h>

#include <calostatusskimmer/CaloStatusSkimmer.h>
#include <caloreco/CaloTowerCalib.h>
#include <caloreco/CaloTowerDefs.h>
#include <caloreco/CaloTowerStatus.h>

#include <globalvertex/GlobalVertex.h>
#include <globalvertex/GlobalVertexReco.h>
#include <mbd/MbdReco.h>

#include <jetbackground/FastJetAlgoSub.h>
#include <jetbackground/RetowerCEMC.h>
#include <jetbase/FastJetOptions.h>
#include <jetbase/JetCalib.h>
#include <jetbase/JetReco.h>
#include <jetbase/TowerJetInput.h>

#include <metadata/MetaDataTreeWriter.h>

#include <trackjetanalysis/TrackJetAnalysis.h>

R__LOAD_LIBRARY(libfun4all.so)
R__LOAD_LIBRARY(libffamodules.so)
R__LOAD_LIBRARY(libcalotrigger.so)
R__LOAD_LIBRARY(libcalo_reco.so)
R__LOAD_LIBRARY(libCaloStatusSkimmer.so)
R__LOAD_LIBRARY(libmbd.so)
R__LOAD_LIBRARY(libglobalvertex.so)
R__LOAD_LIBRARY(libjetbackground.so)
R__LOAD_LIBRARY(libjetbase.so)
R__LOAD_LIBRARY(libmetadata.so)
// I/O libraries, so every object on the DSTs (including the silicon geometry on the track run node) is read as a real
// class and not an emulated one
R__LOAD_LIBRARY(libffarawobjects.so)
R__LOAD_LIBRARY(libcalo_io.so)
R__LOAD_LIBRARY(libmbd_io.so)
R__LOAD_LIBRARY(libepd_io.so)
R__LOAD_LIBRARY(libtrackbase_historic_io.so)
R__LOAD_LIBRARY(libtrack_io.so)
R__LOAD_LIBRARY(libmvtx_io.so)
R__LOAD_LIBRARY(libintt_io.so)
R__LOAD_LIBRARY(libtpc_io.so)
R__LOAD_LIBRARY(libmicromegas_io.so)
R__LOAD_LIBRARY(libTrackJetAnalysis.so)

void Fun4All_TrackJetAnalysis(const int nEvents = 0,
                              const std::string &caloFile = "DST_JETCALO_Jet10MBD_rawJet8_run3pp_pro001_2025p012-00079564.root",
                              const std::string &trackFile = "DST_TRKR_TRACKS_SEEDS_Jet10MBD_rawJet8_run3pp_ana585_2026p006-00079564.root",
                              const std::string &outFile = "trackJetAnalysis.root",
                              const int runnumber = 79564)
{
  Fun4AllServer *se = Fun4AllServer::instance();
  se->Verbosity(0);

  // ---- conditions: CDB global tag calo004, timestamp = run number
  recoConsts *rc = recoConsts::instance();
  rc->set_StringFlag("CDB_GLOBALTAG", "calo004");
  rc->set_uint64Flag("TIMESTAMP", runnumber);

  // ---- inputs. Fun4All matches the events of the two DSTs by event number.
  Fun4AllDstInputManager *caloIn = new Fun4AllDstInputManager("CaloIn");
  caloIn->AddFile(caloFile);
  se->registerInputManager(caloIn);

  Fun4AllDstInputManager *trackIn = new Fun4AllDstInputManager("TrackIn");
  trackIn->AddFile(trackFile);
  se->registerInputManager(trackIn);

  // calorimeter geometry (tower positions for the jet inputs)
  Fun4AllRunNodeInputManager *geoIn = new Fun4AllRunNodeInputManager("CaloGeoIn");
  geoIn->AddFile(CDBInterface::instance()->getUrl("calo_geo"));
  se->registerInputManager(geoIn);

  // ---- trigger names / prescales for this run, used by TriggerAnalyzer inside TrackJetAnalysis
  TriggerRunInfoReco *trigInfo = new TriggerRunInfoReco("TriggerRunInfoReco");
  trigInfo->UseEmulator(false);
  se->registerSubsystem(trigInfo);

  // ---- calorimeter towers: drop incomplete events, set the tower status (bad/hot/cold), calibrate
  //      TOWERS_<det> -> TOWERINFO_CALIB_<det>
  se->registerSubsystem(new CaloStatusSkimmer("CaloStatusSkimmer"));
  const std::vector<std::pair<std::string, CaloTowerDefs::DetectorSystem>> dets{
      {"CEMC", CaloTowerDefs::CEMC}, {"HCALIN", CaloTowerDefs::HCALIN}, {"HCALOUT", CaloTowerDefs::HCALOUT}};
  for (const auto &[name, det] : dets)
  {
    CaloTowerStatus *status = new CaloTowerStatus(name + "STATUS");
    status->set_detector_type(det);
    status->set_doAbortMissingCalib(true);
    se->registerSubsystem(status);
  }
  for (const auto &[name, det] : dets)
  {
    CaloTowerCalib *calib = new CaloTowerCalib(name + "CALIB");
    calib->set_detector_type(det);
    calib->set_doAbortMissingCalib(true);
    se->registerSubsystem(calib);
  }

  // ---- MBD vertex into the GlobalVertexMap: the jets are built relative to it.
  // NOTE: GlobalVertexReco with only the MBD vertex sets SvtxTrack::get_vertex_id() of every track to 0 (in place).
  // TrackJetAnalysis therefore takes the tracks of a vertex from SvtxVertex::begin_tracks()/end_tracks().
  se->registerSubsystem(new MbdReco());
  GlobalVertexReco *gvertex = new GlobalVertexReco();
  gvertex->setVertexType(GlobalVertex::MBD);
  se->registerSubsystem(gvertex);

  // ---- EMCal towers merged to the HCal granularity
  RetowerCEMC *rcemc = new RetowerCEMC();
  rcemc->set_towerinfo(true);
  rcemc->set_frac_cut(1);
  rcemc->set_do_rescale(false);  // off for p+p
  rcemc->set_towerNodePrefix("TOWERINFO_CALIB");
  se->registerSubsystem(rcemc);

  // ---- anti-kT R = 0.4 tower jets, no background subtraction (p+p): the raw (uncalibrated) jets
  JetReco *jetreco = new JetReco();
  for (auto src : {Jet::CEMC_TOWERINFO_RETOWER, Jet::HCALIN_TOWERINFO, Jet::HCALOUT_TOWERINFO})
  {
    TowerJetInput *in = new TowerJetInput(src, "TOWERINFO_CALIB");
    in->set_GlobalVertexType(GlobalVertex::MBD);
    jetreco->add_input(in);
  }
  jetreco->add_algo(new FastJetAlgoSub(FastJetOptions({Jet::ANTIKT, JET_R, 0.4})), "AntiKt_Tower_r04");
  jetreco->set_algo_node("ANTIKT");
  jetreco->set_input_node("TOWER");
  se->registerSubsystem(jetreco);

  // ---- jet energy scale: calibrated copies of the raw jets (same jet id), JES from the CDB
  JetCalib *jetCalib = new JetCalib("JetCalib04");
  jetCalib->set_InputNode("AntiKt_Tower_r04");
  jetCalib->set_OutputNode("AntiKt_Tower_r04_calib");
  jetCalib->set_JetRadius(0.4);
  jetCalib->set_ApplyResidualCalib(true);
  se->registerSubsystem(jetCalib);

  // ---- the analysis. The defaults are the tutorial selection; every cut can be changed here, e.g.
  //   ana->setTrackPtMin(1.0); ana->setSiShareCleanup(true); ana->setJetPtBins({15, 20, 30, 50});
  TrackJetAnalysis *ana = new TrackJetAnalysis("TrackJetAnalysis", outFile);
  ana->setRawJetNode("AntiKt_Tower_r04");
  ana->setCalibJetNode("AntiKt_Tower_r04_calib");
  se->registerSubsystem(ana);

  // ---- provenance: a one-entry "provenance" tree in the same output file, made at the end of the job, holding the
  //      CDB global tag and timestamp, every CDB payload the job used (type, file, timestamp) and every input file.
  //      It shares the file with TrackJetAnalysis through PHTFileServer, so it must get exactly the same file name.
  //      hadd keeps one entry per job; check_provenance FILE... verifies that all jobs used the same payloads.
  se->registerSubsystem(new MetaDataTreeWriter("MetaDataTreeWriter", outFile));

  se->run(nEvents);
  se->End();
  // close the output file shared through PHTFileServer now: left to ROOT's exit clean-up, it is deleted after
  // PHTFileServer's own bookkeeping and the job crashes at exit (after the file was written)
  PHTFileServer::close();
  delete se;
  std::cout << "All done" << std::endl;
  gSystem->Exit(0);
}
