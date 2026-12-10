// Tell emacs that this is a C++ source
//  -*- C++ -*-.
#ifndef TRACKJETANALYSIS_H
#define TRACKJETANALYSIS_H

// TrackJetAnalysis: tutorial module for a basic track-in-calorimeter-jet analysis in Run 3 p+p data
// (TPC+silicon tracks from SvtxTrackMap, anti-kT R = 0.4 tower jets).
//
// Event selection
//   1. one of the requested GL1 triggers fired (scaled bit; default "Jet 10 GeV + MBD NS >= 1")
//   2. crossing-0 MBD vertex with |z_MBD| < 10 cm
//   3. the crossing-0 SvtxVertex with the most tracks (highest occupancy) has |z_vtx| < 10 cm
// Track selection (the trackCaloQA / trackJetEEC "C0" set, applied in this order)
//   crossing 0, in the selected vertex's track list, |DCA_xy| < 0.5 cm and |DCA_z| < 0.2 cm to that vertex,
//   n_INTT >= 1, n_MVTX >= 2, n_TPC >= 25, quality (chi2/ndf) < 10, pT > 0.5 GeV, |eta| < 1.1;
//   optional (OFF by default, setSiShareCleanup(true)): the silicon-sharing cleanup, in which tracks whose silicon seeds
//   share >= 2 silicon clusters (or are the same seed) are grouped and only the best-quality track of each group is kept
// Jet selection
//   uncalibrated (raw) jet pT > 10 GeV, |eta_jet| < 0.7, calorimeter-fraction cleaning on the raw jet
//   (0.1 < f_OHCal < 0.9, f_IHCal < 0.5, 0.1 < f_EMCal < 0.9), and at least one selected track in the cone.
//   The analysis then uses the calibrated jet (JetCalib output, same jet id as the raw jet). A track is used with a
//   jet (in its cone, its perpendicular cones and the >= 1 track requirement) only if its pT <= the calibrated jet pT.
// Tracks are in a jet when their "detector" eta (where the track reaches the jet's calorimeter-weighted radius,
// starting from the track z0, taken relative to the MBD vertex the jet was built with) is within R = 0.4 of the axis.
//
// Analysis, in bins of calibrated jet pT
//   fragmentation function: z = p_trk . p_jet / |p_jet|^2 and xi = ln(1/z)
//   jet shape: rho(r) = sum over tracks in the annulus [r, r + dr) of pT_trk / pT_jet
//   the same quantities for two perpendicular cones (jet phi +- pi/2, same eta) estimate the underlying event
// Everything is written to one ROOT file of histograms; macro/plotTrackJet.C normalizes and draws them.
// The file is opened through PHTFileServer, so MetaDataTreeWriter (registered with the same file name in the macro)
// adds the job's provenance tree to it: CDB global tag, timestamp, every CDB payload used and every input file.

#include <fun4all/SubsysReco.h>

#include <cstdint>
#include <string>
#include <vector>

class PHCompositeNode;
class TH1D;
class TH2D;
class TriggerAnalyzer;
class SvtxTrack;

class TrackJetAnalysis : public SubsysReco
{
 public:
  explicit TrackJetAnalysis(const std::string &name = "TrackJetAnalysis", const std::string &outfile = "trackJetAnalysis.root");
  ~TrackJetAnalysis() override;

  int Init(PHCompositeNode *topNode) override;
  int process_event(PHCompositeNode *topNode) override;
  int End(PHCompositeNode *topNode) override;

  // ---- configuration (defaults = the tutorial selection)
  // triggers: the event passes when any of them fired; clearTriggers() + no addTrigger = no trigger requirement
  void addTrigger(const std::string &name) { m_triggers.push_back(name); }
  void clearTriggers() { m_triggers.clear(); }
  void setRawJetNode(const std::string &n) { m_rawJetNode = n; }
  void setCalibJetNode(const std::string &n) { m_calJetNode = n; }
  void setMbdVertexCut(float z) { m_mbdZCut = z; }
  void setTrackVertexCut(float z) { m_vtxZCut = z; }
  void setDCACuts(float xy, float z)
  {
    m_dcaXYCut = xy;
    m_dcaZCut = z;
  }
  void setMinClusters(int intt, int mvtx, int tpc)
  {
    m_minIntt = intt;
    m_minMvtx = mvtx;
    m_minTpc = tpc;
  }
  void setQualityCut(float q) { m_qualityCut = q; }
  void setTrackPtMin(float pt) { m_trkPtMin = pt; }
  void setTrackEtaMax(float eta) { m_trkEtaMax = eta; }
  // tracks are used with a jet only if pT_trk <= frac * pT_jet (calibrated); frac < 0 switches the cut off
  void setMaxTrackPtFrac(float frac) { m_maxPtFrac = frac; }
  void setSiShareCleanup(bool on, int minShared = 2)
  {
    m_doSiClean = on;
    m_siShareMin = minShared;
  }
  void setRawJetPtMin(float pt) { m_rawPtMin = pt; }
  void setJetEtaMax(float eta) { m_jetEtaMax = eta; }
  // a value < 0 switches that bound off
  void setJetFracCuts(float ohMin, float ohMax, float ihMax, float emMin, float emMax)
  {
    m_ohMin = ohMin;
    m_ohMax = ohMax;
    m_ihMax = ihMax;
    m_emMin = emMin;
    m_emMax = emMax;
  }
  void setMinTracksInJet(int n) { m_minTrkInJet = n; }
  // calibrated-jet pT bin edges for the per-bin histograms
  void setJetPtBins(const std::vector<double> &edges) { m_calEdges = edges; }

 private:
  struct Trk
  {
    float pt{0}, eta{0}, phi{0}, z0{0}, quality{0};
    double px{0}, py{0}, pz{0};
    int charge{0};
    unsigned int siId{UINT32_MAX};
    std::vector<uint64_t> siKeys;  // sorted silicon cluster keys of the track's silicon seed
    bool keep{true};               // survives the silicon-sharing cleanup
  };

  int jetBin(double calPt) const;
  static void countClusters(SvtxTrack *track, int &nMvtx, int &nIntt, int &nTpc);

  // configuration
  std::string m_outfile;
  std::vector<std::string> m_triggers{"Jet 10 GeV + MBD NS >= 1"};
  std::string m_rawJetNode{"AntiKt_Tower_r04"};
  std::string m_calJetNode{"AntiKt_Tower_r04_calib"};
  float m_mbdZCut{10}, m_vtxZCut{10};
  float m_dcaXYCut{0.5}, m_dcaZCut{0.2};
  int m_minIntt{1}, m_minMvtx{2}, m_minTpc{25};
  float m_qualityCut{10}, m_trkPtMin{0.5}, m_trkEtaMax{1.1}, m_maxPtFrac{1.0};
  bool m_doSiClean{false};
  int m_siShareMin{2};
  float m_rawPtMin{10}, m_jetEtaMax{0.7}, m_coneR{0.4};
  float m_ohMin{0.1}, m_ohMax{0.9}, m_ihMax{0.5}, m_emMin{0.1}, m_emMax{0.9};
  int m_minTrkInJet{1};
  std::vector<double> m_calEdges{10, 15, 20, 30, 50};

  TriggerAnalyzer *m_trig{nullptr};
  bool m_warned{false};

  // output
  TH1D *h_evtCutflow{nullptr};
  TH1D *h_trkCutflow{nullptr};
  TH1D *h_jetCutflow{nullptr};
  TH1D *h_zMbd{nullptr};
  TH1D *h_zVtx{nullptr};
  TH1D *h_dzVtxMbd{nullptr};
  TH1D *h_nVtx0{nullptr};
  TH2D *h_trkEtaPhi{nullptr};
  TH1D *h_trkPt{nullptr};
  TH2D *h_jetFrac{nullptr};
  TH1D *h_jetPtRaw{nullptr};
  TH1D *h_jetPtCal{nullptr};
  TH2D *h_jetCalVsRaw{nullptr};
  TH2D *h_jetEtaPhi{nullptr};
  TH1D *h_nJet{nullptr};        // selected jets per calibrated-pT bin (normalization)
  TH2D *h_nTrkInJet{nullptr};   // x calibrated jet pT, y selected tracks in the cone
  TH2D *h_chFrac{nullptr};      // x calibrated jet pT, y sum pT_trk / pT_jet
  TH2D *h_z[2]{nullptr, nullptr};    // [0 jet cone, 1 perpendicular cones] x calibrated jet pT, y z
  TH2D *h_xi[2]{nullptr, nullptr};   // same, y xi = ln(1/z)
  TH2D *h_rho[2]{nullptr, nullptr};  // same, y r, weight pT_trk / pT_jet
  TH2D *h_trkPtJet[2]{nullptr, nullptr};  // same, y track pT
};

#endif  // TRACKJETANALYSIS_H
