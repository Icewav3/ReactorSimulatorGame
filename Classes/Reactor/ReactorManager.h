#ifndef CPP_PROJECTS_REACTORMANAGER_H
#define CPP_PROJECTS_REACTORMANAGER_H

#include "Reactor.h"
#include "ReactorConditions.h"
#include "SimTunables.h"
#include "Turbine.h"
#include "Coolant.h"
#include <memory>

/**
 * @class ReactorManager
 * @brief Orchestrates the reactor simulation by managing its core components.
 * This class owns the Reactor, Turbine, and Coolant objects and updates them
 * in the correct order to simulate the power generation process.
 */
class ReactorManager {
public:
	ReactorManager();

	// The destructor is no longer needed; smart pointers handle cleanup automatically.

	/// Updates all reactor components for a single frame.
	void Update(float deltaTime);

	// --- Accessors for UI ---
	float GetReactorTemp() const;
	float GetReactorPressure() const;
	float GetCoolantTemp() const;
	float GetCoolantVoidFraction() const;
	float GetCoolantInventory() const;
	float GetTurbineRPM() const;
	float GetTurbinePowerOut() const;
	float GetRevenue() const;
	bool IsMeltdown() const;
	bool IsKaboom() const;

	// --- Input Methods ---
	void SetControlRodPosition(float position);
	void SetCoolantValve(float position);
	void SetReliefValve(float position);

	// --- Debug-only introspection (used by DebugOverlay) ---
	// Gated so Release builds don't even expose them — the only caller is the
	// REACTOR_DEBUG-only kinetics panel.
#ifdef REACTOR_DEBUG
	const IReactor& GetReactor() const { return *reactor_; }
	const SimTunables& GetTunables() const { return tunables_; }
	// Live-mutable handle for the ImGui tunable sliders. The reactor holds
	// tunables_ by reference, so slider edits take effect on the next Update —
	// no rebuild needed (the point of the panel: calibrate Doppler in-flight).
	SimTunables& GetMutableTunables() { return tunables_; }

	// F2 calibration snapshot: appends a full labeled dump of every live sim
	// value (kinetics, thermal, plant, precursors, tunables) to a text file so
	// the actual numbers can be captured mid-run instead of eyeballed. wallTime
	// is passed in (raylib GetTime) to keep this layer raylib-free; the dump also
	// reports accumulated *simulated* time (scaled by kineticsTimeScale). Returns
	// the 1-based snapshot index (0 if the file couldn't be opened) so the caller
	// can surface it in the on-screen confirmation.
	int DumpDebugSnapshot(double wallTime) const;
#endif

private:
	// Owned here so subsystems can take it by reference; lifetime matches the manager.
	SimTunables tunables_;
	// Scratch struct repopulated each frame before Reactor::Update — Phase 1 leaves it empty.
	ReactorConditions cond_;

	// Components are managed by smart pointers for safe, automatic memory management.
	std::unique_ptr<IReactor> reactor_;
	std::unique_ptr<ITurbine> turbine_;
	std::unique_ptr<ICoolant> coolant_;

	// Member variables for tracking simulation state.
	float totalRevenue_;
	float revenueRate_; // Dollars per MW-second

	// Latched plant-wide kaboom: prompt-critical excursion (Reactor) OR coolant
	// overpressure rupture (Coolant). Latched so a failed run stays failed even if
	// pressure later relaxes back under the limit.
	bool kaboom_ = false;

	// Accumulated *simulated* time = sum of (deltaTime * kineticsTimeScale) over
	// every Update. Diverges from wall-clock whenever kineticsTimeScale != 1, so
	// snapshots can report the time the reactor actually experienced.
	double simTimeElapsed_ = 0.0;
};

#endif //CPP_PROJECTS_REACTORMANAGER_H
