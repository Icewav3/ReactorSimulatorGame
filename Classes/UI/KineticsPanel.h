#pragma once

class IReactor;
struct SimTunables;

// Dear ImGui + ImPlot kinetics panel. Replaces the hand-rolled raylib panel
// that used to live in DebugOverlay: time-series plot (log Y for n + precursors,
// linear right axis for rod + rho/beta), per-group breakdown table, and live
// tunable sliders so Doppler can be calibrated without an edit-rebuild cycle.
//
// Gated on REACTOR_DEBUG (Debug configs only — see CMakeLists.txt). Release gets
// an inline no-op so the call site in main.cpp compiles away to nothing.
namespace KineticsPanel {
#ifdef REACTOR_DEBUG
    void Draw(const IReactor& reactor, SimTunables& tunables);
#else
    inline void Draw(const IReactor&, SimTunables&) {}
#endif
}
