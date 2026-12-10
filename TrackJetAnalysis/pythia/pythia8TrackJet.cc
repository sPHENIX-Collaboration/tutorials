// PYTHIA8 particle-level reference for the track-jet tutorial (drawn by macro/plotTrackJet.C).
//
// p+p at sqrt(s) = 200 GeV, HardQCD:all with the sPHENIX Detroit tune (calibrations/Generators/phpythia8_detroitUE.cfg),
// pTHat > 7 GeV with a pTHat^4 phase-space bias (every histogram is filled with the event weight).
// Particles: final state, with particles of c*tau > 1 cm (K0S, Lambda, Sigma, Xi, Omega) kept stable, as a track with
// |DCA_z| < 0.2 cm cannot come from their decays.
// Jets: anti-kT R = 0.4 from all visible final-state particles (no neutrinos) with |eta| < 1.1; jets with |eta| < 0.7.
// The particle-level jet pT plays the role of the calibrated data jet pT (the JES maps reco jets onto it).
// "Tracks": charged final-state particles with pT > 0.5 GeV and |eta| < 1.1, in the jet when within dR < 0.4 of the
// axis (at particle level the detector eta of the data analysis is just eta). A jet needs >= 1 such track, as in data.
// The observables, perpendicular cones and histogram names/binnings are identical to TrackJetAnalysis.
//
// usage: pythia8TrackJet <nEvents> <seed> <output.root>
#include <Pythia8/Pythia.h>

#include <fastjet/ClusterSequence.hh>

#include <TFile.h>
#include <TH1D.h>
#include <TH2D.h>

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace
{
  double dphi(double a, double b)
  {
    double d = a - b;
    while (d > M_PI) d -= 2 * M_PI;
    while (d <= -M_PI) d += 2 * M_PI;
    return d;
  }
  struct Trk
  {
    double pt, eta, phi, px, py, pz;
  };
}  // namespace

int main(int argc, char **argv)
{
  if (argc < 4)
  {
    std::cout << "usage: " << argv[0] << " <nEvents> <seed> <output.root>" << std::endl;
    return 1;
  }
  const long nEvents = std::stol(argv[1]);
  const int seed = std::stoi(argv[2]);

  Pythia8::Pythia py;
  for (const char *s : {"Beams:idA = 2212", "Beams:idB = 2212", "Beams:eCM = 200.",
                        // Detroit tune
                        "PDF:pSet = 17", "MultipartonInteractions:bProfile = 2", "MultipartonInteractions:ecmRef = 200",
                        "MultipartonInteractions:pT0Ref = 1.40", "MultipartonInteractions:ecmPow = 0.135",
                        "MultipartonInteractions:coreRadius = 0.56", "MultipartonInteractions:coreFraction = 0.78",
                        "ColourReconnection:range = 5.4",
                        // process and phase space
                        "HardQCD:all = on", "PhaseSpace:pTHatMin = 7.", "PhaseSpace:bias2Selection = on",
                        "PhaseSpace:bias2SelectionPow = 4.", "PhaseSpace:bias2SelectionRef = 7.",
                        // primaries: c*tau > 1 cm stable
                        "ParticleDecays:limitTau0 = on", "ParticleDecays:tau0Max = 10.",
                        "Random:setSeed = on", "Next:numberCount = 100000", "Init:showChangedParticleData = off"})
    py.readString(s);
  py.readString("Random:seed = " + std::to_string(seed));
  if (!py.init()) return 1;

  // ---- histograms: same names and binnings as TrackJetAnalysis
  const std::vector<double> edges{10, 15, 20, 30, 50};
  const int nb = edges.size() - 1;
  TFile out(argv[3], "RECREATE");
  TH1::SetDefaultSumw2();
  auto *hN = new TH1D("h_nJet", "PYTHIA8 jets;particle-level jet p_{T} [GeV];jets", nb, edges.data());
  auto *hPt = new TH1D("h_jetPt", "PYTHIA8 jets |#eta| < 0.7, #geq 1 track;particle-level jet p_{T} [GeV];weighted jets (#times bin 3 / bin 2 of h_nEvents / sum w = #sigma)", 80, 0, 80);
  auto *hNtrk = new TH2D("h_nTrkInJet", "PYTHIA8;jet p_{T} [GeV];charged particles in the cone", nb, edges.data(), 40, -0.5, 39.5);
  auto *hCh = new TH2D("h_chFrac", "PYTHIA8;jet p_{T} [GeV];#Sigma p_{T}^{ch} / p_{T}^{jet}", nb, edges.data(), 60, 0, 1.5);
  auto *hNev = new TH1D("h_nEvents", "1 events, 2 sum of weights, 3 sigma_gen [mb] x sum of weights (hadd-safe: sigma = bin 3 / bin 2);;", 3, 0.5, 3.5);
  TH2D *hz[2], *hxi[2], *hrho[2], *htpt[2];
  const char *tag[2] = {"", "_perp"};
  for (int c = 0; c < 2; c++)
  {
    hz[c] = new TH2D(Form("h_z%s", tag[c]), "PYTHIA8;jet p_{T} [GeV];z", nb, edges.data(), 60, 0, 1.2);
    hxi[c] = new TH2D(Form("h_xi%s", tag[c]), "PYTHIA8;jet p_{T} [GeV];#xi", nb, edges.data(), 50, 0, 5);
    hrho[c] = new TH2D(Form("h_rho%s", tag[c]), "PYTHIA8;jet p_{T} [GeV];r", nb, edges.data(), 8, 0, 0.4);
    htpt[c] = new TH2D(Form("h_trkPtJet%s", tag[c]), "PYTHIA8;jet p_{T} [GeV];track p_{T} [GeV]", nb, edges.data(), 100, 0, 20);
  }

  const fastjet::JetDefinition jetDef(fastjet::antikt_algorithm, 0.4);
  for (long iev = 0; iev < nEvents; iev++)
  {
    if (!py.next()) continue;
    const double w = py.info.weight();
    hNev->Fill(1);
    hNev->Fill(2, w);
    std::vector<fastjet::PseudoJet> parts;
    std::vector<Trk> trks;
    for (int i = 0; i < py.event.size(); i++)
    {
      const auto &p = py.event[i];
      if (!p.isFinal() || !p.isVisible()) continue;
      if (std::abs(p.eta()) > 1.1) continue;
      parts.emplace_back(p.px(), p.py(), p.pz(), p.e());
      if (p.isCharged() && p.pT() > 0.5) trks.push_back({p.pT(), p.eta(), p.phi(), p.px(), p.py(), p.pz()});
    }
    fastjet::ClusterSequence cs(parts, jetDef);
    for (const auto &j : fastjet::sorted_by_pt(cs.inclusive_jets(10.0)))
    {
      if (std::abs(j.eta()) >= 0.7) continue;
      const double jpt = j.perp(), jeta = j.eta(), jphi = j.phi_std();
      int nIn = 0;
      double sumPt = 0;
      for (const auto &t : trks)
        if (std::hypot(t.eta - jeta, dphi(t.phi, jphi)) < 0.4)
        {
          nIn++;
          sumPt += t.pt;
        }
      if (nIn < 1) continue;
      hN->Fill(jpt, w);
      hPt->Fill(jpt, w);
      hNtrk->Fill(jpt, nIn, w);
      hCh->Fill(jpt, sumPt / jpt, w);
      const double jpz = jpt * std::sinh(jeta);
      const double jp2 = jpt * jpt + jpz * jpz;
      for (const auto &t : trks)
      {
        const double de = t.eta - jeta;
        // c = 0 jet cone (rotation 0), c = 1 the two perpendicular cones (weight 1/2 each)
        for (int c = 0; c < 2; c++)
          for (double rot : (c == 0 ? std::vector<double>{0} : std::vector<double>{-M_PI / 2, M_PI / 2}))
          {
            const double r = std::hypot(de, dphi(t.phi, jphi + rot));
            if (r >= 0.4) continue;
            const double ww = w * (c == 0 ? 1.0 : 0.5);
            const double z = (t.px * jpt * std::cos(jphi + rot) + t.py * jpt * std::sin(jphi + rot) + t.pz * jpz) / jp2;
            hz[c]->Fill(jpt, z, ww);
            if (z > 0) hxi[c]->Fill(jpt, std::log(1 / z), ww);
            hrho[c]->Fill(jpt, r, ww * t.pt / jpt);
            htpt[c]->Fill(jpt, t.pt, ww);
          }
      }
    }
  }
  py.stat();
  hNev->SetBinContent(3, py.info.sigmaGen() * py.info.weightSum());
  out.Write();
  out.Close();
  return 0;
}
