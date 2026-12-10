// Draw the TrackJetAnalysis output: cut flows, jets, and per calibrated-jet-pT bin the charged-track
// fragmentation function (z and xi) and jet shape, each with the perpendicular-cone underlying-event estimate
// subtracted.
//   root -l -b -q 'plotTrackJet.C("../trackJetAnalysis.root", "trackJet_plots.pdf")'
// (optional third argument: prefix for one PNG per page)
// The first page summarizes the provenance tree that MetaDataTreeWriter put in the file (one entry per job, also after
// hadd): CDB global tag, timestamps, input files, and whether all jobs used the same CDB payloads.
// Normalizations (N_jet = selected jets in the bin):
//   D(z)   = 1/N_jet dN_trk/dz        D(xi) = 1/N_jet dN_trk/dxi
//   rho(r) = 1/N_jet 1/dr sum pT_trk/pT_jet      (charged-only, not corrected for tracking efficiency)
// The perpendicular-cone histograms already carry weight 1/2 per track, i.e. they are per jet per one cone.
// PYTHIA8 (Detroit tune) particle-level predictions from pythia/pythia8_trackJet.root (made with
// pythia/build_and_run.sh) are overlaid when that file exists: same definitions, binned in particle-level jet pT,
// charged particles pT > 0.5 GeV for the tracks, UE subtracted in the same way. The data are uncorrected
// (no tracking efficiency, no unfolding), so the comparison is qualitative.
#include <metadata/MetaDataTree.h>

#include <TCanvas.h>
#include <TPaveText.h>
#include <TTree.h>
#include <TFile.h>
#include <TH1.h>
#include <TH2.h>
#include <TLegend.h>
#include <TLatex.h>
#include <TStyle.h>
#include <TSystem.h>

#include <iostream>

#include <set>
#include <string>
#include <vector>

R__LOAD_LIBRARY(libmetadata.so)

namespace
{
  // projection of bin b (1-based) of x, divided by N_jet and the y bin width
  TH1D *perJet(TH2 *h, int b, double nJet, const char *name)
  {
    TH1D *p = h->ProjectionY(name, b, b, "e");
    if (nJet > 0) p->Scale(1.0 / nJet, "width");
    return p;
  }
  void style(TH1 *h, int col, int mk)
  {
    h->SetLineColor(col);
    h->SetMarkerColor(col);
    h->SetMarkerStyle(mk);
    h->SetMarkerSize(0.9);
  }
}  // namespace

void plotTrackJet(const std::string &in = "../trackJetAnalysis.root", const std::string &pdf = "trackJet_plots.pdf", const std::string &pngPrefix = "",
                  const std::string &pythiaFile = "../pythia/pythia8_trackJet.root")
{
  gStyle->SetOptStat(0);
  TFile *f = TFile::Open(in.c_str());
  if (!f || f->IsZombie()) return;
  TFile *fp = pythiaFile.empty() || gSystem->AccessPathName(pythiaFile.c_str()) ? nullptr : TFile::Open(pythiaFile.c_str());
  if (!fp) std::cout << "no PYTHIA8 file " << pythiaFile << ", drawing data only" << std::endl;
  // UE-subtracted PYTHIA8 distribution of observable h in jet-pT bin b, per jet (nullptr without the file)
  auto pythia = [&](const char *h, int b) -> TH1D *
  {
    if (!fp) return nullptr;
    const double nJ = ((TH1 *) fp->Get("h_nJet"))->GetBinContent(b);
    TH1D *d = perJet((TH2 *) fp->Get(h), b, nJ, Form("py_%s_%d", h, b));
    d->Add(perJet((TH2 *) fp->Get((std::string(h) + "_perp").c_str()), b, nJ, Form("py_%s_perp_%d", h, b)), -1);
    d->SetLineColor(kRed + 1);
    d->SetLineWidth(2);
    d->SetFillColorAlpha(kRed - 7, 0.5);
    d->SetMarkerSize(0);
    return d;
  };
  auto get1 = [&](const char *n) { return (TH1 *) f->Get(n); };
  auto get2 = [&](const char *n) { return (TH2 *) f->Get(n); };
  TH1 *hN = get1("h_nJet");
  const int nb = hN->GetNbinsX();
  const int cols[] = {kBlack, kRed + 1, kBlue + 1, kGreen + 2, kMagenta + 1, kOrange + 7};

  TCanvas *c = new TCanvas("c", "", 1200, 800);
  c->Print((pdf + "[").c_str());
  int page = 0;
  // each page also as <pngPrefix>_<n>.png when pngPrefix is given
  auto print = [&]()
  {
    c->Print(pdf.c_str());
    if (!pngPrefix.empty()) c->Print(Form("%s_%d.png", pngPrefix.c_str(), ++page));
  };

  // ---- provenance (MetaDataTreeWriter): what produced this file
  {
    c->Clear();
    TPaveText pt(0.05, 0.05, 0.95, 0.95, "NDC");
    pt.SetFillColor(0);
    pt.SetBorderSize(0);
    pt.SetTextAlign(12);
    pt.SetTextFont(42);
    pt.SetTextSize(0.028);
    TTree *prov = (TTree *) f->Get("provenance");
    if (!prov)
      pt.AddText("no provenance tree in this file (made without MetaDataTreeWriter)");
    else
    {
      std::string *tag = nullptr;
      ULong64_t ts = 0;
      std::vector<std::string> *inputs = nullptr;
      prov->SetBranchAddress("cdb_globaltag", &tag);
      prov->SetBranchAddress("cdb_timestamp", &ts);
      prov->SetBranchAddress("input_file", &inputs);
      std::set<std::string> tags, files;
      std::set<ULong64_t> stamps;
      for (Long64_t i = 0; i < prov->GetEntries(); i++)
      {
        prov->GetEntry(i);
        tags.insert(*tag);
        stamps.insert(ts);
        for (const auto &x : *inputs) files.insert(x);
      }
      // payloads per timestamp; a type with more than one payload means the jobs did not all use the same calibration
      MetaDataTree::Payloads payloads;
      MetaDataTree::Read(prov, payloads);
      int nTypes = 0, nConflict = 0;
      for (const auto &[stamp, types] : payloads)
        for (const auto &[type, urls] : types)
        {
          nTypes++;
          if (urls.size() > 1) nConflict++;
        }
      std::string tagList, stampList;
      for (const auto &t : tags) tagList += (tagList.empty() ? "" : ", ") + t;
      for (const auto &t : stamps) stampList += (stampList.empty() ? "" : ", ") + std::to_string(t);
      pt.AddText(Form("#bf{Provenance of %s}", gSystem->BaseName(in.c_str())));
      pt.AddText(Form("jobs (provenance entries): %lld", prov->GetEntries()));
      pt.AddText(Form("CDB global tag: %s", tagList.c_str()));
      pt.AddText(Form("CDB timestamp (run): %s", stampList.c_str()));
      pt.AddText(Form("CDB payload types used: %d, %s", nTypes,
                      nConflict == 0 ? "the same payloads in all jobs" : Form("%d with different payloads between jobs!", nConflict)));
      pt.AddText(Form("input files: %zu", files.size()));
      int shown = 0;
      for (const auto &x : files)
      {
        if (shown++ == 8)
        {
          pt.AddText("  ...");
          break;
        }
        pt.AddText(Form("  %s", gSystem->BaseName(x.c_str())));
      }
      std::cout << "provenance: " << prov->GetEntries() << " job(s), CDB tag " << tagList << ", timestamp(s) " << stampList << ", " << nTypes
                << " payload types, " << nConflict << " inconsistent between jobs" << std::endl;
    }
    pt.Draw();
    print();
  }

  // ---- cut flows and event/jet QA
  c->Clear();
  c->Divide(3, 2);
  const char *qa[] = {"h_evtCutflow", "h_trkCutflow", "h_jetCutflow", "h_zMbd", "h_dzVtxMbd", "h_jetPtCal"};
  for (int i = 0; i < 6; i++)
  {
    c->cd(i + 1);
    if (i < 3 || i == 5) gPad->SetLogy();
    get1(qa[i])->Draw(i < 3 ? "hist text" : "hist");
  }
  print();

  c->Clear();
  c->Divide(3, 2);
  c->cd(1);
  gPad->SetLogz();
  get2("h_jetCalVsRaw")->Draw("colz");
  c->cd(2);
  get2("h_jetFrac")->Draw("colz");
  c->cd(3);
  get2("h_jetEtaPhi")->Draw("colz");
  c->cd(4);
  get2("h_trkEtaPhi")->Draw("colz");
  c->cd(5);
  gPad->SetLogy();
  get1("h_trkPt")->Draw("hist");
  c->cd(6);
  get2("h_nTrkInJet")->Draw("colz");
  print();

  // ---- per jet-pT bin: signal cone, perpendicular cone and the difference
  struct Obs
  {
    const char *h, *title;
    bool logy;
  };
  const std::vector<Obs> obs{{"h_z", "1/N_{jet} dN_{trk}/dz", true},
                             {"h_xi", "1/N_{jet} dN_{trk}/d#xi", false},
                             {"h_rho", "#rho(r) = 1/N_{jet} 1/#deltar #Sigma p_{T}^{trk}/p_{T}^{jet}", true},
                             {"h_trkPtJet", "1/N_{jet} dN_{trk}/dp_{T} [GeV^{-1}]", true}};
  for (const auto &o : obs)
  {
    c->Clear();
    c->Divide((nb + 1) / 2 + ((nb + 1) / 2 == 0), 2);
    TH2 *hs = get2(o.h);
    TH2 *hp = get2((std::string(o.h) + "_perp").c_str());
    for (int b = 1; b <= nb; b++)
    {
      c->cd(b);
      if (o.logy) gPad->SetLogy();
      const double nJet = hN->GetBinContent(b);
      TH1D *s = perJet(hs, b, nJet, Form("%s_s%d", o.h, b));
      TH1D *p = perJet(hp, b, nJet, Form("%s_p%d", o.h, b));
      TH1D *d = (TH1D *) s->Clone(Form("%s_d%d", o.h, b));
      d->Add(p, -1);
      style(s, kGray + 2, 24);
      style(p, kBlue + 1, 25);
      style(d, kBlack, 20);
      d->SetTitle(Form("%.0f < p_{T}^{jet,cal} < %.0f GeV (%.0f jets);%s;%s", hN->GetXaxis()->GetBinLowEdge(b), hN->GetXaxis()->GetBinUpEdge(b), nJet,
                       hs->GetYaxis()->GetTitle(), o.title));
      if (o.logy) d->SetMinimum(std::max(1e-4, 0.3 * p->GetMinimum(1e-9)));
      TH1D *py = pythia(o.h, b);
      if (py) d->SetMaximum(std::max(d->GetMaximum(), py->GetMaximum()) * (o.logy ? 50 : 1.8));  // headroom for the legend
      d->Draw("e");
      if (py)
      {
        py->Draw("e2 same");
        TH1D *pl = (TH1D *) py->Clone(Form("%s_line", py->GetName()));
        pl->SetFillStyle(0);
        pl->Draw("hist same");
      }
      s->Draw("e same");
      p->Draw("e same");
      d->Draw("e same");
      if (b == 1)
      {
        TLegend *l = new TLegend(0.45, 0.66, 0.88, 0.88);
        l->AddEntry(s, "jet cone", "p");
        l->AddEntry(p, "perpendicular cone (UE)", "p");
        l->AddEntry(d, "jet cone #minus UE", "p");
        if (py) l->AddEntry(py, "PYTHIA8 Detroit, particle level", "lf");
        l->Draw();
      }
    }
    print();
  }

  // ---- UE-subtracted distributions of all jet-pT bins overlaid
  c->Clear();
  c->Divide(2, 2);
  for (size_t i = 0; i < obs.size(); i++)
  {
    c->cd(i + 1);
    if (obs[i].logy) gPad->SetLogy();
    TLegend *l = new TLegend(0.55, 0.65, 0.88, 0.88);
    for (int b = 1; b <= nb; b++)
    {
      const double nJet = hN->GetBinContent(b);
      if (nJet < 1) continue;
      TH1D *d = perJet(get2(obs[i].h), b, nJet, Form("%s_all%d", obs[i].h, b));
      d->Add(perJet(get2((std::string(obs[i].h) + "_perp").c_str()), b, nJet, Form("%s_allp%d", obs[i].h, b)), -1);
      style(d, cols[(b - 1) % 6], 20);
      d->SetTitle(Form("jet cone #minus UE;%s;%s", get2(obs[i].h)->GetYaxis()->GetTitle(), obs[i].title));
      d->Draw(b == 1 ? "e" : "e same");
      l->AddEntry(d, Form("%.0f-%.0f GeV", hN->GetXaxis()->GetBinLowEdge(b), hN->GetXaxis()->GetBinUpEdge(b)), "p");
    }
    l->Draw();
  }
  print();
  c->Print((pdf + "]").c_str());
}
