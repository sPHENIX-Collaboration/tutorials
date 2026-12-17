#include <TChain.h>
#include <TFile.h>
#include <TH1F.h>
#include <TH2F.h>

#include <cmath>
#include <iostream>

// input: every file in in_dir matching in_glob is chained together
static const char* in_dir  = ".";
static const char* in_glob = "KFP-Conv-00079516*.root";

// selection
static const double zvtx_max = 10.0;   // |primary vertex z| [cm]
static const double pT_min   = 0.2;    // daughter pT [GeV]

//These two form the opening angle
static const double max_deta = 0.01;   // |eta1 - eta2|
static const double max_dphi = 0.004;  // |phi1 - phi2| [rad]

//Elliptical PID is not implementeed in this macro.
static const double eop_min  = 0.5;    // daughter E/p, this is a simple cut to remove contamination

static const double mass_max = 0.02;   // pair mass [GeV]

static const double rconv_min = 1.0;   // min conversion radius [cm], this helps remove the beam spot

void PhotonConversion_Plots_BLS(const char* output = "photon_conversion.root")
{
  TChain* tree = new TChain("DecayTree");
  const int nAdded = tree->Add(Form("%s/%s", in_dir, in_glob));
  std::cout << "Added " << nAdded << " files from " << in_dir << std::endl;
  if (nAdded == 0) return;

  //This is structured for clarity. Feel free to implement your favorite structure.
  float mass, vx, vy, vz, pv_z;
  float p[2], pT[2], phi[2], eta[2], E[2];
  Char_t charge[2]; //This is not int. I learned the hard way.

  tree->SetBranchAddress("gamma_mass", &mass);
  tree->SetBranchAddress("gamma_x", &vx);
  tree->SetBranchAddress("gamma_y", &vy);
  tree->SetBranchAddress("gamma_z", &vz);
  tree->SetBranchAddress("primary_vertex_z", &pv_z);

  tree->SetBranchAddress("track_1_p", &p[0]);
  tree->SetBranchAddress("track_1_pT", &pT[0]);
  tree->SetBranchAddress("track_1_phi", &phi[0]);
  tree->SetBranchAddress("track_1_pseudorapidity", &eta[0]);
  tree->SetBranchAddress("track_1_EMCAL_energy_cluster", &E[0]);
  tree->SetBranchAddress("track_1_charge", &charge[0]);

  tree->SetBranchAddress("track_2_p", &p[1]);
  tree->SetBranchAddress("track_2_pT", &pT[1]);
  tree->SetBranchAddress("track_2_phi", &phi[1]);
  tree->SetBranchAddress("track_2_pseudorapidity", &eta[1]);
  tree->SetBranchAddress("track_2_EMCAL_energy_cluster", &E[1]);
  tree->SetBranchAddress("track_2_charge", &charge[1]);

  TFile* fout = TFile::Open(output, "RECREATE");
  TH1F* h_mass    = new TH1F("h_mass", ";m_{e^{+}e^{-}} [GeV/c^{2}];Entries", 100, 0.0, mass_max);
  TH1F* h_R       = new TH1F("h_R", ";R_{conv} [cm];Entries", 120, 0.0, 30.0);
  TH2F* h_xy      = new TH2F("h_xy", ";x [cm];y [cm]", 240, -40.0, 40.0, 240, -40.0, 40.0);
  TH2F* h_rz      = new TH2F("h_rz", ";z [cm];R_{conv} [cm]", 240, -60.0, 60.0, 120, 0.0, 30.0);
  TH1F* h_eop_neg = new TH1F("h_eop_neg", "e^{-};E_{EMCal}/p;Entries", 100, 0.0, 3.0);
  TH1F* h_eop_pos = new TH1F("h_eop_pos", "e^{+};E_{EMCal}/p;Entries", 100, 0.0, 3.0);

  const Long64_t nEntries = tree->GetEntries();
  for (Long64_t j = 0; j < nEntries; ++j)
  {
    tree->GetEntry(j);
    if ( j%100000 == 0)std::cout<< "Processing entry " << j << " out of "<<nEntries<<std::endl;
    if (std::fabs(pv_z) > zvtx_max) continue; // ~10cm ensures it's in silicon acceptance. Not strictly necessary here, but implemented to demonstrate an example.
    if (pT[0] < pT_min || pT[1] < pT_min) continue;

    const double dphi = std::remainder(phi[0] - phi[1], 2.0 * M_PI); //Wrap phi

    if (std::fabs(eta[0] - eta[1]) > max_deta || std::fabs(dphi) > max_dphi) continue; //This is the opening angle cut

    if (mass > mass_max) continue; //This is the invariant mass cut

    //If you want to try to implement the elliptical cut, you would need to place it after the e/p calculation.
    const double eop[2] = {E[0] / p[0], E[1] / p[1]};
    if (!(eop[0] > eop_min) || !(eop[1] > eop_min)) continue;

    const double R = std::sqrt(vx * vx + vy * vy); //This is the conversion radius
    if (R < rconv_min) continue;

    //Let's start filling the histos
    h_mass->Fill(mass);
    h_R->Fill(R);
    h_xy->Fill(vx, vy);
    h_rz->Fill(vz, R);

    // the charges are opposite, so track 1 is either the electron or the positron.
    if (charge[0] < 0)
    {
      h_eop_neg->Fill(eop[0]);
      h_eop_pos->Fill(eop[1]);
    }
    else
    {
      h_eop_neg->Fill(eop[1]);
      h_eop_pos->Fill(eop[0]);
    }
  }

  fout->Write();
  fout->Close();
}