#include "Coolant.h"

#include <algorithm>

namespace {
	// Cold sink the turbine/condenser rejects heat to — the floor the loop cools toward.
	constexpr float AMBIENT_TEMP = 20.0f;
}

Coolant::Coolant()
	: flowRate_(0.0f),
	  tempIn_(spec_.seedTemp),
	  tempOut_(spec_.seedTemp),
	  thermalTransfer_(0.0f),
	  heatExtracted_(0.0f) {
	// Seed the whole loop at the spec's start temp so it boots stable, not mid-transient.
	coolantTemp_ = spec_.seedTemp;
	pressure_ = spec_.basePressure;
}

void Coolant::Update(float deltaTime, float reactorTemp) {
	CalculateThermalTransfer(deltaTime, reactorTemp);
}

void Coolant::UpdateCoolantValve(float input) {
	flowRate_ = std::clamp(input, 0.0f, 1.0f) * spec_.maxFlowRate;
}

void Coolant::UpdateReliefValve(float input) {
	reliefValvePos_ = input;
}

float Coolant::GetCoolantThermalTransfer() const {
	return thermalTransfer_;
}

float Coolant::GetCoolantFlowRate() const {
	return flowRate_;
}

float Coolant::GetCoolantTempIn() const {
	return tempIn_;
}

float Coolant::GetCoolantTempOut() const {
	return tempOut_;
}

float Coolant::GetHeatExtracted() const {
	return heatExtracted_;
}

float Coolant::GetVoidFraction() const {
	return voidFraction_;
}

float Coolant::GetCoolantInventory() const {
	return coolantLevels_;
}

float Coolant::GetVoidPressureContribution() const {
	return voidPressureContribution_;
}

float Coolant::GetPressure() const {
	return pressure_;
}

bool Coolant::IsOverpressure() const {
	return pressure_ > spec_.pressureLimit;
}

// Advances the closed two-ended loop one step. reactorTemp is T_core (the lump).
// Cold leg (tempIn_) enters the core, picks up heat -> hot leg (tempOut_); the turbine
// then sheds heat from the hot leg, cooling it back to the cold leg. Round and round.
void Coolant::CalculateThermalTransfer(float deltaTime, float reactorTemp) {
	// Effective flow, gated by valve (already folded into flowRate_) AND remaining
	// inventory: less coolant in the loop -> weaker circulation.
	const float effFlow = std::clamp(flowRate_ / spec_.maxFlowRate, 0.0f, 1.0f) * coolantLevels_;

	// Void fraction & effective conductivity, judged on the hottest point (hot leg).
	// Steam (high alpha) collapses kEff toward kGas -> the core can't dump heat.
	voidFraction_ = std::clamp((tempOut_ - spec_.boilingPoint) / spec_.boilingRange, 0.0f, 1.0f);
	const float kEff = spec_.kLiquid + (spec_.kGas - spec_.kLiquid) * voidFraction_;

	// --- Core leg: cold leg picks up core heat -> hot leg target. ---
	// Bounded approach (0..1) so the coolant never exceeds the core temp. When steam
	// collapses kEff, this approach -> 0, the hot leg stops climbing, and the heat
	// leaving the core (below) collapses with it -> the core runs away. THE DANGER.
	const float coreApproach = std::clamp(kEff * effFlow / spec_.heatCapacity, 0.0f, 1.0f);
	const float targetOut = tempIn_ + (reactorTemp - tempIn_) * coreApproach;

	// --- Turbine leg: hot leg cooled toward the cold sink -> cold leg target. ---
	// Uses turbineCoupling, NOT kEff: steam drives turbines fine, so this transfer
	// does not degrade. That asymmetry is the trap (scalding loop, starved core).
	const float turbApproach = std::clamp(spec_.turbineCoupling * effFlow, 0.0f, 1.0f);
	const float targetIn = AMBIENT_TEMP + (tempOut_ - AMBIENT_TEMP) * (1.0f - turbApproach);

	// Relax both legs toward their targets. Rate scales with flow (loop turnover):
	// no flow -> the loop stagnates and holds temp; full flow -> ~1 s turnover. The
	// clamp keeps forward-Euler unconditionally stable even at large kineticsTimeScale.
	const float relax = std::clamp(effFlow * deltaTime, 0.0f, 1.0f);
	tempOut_ += (targetOut - tempOut_) * relax;
	tempIn_  += (targetIn  - tempIn_)  * relax;
	tempIn_  = std::max(tempIn_, AMBIENT_TEMP);
	tempOut_ = std::max(tempOut_, AMBIENT_TEMP);
	coolantTemp_ = 0.5f * (tempIn_ + tempOut_); // representative bulk temp

	// Heat-flow RATES (energy/sec) the Manager applies (it multiplies by dt in Step 5).
	// From core: steam-throttled (kEff) -> drives core cooling. To turbine: not
	// throttled (turbineCoupling) -> drives turbine power.
	heatExtracted_   = std::max(0.0f, kEff * effFlow * (reactorTemp - tempIn_));
	thermalTransfer_ = std::max(0.0f, spec_.turbineCoupling * effFlow * (tempOut_ - AMBIENT_TEMP));

	// Pressure from steam volume. Steam is the dominant pressure driver in the loop.
	voidPressureContribution_ = voidFraction_ * spec_.voidPressureScale;

	// --- Vessel pressure (state) + relief venting ---
	// Pressure relaxes toward (base + steam). Below boiling it sits flat at base.
	const float targetPressure = spec_.basePressure + voidPressureContribution_;
	pressure_ += (targetPressure - pressure_) * std::clamp(spec_.pressureResponse * deltaTime, 0.0f, 1.0f);

	// Relief valve vents steam at a rate ∝ (valve × pressure) — higher pressure blows
	// out faster. The SAME act drops pressure AND permanently drains inventory, so
	// venting always costs cooling capacity (no free pressure relief).
	const float p = pressure_;
	pressure_      -= spec_.reliefPressureCoeff  * reliefValvePos_ * p * deltaTime;
	coolantLevels_ -= spec_.reliefInventoryCoeff * reliefValvePos_ * p * deltaTime;
	pressure_      = std::max(pressure_, 0.0f);
	coolantLevels_ = std::clamp(coolantLevels_, 0.0f, 1.0f);
}
