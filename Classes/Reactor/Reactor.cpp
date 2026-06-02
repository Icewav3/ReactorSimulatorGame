#include "Reactor.h"
#include "IReactor.h"
#include <cmath>
#include <array>
//This is only for the silly idea I had to catch a crash to determine if the player lost.
#include <stdexcept>

namespace {
	// Simulation constants for the reactor physics model.
	// (Rod drive speed now lives in SimTunables::rodSpeed — it's a player-feel knob.)
	constexpr float AMBIENT_TEMP = 20.0f; // Ambient temperature of the environment.
}

Reactor::Reactor(const SimTunables &tunables, float maxTemp, float maxHeatOutput)
	: tunables_(tunables)
	  , maxHeatOutput_(maxHeatOutput)
	  , maxTemp_(maxTemp)
	  , precursors_()
	  , reactivity_(0.0f)
	  , dopplerReactivity_(0.0f)
	  , neutronPopulation_(tunables.initialNeutronPopulation)
	  // T_ref = the cold-startup fuel equilibrium: bulk (ambient) plus the steady-state
	  // offset (fuelHeatRate/coolRate · n). Anchoring T_ref here makes ρ_doppler == 0 at
	  // startup for any thermal-coefficient choice, so Doppler only bites as power deviates.
	  , fuelRefTemp_(AMBIENT_TEMP
	      + (tunables_.fuelHeatRate / tunables_.fuelToBulkCoolRate) * neutronPopulation_)
	  , fuelTemp_(fuelRefTemp_)
	  , controlRodPosition_(0.0f)
	  , targetControlRodPosition_(0.0f)
	  , heatOutput_(0.0f)
	  , currentTemp_(AMBIENT_TEMP)
	  , meltdown_(false)
	  , kaboom_(false) {
	// Seed each delayed-neutron precursor group at its steady-state population
	// for the initial neutron count, so the sim doesn't have a fake startup
	// transient as the slow groups fill from empty.
	for (std::size_t i = 0; i < precursors_.size(); ++i) {
		const auto& g = tunables_.delayed[i];
		precursors_[i] = (g.beta_i / (g.lambda_i * tunables_.Lambda)) * neutronPopulation_;
	}
}

void Reactor::Update(float deltaTime, const ReactorConditions&) {
	// Scale time globally so a single knob can speed up / slow down the whole
	// kinetics update for debugging or gameplay-feel tuning.
	deltaTime *= tunables_.kineticsTimeScale;

	// Simulate control rod movement lag.
	float positionDifference = targetControlRodPosition_ - controlRodPosition_;
	controlRodPosition_ += positionDifference * tunables_.rodSpeed * deltaTime;

	// Rod position [0=fully inserted, 1=fully withdrawn] → ρ_rod ∈ [-rodWorth, +rodWorth].
	// Convention matches player intuition: 0 = shutdown (rods buried in core), 1 = full
	// withdrawal (no absorber). Symmetric mapping: pos=0.5 is critical, pos>0.5
	// supercritical, pos<0.5 subcritical.
	const float rodReactivity = (2.0f * controlRodPosition_ - 1.0f) * tunables_.rodWorth;

	// Doppler feedback (prompt-negative). Uses last frame's fuel temp — this frame's
	// fuelTemp_ is advanced below, once the new n is known. ρ_doppler < 0 as fuel heats
	// above the reference, so a power spike heats the fuel and self-limits.
	dopplerReactivity_ = tunables_.alphaFuelDoppler * (fuelTemp_ - fuelRefTemp_);

	// Total reactivity feeding the PJA. Later phases add moderator / xenon / boron terms.
	reactivity_ = rodReactivity + dopplerReactivity_;

	// --- Prompt jump approximation: solve neutron population algebraically. ---
	// n = Λ · (Σ λ_i · C_i + S) / (β − ρ)
	// Singular at ρ = β (prompt-critical). The divergence IS the kaboom — see catch.
	float precursorDrip = 0.0f;
	for (std::size_t i = 0; i < precursors_.size(); ++i) {
		precursorDrip += tunables_.delayed[i].lambda_i * precursors_[i];
	}
	const float numerator = tunables_.Lambda * (precursorDrip + tunables_.sourceNeutrons);
	const float denominator = tunables_.beta_total - reactivity_;

	try {
		if (denominator <= 0.0f) {
			throw std::runtime_error("prompt-critical: reactivity reached or exceeded beta");
		}
		neutronPopulation_ = numerator / denominator;
		if (!std::isfinite(neutronPopulation_)) {
			throw std::runtime_error("neutron population diverged (NaN or inf)");
		}
	} catch (const std::exception&) {
		kaboom_ = true;
		return;
	}

	// --- Forward Euler step for each delayed-neutron precursor group. ---
	// dC_i/dt = (β_i / Λ) · n − λ_i · C_i
	// Precursors evolve on second-to-minute timescales, so explicit Euler is stable.
	for (std::size_t i = 0; i < precursors_.size(); ++i) {
		const auto& g = tunables_.delayed[i];
		const float dCi = (g.beta_i / tunables_.Lambda) * neutronPopulation_
		                  - g.lambda_i * precursors_[i];
		precursors_[i] += deltaTime * dCi;
	}

	// --- Advance fuel temperature (drives next frame's Doppler feedback). ---
	// Heats with neutron population; Newton-cools toward the bulk temp. Fast time
	// constant (~1/fuelToBulkCoolRate s) keeps Doppler "prompt" relative to precursors.
	const float dFuelTemp = tunables_.fuelHeatRate * neutronPopulation_
	                        - tunables_.fuelToBulkCoolRate * (fuelTemp_ - currentTemp_);
	fuelTemp_ += deltaTime * dFuelTemp;

	// Fission power this frame (a RATE), proportional to neutron population.
	heatOutput_ = neutronPopulation_ * tunables_.heatPerNeutron;

	// Core lump: fission power heats T_core through its specific heat. The coolant's
	// heat removal is applied separately by the Manager via RemoveHeat (also through
	// C_p), giving the net balance T_core += (P_fission − P_to_coolant) / C_p · dt.
	currentTemp_ += (heatOutput_ / tunables_.coreHeatCapacity) * deltaTime;

	// Failure: core melt when the lump overheats. Pressure / kaboom now live in the
	// coolant loop (the Manager checks coolant overpressure); the prompt-critical
	// divergence above is the only kaboom the core itself still raises.
	if (currentTemp_ > maxTemp_) {
		meltdown_ = true;
	}
}

void Reactor::UpdateControlRodPosition(float position) {
	targetControlRodPosition_ = position;
}

float Reactor::GetTemp() const {
	return currentTemp_;
}

float Reactor::GetHeatOutput() const {
	return heatOutput_;
}

void Reactor::RemoveHeat(float heatAmount) {
	// Coolant pulls heat out of the core lump — applied through the same specific
	// heat as fission heating so the two balance in consistent units. (Step 5 will
	// settle whether heatAmount arrives as a rate×dt from the Manager.)
	currentTemp_ -= heatAmount / tunables_.coreHeatCapacity;
	// Temperature cannot fall below ambient.
	if (currentTemp_ < AMBIENT_TEMP) {
		currentTemp_ = AMBIENT_TEMP;
	}
}

bool Reactor::IsMeltdown() const {
	return meltdown_;
}

bool Reactor::IsKaboom() const {
	return kaboom_;
}
