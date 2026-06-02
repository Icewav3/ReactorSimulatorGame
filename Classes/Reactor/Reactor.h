#ifndef CPP_PROJECTS_REACTOR_H
#define CPP_PROJECTS_REACTOR_H
#include "IReactor.h"
#include "ReactorConditions.h"
#include "SimTunables.h"
#include <array>

/**
 * @class Reactor
 * @brief Simulates the nuclear reactor core via point kinetics (6 delayed-neutron groups).
 * Control rod position sets reactivity ρ; the prompt-jump approximation solves the neutron
 * population n each frame, which drives heat output (and, for now, temperature & pressure).
 * Tracks failure conditions: meltdown (over-temp) and kaboom (prompt-critical divergence
 * or over-pressure).
 */
class Reactor : public IReactor {
public:
	Reactor(const SimTunables& tunables, float maxTemp, float maxHeatOutput);

	/// Updates the reactor's internal state over a time delta.
	void Update(float deltaTime, const ReactorConditions& conditions) override;

	/// Sets the target position for the control rods.
	void UpdateControlRodPosition(float position) override;

	/// Removes a specified amount of heat, typically by the coolant system.
	void RemoveHeat(float heatAmount) override;

	// --- Accessors ---
	float GetTemp() const override;
	float GetHeatOutput() const override;
	bool IsMeltdown() const override;
	bool IsKaboom() const override;
	float GetReactivity() const override { return reactivity_; }
	float GetNeutronPopulation() const override { return neutronPopulation_; }
	std::array<float, 6> GetPrecursors() const override { return precursors_; }
	float GetControlRodPosition() const override { return controlRodPosition_; }
	float GetFuelTemp() const override { return fuelTemp_; }
	float GetDopplerReactivity() const override { return dopplerReactivity_; }

private:

	// Sim values
	const SimTunables& tunables_;
	// Configuration
	float maxHeatOutput_;
	float maxTemp_;

	// State
	/// Live precursor populations the PJA solve reads each frame.
	/// See SimTunables::delayed for what these represent physically.
	std::array<float, 6> precursors_;
	float reactivity_;          ///< Total ρ this frame (rod + Doppler + future feedbacks).
	float dopplerReactivity_;   ///< ρ_doppler component, cached for the debug overlay.
	float neutronPopulation_;
	/// Doppler reference temp T_ref — derived at construction as the cold-startup
	/// fuel equilibrium so ρ_doppler reads 0 at startup regardless of tuning.
	float fuelRefTemp_;
	/// Fuel temperature driving Doppler feedback. Distinct from currentTemp_ (bulk):
	/// heats from n, Newton-cools toward bulk. Initialized to fuelRefTemp_.
	float fuelTemp_;
	float controlRodPosition_;
	float targetControlRodPosition_;
	float heatOutput_;
	float currentTemp_;     ///< T_core — the core lump temperature (pressure now lives in Coolant).
	bool meltdown_;
	bool kaboom_;
};

#endif //CPP_PROJECTS_REACTOR_H
