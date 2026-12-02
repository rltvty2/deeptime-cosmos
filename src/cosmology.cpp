#include "cosmology.h"

Cosmology::Cosmology() {
    // Integrate t(a) = ∫ da / (a H(a)) on a log grid. Below a=1e-10 the universe is
    // radiation dominated and t = a^2 / (2 H0 sqrt(Or)) is used analytically.
    const double lnA0 = std::log(1e-10), lnA1 = std::log(1e4);
    const int N = 6000;
    double a0 = std::exp(lnA0);
    double t = a0 * a0 / (2.0 * H0 * std::sqrt(Or));
    lnA_.reserve(N + 1); t_.reserve(N + 1);
    lnA_.push_back(lnA0); t_.push_back(t);
    double h = (lnA1 - lnA0) / N;
    for (int i = 0; i < N; ++i) {
        double x0 = lnA0 + i * h;
        auto f = [&](double x) { return 1.0 / hubble(std::exp(x)); };   // dt/dlna
        t += h / 6.0 * (f(x0) + 4 * f(x0 + 0.5 * h) + f(x0 + h));
        lnA_.push_back(x0 + h); t_.push_back(t);
    }
    // age at a = 1
    for (size_t i = 1; i < lnA_.size(); ++i)
        if (lnA_[i] >= 0) { double f = (0 - lnA_[i - 1]) / (lnA_[i] - lnA_[i - 1]); tNow_ = mixd(t_[i - 1], t_[i], f); break; }
    HL_ = H0 * std::sqrt(OL);
}

double Cosmology::hubble(double a) const {
    return H0 * std::sqrt(Or / (a * a * a * a) + Om / (a * a * a) + OL);
}

double Cosmology::scaleFactor(double tY) const {
    if (tY <= 0) return 0;
    if (tY < t_.front()) return std::sqrt(2.0 * H0 * std::sqrt(Or) * tY);
    if (tY >= t_.back()) {
        double lnA = lnA_.back() + HL_ * (tY - t_.back());
        return std::exp(std::min(lnA, 690.0));
    }
    size_t i = std::upper_bound(t_.begin(), t_.end(), tY) - t_.begin();
    double f = (tY - t_[i - 1]) / (t_[i] - t_[i - 1]);
    return std::exp(mixd(lnA_[i - 1], lnA_[i], f));
}

const std::vector<Epoch>& Cosmology::epochs() {
    constexpr double S = 1.0 / U::YEAR_S;
    static const std::vector<Epoch> e = {
        {0, "Planck epoch", "Quantum gravity era; physics as we know it breaks down"},
        {1e-43 * S, "Grand unification epoch", "Strong and electroweak forces are unified"},
        {1e-36 * S, "Cosmic inflation", "Space expands by a factor of ~10^26 in a split second"},
        {1e-32 * S, "Electroweak epoch", "Quark-gluon plasma; W, Z and Higgs bosons abundant"},
        {1e-12 * S, "Quark epoch", "Electroweak symmetry broken; quarks yet unbound"},
        {1e-6 * S, "Hadron epoch", "Quarks bind into protons and neutrons"},
        {1.0 * S, "Lepton epoch", "Neutrinos decouple; electrons and positrons annihilate"},
        {10.0 * S, "Photon epoch", "Energy dominated by radiation"},
        {180.0 * S, "Big Bang nucleosynthesis", "Hydrogen, helium and lithium nuclei form"},
        {1200.0 * S, "Photon epoch (plasma)", "Opaque plasma of nuclei, electrons and light"},
        {4.7e4, "Matter-dominated plasma", "Dark matter begins to clump; universe still opaque"},
        {3.7e5, "Recombination", "Atoms form; the universe becomes transparent - the CMB is released"},
        {4.0e5, "Dark Ages", "No stars yet; the cosmic background light cools and reddens"},
        {1.5e8, "Cosmic Dawn", "The first (Population III) stars ignite"},
        {4.0e8, "Reionization", "Early galaxies reionize the intergalactic gas"},
        {1.0e9, "Galaxy assembly", "Galaxies grow by mergers; the Milky Way takes shape"},
        {3.3e9, "Cosmic noon", "Peak of cosmic star formation"},
        {9.22e9, "Formation of the Solar System", "The Sun and its planets condense"},
        {9.8e9, "Dark-energy era", "Cosmic expansion begins to accelerate"},
        {13.0e9, "Present era", "Stelliferous era: stars and galaxies shine"},
        {18.3e9, "Milkomeda", "The Milky Way and Andromeda merge"},
        {21.5e9, "Solar red giant / white dwarf", "The Sun swells into a red giant then fades as a white dwarf"},
        {1.5e11, "Cosmic isolation", "Galaxies beyond the Local Group recede beyond view"},
        {1.0e12, "Late stelliferous era", "Star formation dwindles; red dwarfs dominate"},
        {1.0e14, "Degenerate era", "The last stars die; white dwarfs, neutron stars, black holes remain"},
        {1.0e40, "Black hole era", "Protons may have decayed; only black holes remain"},
        {1.0e100, "Dark era", "Black holes have evaporated; a cold, dilute photon and lepton sea"},
    };
    return e;
}

const Epoch& Cosmology::epoch(double t) const {
    const auto& e = epochs();
    size_t i = 0;
    while (i + 1 < e.size() && t >= e[i + 1].start) ++i;
    return e[i];
}
