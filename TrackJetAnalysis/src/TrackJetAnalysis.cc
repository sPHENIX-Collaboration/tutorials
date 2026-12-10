#include "TrackJetAnalysis.h"

#include <calobase/TowerInfo.h>
#include <calobase/TowerInfoContainer.h>

#include <calotrigger/TriggerAnalyzer.h>

#include <fun4all/Fun4AllReturnCodes.h>
#include <fun4all/PHTFileServer.h>

#include <globalvertex/MbdVertex.h>
#include <globalvertex/MbdVertexMap.h>
#include <globalvertex/SvtxVertex.h>
#include <globalvertex/SvtxVertexMap.h>

#include <jetbase/Jet.h>
#include <jetbase/JetContainer.h>

#include <phool/PHCompositeNode.h>
#include <phool/getClass.h>

#include <trackbase/TrkrDefs.h>

#include <trackbase_historic/SvtxTrack.h>
#include <trackbase_historic/SvtxTrackMap.h>
#include <trackbase_historic/SvtxTrack_v5.h>
#include <trackbase_historic/TrackAnalysisUtils.h>
#include <trackbase_historic/TrackSeed.h>
#include <trackbase_historic/TrackSeedContainer.h>

#include <TH1.h>
#include <TH2.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <set>

namespace
{
  double dphi(double a, double b)
  {
    double d = a - b;
    while (d > M_PI) d -= 2 * M_PI;
    while (d <= -M_PI) d += 2 * M_PI;
    return d;
  }

  // number of common entries of two sorted vectors
  int nShared(const std::vector<uint64_t> &a, const std::vector<uint64_t> &b)
  {
    int n = 0;
    size_t i = 0, k = 0;
    while (i < a.size() && k < b.size())
    {
      if (a[i] < b[k])
        i++;
      else if (b[k] < a[i])
        k++;
      else
      {
        n++;
        i++;
        k++;
      }
    }
    return n;
  }
}  // namespace

TrackJetAnalysis::TrackJetAnalysis(const std::string &name, const std::string &outfile)
  : SubsysReco(name)
  , m_outfile(outfile)
{
}

TrackJetAnalysis::~TrackJetAnalysis()
{
  delete m_trig;
}

int TrackJetAnalysis::Init(PHCompositeNode * /*topNode*/)
{
  m_trig = new TriggerAnalyzer();
  m_trig->UseEmulator(false);

  // the output file goes through PHTFileServer, so that other modules (here MetaDataTreeWriter, which adds the
  // job's provenance tree) can write into the same file; the histograms below are created in it
  PHTFileServer::open(m_outfile, "RECREATE");
  PHTFileServer::cd(m_outfile);
  const int nb = m_calEdges.size() - 1;
  const double *eb = m_calEdges.data();

  h_evtCutflow = new TH1D("h_evtCutflow", "events;;events", 5, -0.5, 4.5);
  for (const auto &[b, l] : std::vector<std::pair<int, const char *>>{{1, "all"}, {2, "trigger"}, {3, "|z_{MBD}| < 10"}, {4, "|z_{vtx}| < 10"}, {5, "#geq 1 selected jet"}})
    h_evtCutflow->GetXaxis()->SetBinLabel(b, l);
  h_trkCutflow = new TH1D("h_trkCutflow", "tracks in events with a selected vertex;;tracks", 11, -0.5, 10.5);
  for (const auto &[b, l] : std::vector<std::pair<int, const char *>>{{1, "all"}, {2, "crossing 0"}, {3, "in vertex"}, {4, "DCA"}, {5, "n_{INTT}"}, {6, "n_{MVTX}"}, {7, "n_{TPC}"}, {8, "quality"}, {9, "p_{T}"}, {10, "|#eta| < 1.1"}, {11, "Si cleanup (if on)"}})
    h_trkCutflow->GetXaxis()->SetBinLabel(b, l);
  h_jetCutflow = new TH1D("h_jetCutflow", "raw jets in events with a selected vertex;;jets", 5, -0.5, 4.5);
  for (const auto &[b, l] : std::vector<std::pair<int, const char *>>{{1, "all"}, {2, "raw p_{T}, #eta"}, {3, "calo fractions"}, {4, "calibrated jet found"}, {5, "#geq 1 track (p_{T} #leq p_{T}^{jet})"}})
    h_jetCutflow->GetXaxis()->SetBinLabel(b, l);

  h_zMbd = new TH1D("h_zMbd", "triggered events;z_{MBD} [cm];events", 200, -100, 100);
  h_zVtx = new TH1D("h_zVtx", "events with |z_{MBD}| < 10;z of the busiest crossing-0 vertex [cm];events", 200, -100, 100);
  h_dzVtxMbd = new TH1D("h_dzVtxMbd", "selected events;z_{vtx} - z_{MBD} [cm];events", 200, -20, 20);
  h_nVtx0 = new TH1D("h_nVtx0", "events with |z_{MBD}| < 10;crossing-0 track vertices;events", 20, -0.5, 19.5);
  h_trkPt = new TH1D("h_trkPt", "selected tracks;p_{T} [GeV];tracks", 100, 0, 20);
  h_trkEtaPhi = new TH2D("h_trkEtaPhi", "selected tracks;#eta;#phi", 48, -1.2, 1.2, 64, -M_PI, M_PI);

  h_jetFrac = new TH2D("h_jetFrac", "raw jets passing p_{T} and #eta;f_{OHCal};f_{EMCal}", 44, -0.05, 1.05, 44, -0.05, 1.05);
  h_jetPtRaw = new TH1D("h_jetPtRaw", "selected jets;raw p_{T} [GeV];jets", 60, 0, 60);
  h_jetPtCal = new TH1D("h_jetPtCal", "selected jets;calibrated p_{T} [GeV];jets", 80, 0, 80);
  h_jetCalVsRaw = new TH2D("h_jetCalVsRaw", "selected jets;raw p_{T} [GeV];calibrated p_{T} [GeV]", 60, 0, 60, 80, 0, 80);
  h_jetEtaPhi = new TH2D("h_jetEtaPhi", "selected jets;#eta;#phi", 28, -0.7, 0.7, 64, -M_PI, M_PI);
  h_nJet = new TH1D("h_nJet", "selected jets;calibrated p_{T} [GeV];jets", nb, eb);
  h_nTrkInJet = new TH2D("h_nTrkInJet", "selected jets;calibrated p_{T} [GeV];selected tracks in the cone", nb, eb, 40, -0.5, 39.5);
  h_chFrac = new TH2D("h_chFrac", "selected jets;calibrated p_{T} [GeV];#Sigma p_{T}^{trk} / p_{T}^{jet}", nb, eb, 60, 0, 1.5);

  const char *tag[2] = {"", "_perp"};
  const char *what[2] = {"tracks in the jet cone", "tracks in the perpendicular cones (#times 1/2)"};
  for (int c = 0; c < 2; c++)
  {
    h_z[c] = new TH2D(Form("h_z%s", tag[c]), Form("%s;calibrated jet p_{T} [GeV];z = #vec{p}_{trk}#upoint#vec{p}_{jet} / |#vec{p}_{jet}|^{2}", what[c]), nb, eb, 60, 0, 1.2);
    h_xi[c] = new TH2D(Form("h_xi%s", tag[c]), Form("%s;calibrated jet p_{T} [GeV];#xi = ln(1/z)", what[c]), nb, eb, 50, 0, 5);
    h_rho[c] = new TH2D(Form("h_rho%s", tag[c]), Form("%s, weight p_{T}^{trk}/p_{T}^{jet};calibrated jet p_{T} [GeV];r", what[c]), nb, eb, 8, 0, 0.4);
    h_trkPtJet[c] = new TH2D(Form("h_trkPtJet%s", tag[c]), Form("%s;calibrated jet p_{T} [GeV];track p_{T} [GeV]", what[c]), nb, eb, 100, 0, 20);
  }
  return Fun4AllReturnCodes::EVENT_OK;
}

void TrackJetAnalysis::countClusters(SvtxTrack *track, int &nMvtx, int &nIntt, int &nTpc)
{
  nMvtx = nIntt = nTpc = 0;
  // production tracks are SvtxTrack_v5, which store the cluster counts
  if (auto *v5 = dynamic_cast<SvtxTrack_v5 *>(track))
  {
    nMvtx = v5->get_nmvtx_clusters();
    nIntt = v5->get_nintt_clusters();
    nTpc = v5->get_ntpc_clusters();
    return;
  }
  for (TrackSeed *seed : {track->get_silicon_seed(), track->get_tpc_seed()})
  {
    if (!seed) continue;
    for (auto it = seed->begin_cluster_keys(); it != seed->end_cluster_keys(); ++it)
    {
      const auto id = TrkrDefs::getTrkrId(*it);
      if (id == TrkrDefs::mvtxId) nMvtx++;
      if (id == TrkrDefs::inttId) nIntt++;
      if (id == TrkrDefs::tpcId) nTpc++;
    }
  }
}

int TrackJetAnalysis::jetBin(double calPt) const
{
  for (size_t b = 0; b + 1 < m_calEdges.size(); b++)
    if (calPt >= m_calEdges[b] && calPt < m_calEdges[b + 1]) return b;
  return -1;
}

int TrackJetAnalysis::process_event(PHCompositeNode *topNode)
{
  auto *trackmap = findNode::getClass<SvtxTrackMap>(topNode, "SvtxTrackMap");
  auto *vertexmap = findNode::getClass<SvtxVertexMap>(topNode, "SvtxVertexMap");
  auto *mbdmap = findNode::getClass<MbdVertexMap>(topNode, "MbdVertexMap");
  auto *rawJets = findNode::getClass<JetContainer>(topNode, m_rawJetNode);
  auto *calJets = findNode::getClass<JetContainer>(topNode, m_calJetNode);
  auto *siSeeds = findNode::getClass<TrackSeedContainer>(topNode, "SiliconTrackSeedContainer");
  auto *towEM = findNode::getClass<TowerInfoContainer>(topNode, "TOWERINFO_CALIB_CEMC_RETOWER");
  auto *towIH = findNode::getClass<TowerInfoContainer>(topNode, "TOWERINFO_CALIB_HCALIN");
  auto *towOH = findNode::getClass<TowerInfoContainer>(topNode, "TOWERINFO_CALIB_HCALOUT");
  if (!trackmap || !vertexmap || !mbdmap || !rawJets || !calJets || !towEM || !towIH || !towOH)
  {
    std::cout << Name() << ": missing input node (tracks, vertices, MBD vertex, raw/calibrated jets or calibrated towers). Aborting run" << std::endl;
    return Fun4AllReturnCodes::ABORTRUN;
  }
  if (!siSeeds && m_doSiClean && !m_warned)
  {
    std::cout << Name() << ": no SiliconTrackSeedContainer, the silicon-sharing cleanup only merges tracks with the same seed id" << std::endl;
    m_warned = true;
  }

  // ---------------- event selection
  h_evtCutflow->Fill(0);
  if (!m_triggers.empty())
  {
    m_trig->decodeTriggers(topNode);
    bool fired = false;
    for (const auto &t : m_triggers) fired = fired || m_trig->didTriggerFire(t);
    if (!fired) return Fun4AllReturnCodes::EVENT_OK;
  }
  h_evtCutflow->Fill(1);

  const MbdVertex *mbd = nullptr;
  for (const auto &[key, v] : *mbdmap)
    if (v && v->get_beam_crossing() == 0 && std::isfinite(v->get_z()))
    {
      mbd = v;
      break;
    }
  if (!mbd) return Fun4AllReturnCodes::EVENT_OK;
  const double zMbd = mbd->get_z();
  h_zMbd->Fill(zMbd);
  if (std::abs(zMbd) >= m_mbdZCut) return Fun4AllReturnCodes::EVENT_OK;
  h_evtCutflow->Fill(2);

  // highest-occupancy crossing-0 track vertex
  const SvtxVertex *pv = nullptr;
  int nVtx0 = 0;
  for (const auto &[key, v] : *vertexmap)
  {
    if (!v || v->get_beam_crossing() != 0 || !std::isfinite(v->get_z())) continue;
    nVtx0++;
    if (!pv || v->size_tracks() > pv->size_tracks()) pv = v;
  }
  h_nVtx0->Fill(nVtx0);
  if (!pv || pv->size_tracks() == 0) return Fun4AllReturnCodes::EVENT_OK;
  const double zVtx = pv->get_z();
  h_zVtx->Fill(zVtx);
  if (std::abs(zVtx) >= m_vtxZCut) return Fun4AllReturnCodes::EVENT_OK;
  h_evtCutflow->Fill(3);
  h_dzVtxMbd->Fill(zVtx - zMbd);
  Acts::Vector3 vpos(pv->get_x(), pv->get_y(), pv->get_z());
  // track-vertex association by the vertex's own track list (SvtxTrack::get_vertex_id() is reset to 0 by
  // GlobalVertexReco with the MBD vertex, so it cannot be used after that module)
  const std::set<unsigned int> inVtx(pv->begin_tracks(), pv->end_tracks());

  // ---------------- track selection
  std::vector<Trk> trks;
  for (const auto &[key, track] : *trackmap)
  {
    if (!track) continue;
    const double px = track->get_px(), py = track->get_py(), pz = track->get_pz();
    const double pt = std::hypot(px, py);
    if (!std::isfinite(pt) || pt <= 0) continue;
    h_trkCutflow->Fill(0);
    if (track->get_crossing() != 0) continue;
    h_trkCutflow->Fill(1);
    if (!inVtx.count(key)) continue;
    h_trkCutflow->Fill(2);
    const auto dca = TrackAnalysisUtils::get_dca(track, vpos);
    if (std::abs(dca.first.first) > m_dcaXYCut || std::abs(dca.second.first) > m_dcaZCut) continue;
    h_trkCutflow->Fill(3);
    int nMvtx = 0, nIntt = 0, nTpc = 0;
    countClusters(track, nMvtx, nIntt, nTpc);
    if (nIntt < m_minIntt) continue;
    h_trkCutflow->Fill(4);
    if (nMvtx < m_minMvtx) continue;
    h_trkCutflow->Fill(5);
    if (nTpc < m_minTpc) continue;
    h_trkCutflow->Fill(6);
    const float quality = track->get_quality();
    if (!(quality < m_qualityCut)) continue;  // NaN fails
    h_trkCutflow->Fill(7);
    if (!(pt > m_trkPtMin)) continue;
    h_trkCutflow->Fill(8);
    if (!(std::abs(std::asinh(pz / pt)) < m_trkEtaMax)) continue;
    h_trkCutflow->Fill(9);

    Trk t;
    t.pt = pt;
    t.eta = std::asinh(pz / pt);
    t.phi = std::atan2(py, px);
    t.z0 = track->get_z();
    t.px = px;
    t.py = py;
    t.pz = pz;
    t.quality = quality;
    t.charge = track->get_charge();
    // the seed pointers are not restored from the DST: look the silicon seed up by its index
    // (a missing seed in that slot means no silicon seed)
    const unsigned int sid = track->get_silicon_seed_id();
    if (const TrackSeed *ss = siSeeds && sid < siSeeds->size() ? siSeeds->get(sid) : nullptr)
    {
      t.siId = sid;
      for (auto ck = ss->begin_cluster_keys(); ck != ss->end_cluster_keys(); ++ck) t.siKeys.push_back(*ck);
      std::sort(t.siKeys.begin(), t.siKeys.end());
    }
    trks.push_back(std::move(t));
  }

  // silicon-sharing cleanup: union-find groups of tracks whose silicon seeds are the same or share >= m_siShareMin
  // clusters; only the lowest chi2/ndf track of each group is kept
  if (m_doSiClean)
  {
    const int n = trks.size();
    std::vector<int> par(n);
    for (int i = 0; i < n; i++) par[i] = i;
    std::function<int(int)> root = [&](int x) { return par[x] == x ? x : (par[x] = root(par[x])); };
    for (int i = 0; i < n; i++)
      for (int k = i + 1; k < n; k++)
      {
        const bool sameSeed = trks[i].siId != UINT32_MAX && trks[i].siId == trks[k].siId;
        if (sameSeed || nShared(trks[i].siKeys, trks[k].siKeys) >= m_siShareMin) par[root(i)] = root(k);
      }
    std::map<int, int> best;  // group root -> best track
    for (int i = 0; i < n; i++)
    {
      auto [it, isNew] = best.emplace(root(i), i);
      if (!isNew && trks[i].quality < trks[it->second].quality) it->second = i;
    }
    for (int i = 0; i < n; i++) trks[i].keep = best[root(i)] == i;
  }
  std::vector<const Trk *> good;
  for (const auto &t : trks)
    if (t.keep)
    {
      good.push_back(&t);
      h_trkCutflow->Fill(10);
      h_trkPt->Fill(t.pt);
      h_trkEtaPhi->Fill(t.eta, t.phi);
    }

  // ---------------- jets: select on the raw jet, analyze the calibrated one
  std::map<unsigned int, Jet *> calById;  // JetCalib keeps the raw jet's id
  for (auto *j : *calJets)
    if (j) calById[j->get_id()] = j;

  bool anyJet = false;
  for (auto *raw : *rawJets)
  {
    if (!raw) continue;
    h_jetCutflow->Fill(0);
    if (!(raw->get_pt() > m_rawPtMin) || !(std::abs(raw->get_eta()) < m_jetEtaMax)) continue;
    h_jetCutflow->Fill(1);

    // calorimeter fractions from the raw jet's constituent towers
    double eEM = 0, eIH = 0, eOH = 0;
    for (const auto &comp : raw->get_comp_vec())
    {
      TowerInfo *tw = nullptr;
      if (comp.first == Jet::CEMC_TOWERINFO_RETOWER) tw = towEM->get_tower_at_channel(comp.second);
      if (comp.first == Jet::HCALIN_TOWERINFO) tw = towIH->get_tower_at_channel(comp.second);
      if (comp.first == Jet::HCALOUT_TOWERINFO) tw = towOH->get_tower_at_channel(comp.second);
      if (!tw) continue;
      if (comp.first == Jet::CEMC_TOWERINFO_RETOWER) eEM += tw->get_energy();
      if (comp.first == Jet::HCALIN_TOWERINFO) eIH += tw->get_energy();
      if (comp.first == Jet::HCALOUT_TOWERINFO) eOH += tw->get_energy();
    }
    if (!(raw->get_e() > 0)) continue;
    const double fEM = eEM / raw->get_e(), fIH = eIH / raw->get_e(), fOH = eOH / raw->get_e();
    h_jetFrac->Fill(fOH, fEM);
    if ((m_ohMin >= 0 && !(fOH > m_ohMin)) || (m_ohMax >= 0 && !(fOH < m_ohMax)) || (m_ihMax >= 0 && !(fIH < m_ihMax)) ||
        (m_emMin >= 0 && !(fEM > m_emMin)) || (m_emMax >= 0 && !(fEM < m_emMax)))
      continue;
    h_jetCutflow->Fill(2);

    // detector eta of a track at the jet's calorimeter-weighted radius [m] (EMCal 1.0, IHCal 1.27, OHCal 2.25);
    // the jet eta is relative to the MBD vertex, which the jets were built with
    const double fs = fEM + fIH + fOH > 0 ? fEM + fIH + fOH : 1;
    const double Rj = (fEM * 1.0 + fIH * 1.27 + fOH * 2.25) / fs;
    auto etaDet = [&](const Trk &t) { return std::asinh((t.z0 / 100.0 + Rj * std::sinh(t.eta) - zMbd / 100.0) / Rj); };
    const double jEta = raw->get_eta(), jPhi = raw->get_phi();

    // the calibrated jet (same id): its pT bins the jet and sets the track pT <= jet pT limit
    const auto itc = calById.find(raw->get_id());
    if (itc == calById.end()) continue;
    h_jetCutflow->Fill(3);
    const Jet *cal = itc->second;
    const double calPt = cal->get_pt();
    const double trkPtMax = m_maxPtFrac >= 0 ? m_maxPtFrac * calPt : 1e30;

    std::vector<std::pair<const Trk *, double>> cone;  // track, distance to the axis
    std::vector<std::pair<const Trk *, double>> perp;
    for (const Trk *t : good)
    {
      if (t->pt > trkPtMax) continue;
      const double de = etaDet(*t) - jEta;
      const double d = std::hypot(de, dphi(t->phi, jPhi));
      if (d < m_coneR) cone.emplace_back(t, d);
      for (double s : {-M_PI / 2, M_PI / 2})
      {
        const double dp = std::hypot(de, dphi(t->phi, jPhi + s));
        if (dp < m_coneR) perp.emplace_back(t, dp);
      }
    }
    if ((int) cone.size() < m_minTrkInJet) continue;
    h_jetCutflow->Fill(4);
    anyJet = true;
    h_jetPtRaw->Fill(raw->get_pt());
    h_jetPtCal->Fill(calPt);
    h_jetCalVsRaw->Fill(raw->get_pt(), calPt);
    h_jetEtaPhi->Fill(cal->get_eta(), cal->get_phi());
    h_nJet->Fill(calPt);

    // calibrated jet momentum along the (raw = calibrated) axis
    const double jpx = calPt * std::cos(cal->get_phi()), jpy = calPt * std::sin(cal->get_phi()), jpz = calPt * std::sinh(cal->get_eta());
    const double jp2 = jpx * jpx + jpy * jpy + jpz * jpz;
    // the perpendicular cones: same jet momentum magnitude, rotated by +-pi/2 in phi
    auto fill = [&](int c, const Trk &t, double r, double rotPhi, double w)
    {
      const double ax = calPt * std::cos(cal->get_phi() + rotPhi), ay = calPt * std::sin(cal->get_phi() + rotPhi);
      const double z = (t.px * ax + t.py * ay + t.pz * jpz) / jp2;
      h_z[c]->Fill(calPt, z, w);
      if (z > 0) h_xi[c]->Fill(calPt, std::log(1 / z), w);
      h_rho[c]->Fill(calPt, r, w * t.pt / calPt);
      h_trkPtJet[c]->Fill(calPt, t.pt, w);
    };
    double sumPt = 0;
    for (const auto &[t, r] : cone)
    {
      sumPt += t->pt;
      fill(0, *t, r, 0, 1);
    }
    for (const auto &[t, r] : perp)
    {
      // which perpendicular cone: the one the track's phi is closer to
      const double rot = dphi(t->phi, jPhi) > 0 ? M_PI / 2 : -M_PI / 2;
      fill(1, *t, r, rot, 0.5);  // two cones per jet -> weight 1/2 = UE per one cone
    }
    h_nTrkInJet->Fill(calPt, cone.size());
    h_chFrac->Fill(calPt, sumPt / calPt);
  }
  if (anyJet) h_evtCutflow->Fill(4);
  return Fun4AllReturnCodes::EVENT_OK;
}

int TrackJetAnalysis::End(PHCompositeNode * /*topNode*/)
{
  std::cout << Name() << ": events all / trigger / MBD z / vertex z / with jet = ";
  for (int b = 1; b <= 5; b++) std::cout << h_evtCutflow->GetBinContent(b) << (b < 5 ? " / " : "");
  std::cout << ", selected jets " << h_nJet->GetEntries() << " -> " << m_outfile << std::endl;
  // the file is written and closed by whichever module sharing it calls PHTFileServer::write() last
  PHTFileServer::cd(m_outfile);
  PHTFileServer::write(m_outfile);
  return Fun4AllReturnCodes::EVENT_OK;
}
