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
	constexpr float PRESSURE_CONSTANT = 0.1f; // Factor for temperature-to-pressure conversion.
	constexpr float INITIAL_PRESSURE = 1.0f; // Base pressure at ambient temperature.
}

Reactor::Reactor(const SimTunables &tunables, float maxTemp, float maxPressure, float maxHeatOutput)
	: tunables_(tunables)
	  , maxHeatOutput_(maxHeatOutput)
	  , maxTemp_(maxTemp)
	  , maxPressure_(maxPressure)
	  , precursors_()
	  , reactivity_(0.0f)
	  , neutronPopulation_(1.0f)
	  , controlRodPosition_(0.0f)
	  , targetControlRodPosition_(0.0f)
	  , heatOutput_(0.0f)
	  , currentTemp_(AMBIENT_TEMP)
	  , currentPressure_(INITIAL_PRESSURE)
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
	// supercritical, pos<0.5 subcritical. Phase 1 has only the rod term; later phases
	// add Doppler / moderator / xenon / etc.
	reactivity_ = (2.0f * controlRodPosition_ - 1.0f) * tunables_.rodWorth;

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

	// Heat released this frame is proportional to neutron population.
	// Phase 2 will replace the thermal model with proper specific-heat physics;
	// for now this keeps the existing coolant / pressure pipeline alive.
	heatOutput_ = neutronPopulation_ * tunables_.heatPerNeutron;
	currentTemp_ += heatOutput_ * deltaTime;

	// A simple pressure calculation based on temperature.
	currentPressure_ = INITIAL_PRESSURE + (currentTemp_ - AMBIENT_TEMP) * PRESSURE_CONSTANT;

	// Check for failure conditions.
	// TODO(kaboom-rework): these coarse trips conflate distinct failure modes
	// (fuel melt vs. pressure-boundary breach vs. prompt-critical excursion).
	// Per core_sim_plan.md [Q1], split into per-mode triggers once pressure
	// migrates to Coolant and the new sim settles.
	if (currentTemp_ > maxTemp_) {
		meltdown_ = true;
	}
	if (currentPressure_ > maxPressure_) {
		kaboom_ = true;
	}
}

void Reactor::UpdateControlRodPosition(float position) {
	targetControlRodPosition_ = position;
}

float Reactor::GetPressure() const {
	return currentPressure_;
}

float Reactor::GetTemp() const {
	return currentTemp_;
}

float Reactor::GetHeatOutput() const {
	return heatOutput_;
}

void Reactor::RemoveHeat(float heatAmount) {
	// Coolant removes heat from the reactor.
	currentTemp_ -= heatAmount;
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
