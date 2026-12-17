#include <fun4all/Fun4AllDstInputManager.h>
#include <fun4all/Fun4AllRunNodeInputManager.h>
#include <fun4all/Fun4AllServer.h>
#include <phool/recoConsts.h>

#include <calotrigger/TriggerRunInfoReco.h>

#include <kfparticle_sphenix/KFParticle_sPHENIX.h>
#include <kfparticleqa/QAKFParticle.h>

#include <TSystem.h>

#include <cfloat>
#include <string>
#include <vector>

// local macros
#include "Trkr_RecoInit.C"
#include "Trkr_Reco.C"
#include "Trkr_TpcReadoutInit.C"
#include "Calo_Calib.C"
#include "G4_Global.C"
#include "QA.C"

R__LOAD_LIBRARY(libfun4all.so)
R__LOAD_LIBRARY(libcalotrigger.so)
R__LOAD_LIBRARY(libkfparticle_sphenix.so)
R__LOAD_LIBRARY(libkfparticleqa.so)
R__LOAD_LIBRARY(libtpctrackreco.so)


/*
Hello Dear sPHENIXian! 
So you want to do dielectron analysis...
This is a bare minimum Track-EMCal matched macro that should get you a photon conversion sample.
You should be able to reconstruct most dielectron resonances using this structure. 
Got questions? Message/email me! badesayki@lanl.gov
Happy hunting ;)
*/

// EMCal projection radius. This must be the same for the track projection and for KFParticle.
static constexpr float cemc_proj_radius = 102.9;

// Maximum e+e- invariant mass window.
static constexpr float max_mass = 0.05;

void reconstruct_ee_mass(const char* outputfile)
{
  auto se = Fun4AllServer::instance();
  auto kfparticle = new KFParticle_sPHENIX("kfp_ee_reco");

  kfparticle->setDecayDescriptor("[gamma -> e^+ e^-]cc");
  kfparticle->setOutputName(outputfile);

  kfparticle->saveDST(true);
  kfparticle->setContainerName("kfp_ee_reco");
  kfparticle->allowZeroMassTracks();
  kfparticle->constrainToPrimaryVertex();
  kfparticle->getDetectorInfo(true);
  kfparticle->get_dEdx_info(true);
  kfparticle->getCaloInfo(true);
  kfparticle->getTriggerInfo(true);

  // tracks
  kfparticle->bunchCrossingZeroOnly(true);
  kfparticle->setMinimumTrackPT(0.2);
  kfparticle->setMaximumTrackchi2nDOF(300.);
  kfparticle->setMinMVTXhits(0);
  kfparticle->setMinINTThits(0);
  kfparticle->setMinTPChits(25);

  // track-EMCal matching (you can get photon conversion candidates without an EMCal match, but we will require matches for this exercise)
  kfparticle->set_emcal_radius_user(cemc_proj_radius);
  kfparticle->set_dphi_cut_low(-0.02);  // rad
  kfparticle->set_dphi_cut_high(0.09);  // rad
  kfparticle->set_dz_cut_low(-5);       // cm
  kfparticle->set_dz_cut_high(5);       // cm
  kfparticle->requireTrackEMCalMatch(true);

  // pair and vertex setters
  kfparticle->setDecayLengthRange(0., FLT_MAX);
  kfparticle->setMaximumVertexchi2nDOF(FLT_MAX);
  kfparticle->setMaximumDaughterDCA_XY(100);
  kfparticle->setMaximumMass(max_mass);
  kfparticle->setMaximumMotherVertexVolume(0.1);

  se->registerSubsystem(kfparticle);

  auto kfpqa = new QAKFParticle("QAKFParticle_gamma", "gamma", 0.0, 0.1);
  kfpqa->setKFParticleNodeName("kfp_ee_reco");
  se->registerSubsystem(kfpqa);
}


/*
Here is where I interject with some suggestions:
  1) I recommend submitting ~10k-20k tracking events per job. 
  2) Please be responsible with your condor submissions. Test one job, learn the amount of memory needed, and submit accordingly. 
  3) This tracking file path only applies to productions including and after ana585.
*/
int Fun4All_PhotoConversionReco_BLS(
  const int nEvents = 0, 
  const int nSkipEvents = 0,
  const char* tag_calo_clusters = "pro001_pcdb001_v001",
  const char* tag_tracks = "ana585_2026p006_v001",
  const int runnumber = 79516,
  const int first_segment = 0,
  const char* outputFile = "./KFP-00079516-00000.root",
  const char* qaFile = "./QA-00079516-00000.root"
  )
{
  // one calorimeter segment covers 100 tracking segments (ie, 100k events vs 1k events)
  const int calo_segment = first_segment / 100;

  // number of tracking segments read per job. Meant to decrease the number of jobs.
  const int n_segments = 100;

  // run range of the production directory
  const int range_begin = int(runnumber / 100) * 100;
  const int range_end = int(runnumber / 100 + 1) * 100;

  std::vector<std::string> inputFiles_tracks;
  for (int segment = first_segment; segment < first_segment + n_segments; ++segment)
  {
    const auto filename = Form( "/sphenix/lustre01/sphnxpro/production/run3pp/physics/%s/DST_TRKR_TRACKS/%i/DST_TRKR_TRACKS_run3pp_%s-%08i-%05i.root",
    tag_tracks, runnumber,
    tag_tracks, runnumber, segment );
    inputFiles_tracks.push_back(filename);
  }

  const std::string inputFile_calo = Form("/sphenix/lustre01/sphnxpro/production/run3pp/physics/%s/DST_CALOFITTING/run_%08i_%08i/DST_CALOFITTING_run3pp_%s-%08i-%05i.root",
    tag_calo_clusters, range_begin, range_end,
    tag_calo_clusters, runnumber, calo_segment);

  std::cout << "Fun4All_PhotoConversionReco_BLS - runnumber: " << runnumber << std::endl;
  std::cout << "Fun4All_PhotoConversionReco_BLS - tracking segments: " << first_segment
            << " .. " << first_segment + n_segments - 1 << ", calo_segment: " << calo_segment << std::endl;
  std::cout << "Fun4All_PhotoConversionReco_BLS - inputFile_calo: " << inputFile_calo << std::endl;
  std::cout << "Fun4All_PhotoConversionReco_BLS - outputFile: " << outputFile << std::endl;

  TRACKING::streaming_mode = true;

  // condition database
  Enable::CDB = true;

  auto rc = recoConsts::instance();
  rc->set_IntFlag("RUNNUMBER", runnumber);
  rc->set_IntFlag("RUNSEGMENT", first_segment);
  rc->set_StringFlag("CDB_GLOBALTAG", "newcdbtag");
  rc->set_uint64Flag("TIMESTAMP", runnumber);

  TpcReadoutInit(runnumber);

  auto se = Fun4AllServer::instance();

  // tracking geometry
  std::string geofile = CDBInterface::instance()->getUrl("Tracking_Geometry");
  std::cout << "Fun4All_PhotoConversionReco_BLS - geofile: " << geofile << std::endl;

  auto ingeo = new Fun4AllRunNodeInputManager("GeoIn");
  ingeo->AddFile(geofile);
  se->registerInputManager(ingeo);


  G4TPC::REJECT_LASER_EVENTS = true;

  TRACKING::tpc_zero_supp = true;

  G4MAGNET::magfield_rescale = 1;
  TrackingInit();

  // input managers
  {
    auto in = new Fun4AllDstInputManager("DST_tracks_in");
    for (const auto& f : inputFiles_tracks)
    {
      in->AddFile(f);
    }
    se->registerInputManager(in);
  }

  {
    auto in = new Fun4AllDstInputManager("DST_calo_in");
    in->fileopen(inputFile_calo);
    se->registerInputManager(in);
  }

  // calo reco
  Process_Calo_Calib();
  Global_Reco();

  //this is where you create a projected track state at EMCal radius
  auto projection = new PHActsTrackProjection("CaloProjection");
  projection->setLayerRadius(SvtxTrack::CEMC, cemc_proj_radius);
  se->registerSubsystem(projection);

  // KFParticle
  se->registerSubsystem(new TriggerRunInfoReco);
  reconstruct_ee_mass(outputFile);

  if (nSkipEvents > 0)
  { se->skip(nSkipEvents); }

  se->run(nEvents);

  se->End();
  se->PrintTimer();

  QA_Output(qaFile);

  std::cout << "All done" << std::endl;
  delete se;
  gSystem->Exit(0);
  return 0;
}