#include "ReactorManager.h"
#include <memory>
#ifdef REACTOR_DEBUG
#include <cstdio>
#include <cstddef>
#endif

ReactorManager::ReactorManager()
	: tunables_{}
	  , cond_{}
	  , reactor_(std::make_unique<Reactor>(tunables_, 1000.0f, 5000.0f))
	  , turbine_(std::make_unique<Turbine>(3000, 10000, 2.0f, 300))
	  , coolant_(std::make_unique<Coolant>())
	  , totalRevenue_(0.0f)
	  , revenueRate_(0.001f) { // $0.001 per MW-second
}

float ReactorManager::GetReactorTemp() const {
	return reactor_->GetTemp();
}

float ReactorManager::GetReactorPressure() const {
	// Pressure now lives in the coolant loop, not the core.
	return coolant_->GetPressure();
}

float ReactorManager::GetCoolantTemp() const {
	return coolant_->GetCoolantTempOut();
}

float ReactorManager::GetCoolantVoidFraction() const {
	return coolant_->GetVoidFraction();
}

float ReactorManager::GetCoolantInventory() const {
	return coolant_->GetCoolantInventory();
}

float ReactorManager::GetTurbineRPM() const {
	return turbine_->GetRPM();
}

float ReactorManager::GetTurbinePowerOut() const {
	return turbine_->GetPowerOut();
}

float ReactorManager::GetRevenue() const {
	return totalRevenue_;
}

bool ReactorManager::IsMeltdown() const {
	return reactor_->IsMeltdown();
}

bool ReactorManager::IsKaboom() const {
	return kaboom_;
}

void ReactorManager::SetControlRodPosition(float position) {
	reactor_->UpdateControlRodPosition(position);
}

void ReactorManager::SetCoolantValve(float position) {
	coolant_->UpdateCoolantValve(position);
}

void ReactorManager::SetReliefValve(float position) {
	coolant_->UpdateReliefValve(position);
}

void ReactorManager::Update(float deltaTime) {
	// One sim clock for the whole plant: Reactor::Update scales dt by kineticsTimeScale
	// internally, so we scale the same way here and feed scaledDt to every other
	// subsystem and to the rate×dt heat applications. (Fixes the old bug where the
	// coolant ran on an unscaled clock relative to the core.)
	const float scaledDt = deltaTime * tunables_.kineticsTimeScale;
	simTimeElapsed_ += static_cast<double>(scaledDt);

	// cond_ is intentionally empty now (pressure lives in the coolant loop); it stays
	// as the stable Update parameter for future feedback terms.

	// 1. Core fission heats the lump (Reactor scales dt internally → scaledDt).
	reactor_->Update(deltaTime, cond_);

	// 2. Coolant loop advances on the same scaled clock, reading the core temp.
	coolant_->Update(scaledDt, reactor_->GetTemp());

	// 3. The coolant's core-side extraction is a RATE — apply it as rate × dt so it
	//    balances the fission heating (which also goes through C_p × dt in the core).
	reactor_->RemoveHeat(coolant_->GetHeatExtracted() * scaledDt);

	// 4. Turbine takes the coolant→turbine heat RATE as a steady level (it does not
	//    integrate it), driving RPM → power.
	turbine_->Update(scaledDt, coolant_->GetCoolantThermalTransfer());

	// 5. The turbine converts heat into power.
	float powerOutput = turbine_->GetPowerOut();

	// 6. Revenue is generated based on power output.
	totalRevenue_ += powerOutput * revenueRate_ * deltaTime;

	// 7. Plant-wide kaboom (latched): prompt-critical excursion OR coolant overpressure.
	if (reactor_->IsKaboom() || coolant_->IsOverpressure()) {
		kaboom_ = true;
	}
}

#ifdef REACTOR_DEBUG
int ReactorManager::DumpDebugSnapshot(double wallTime) const {
	// First dump of the process truncates the file ("w"); later dumps append
	// ("a"). Net effect: each session starts clean but keeps every snapshot
	// taken during that run — no stale data carrying over between sessions.
	static int dumpIndex = 0;
	std::FILE* f = std::fopen("reactor_snapshot.txt", dumpIndex == 0 ? "w" : "a");
	if (!f) return 0;
	++dumpIndex;

	const IReactor& r = *reactor_;
	const float n        = r.GetNeutronPopulation();
	const float rho      = r.GetReactivity();
	const float rhoDopp  = r.GetDopplerReactivity();
	const float rhoRod   = rho - rhoDopp;          // total minus Doppler = rod term
	const float fuelTemp = r.GetFuelTemp();
	const std::array<float, 6> prec = r.GetPrecursors();

	const float beta = tunables_.beta_total;
	const float a    = tunables_.alphaFuelDoppler;
	// Back out the (construction-anchored) reference temp: ρ_d = a·(T_fuel − T_ref).
	const float tRef = (a != 0.0f) ? fuelTemp - rhoDopp / a : 0.0f;

	float sumLambdaC = 0.0f;
	for (std::size_t i = 0; i < prec.size(); ++i)
		sumLambdaC += tunables_.delayed[i].lambda_i * prec[i];

	std::fprintf(f, "===== SNAPSHOT #%d  (sim t = %.2f s | wall t = %.2f s) =====\n",
	             dumpIndex, simTimeElapsed_, wallTime);

	std::fprintf(f, "-- Kinetics --\n");
	std::fprintf(f, "n            = %.6e\n", n);
	std::fprintf(f, "rho          = %+.6f   (beta = %.6f)\n", rho, beta);
	std::fprintf(f, "rho/beta     = %+.4f   (1.0 = prompt-critical)\n",
	             beta != 0.0f ? rho / beta : 0.0f);
	std::fprintf(f, "rho_rod      = %+.6f\n", rhoRod);
	std::fprintf(f, "rho_doppler  = %+.6f\n", rhoDopp);
	std::fprintf(f, "sum lambda*C = %.6e\n", sumLambdaC);
	std::fprintf(f, "src S        = %.3e\n", tunables_.sourceNeutrons);

	std::fprintf(f, "-- Thermal --\n");
	std::fprintf(f, "rod pos      = %.4f   (actual, post-lag)\n", r.GetControlRodPosition());
	std::fprintf(f, "fuel temp    = %.3f\n", fuelTemp);
	std::fprintf(f, "T_ref        = %.3f   (anchored at construction)\n", tRef);
	std::fprintf(f, "fuel - T_ref = %+.3f\n", fuelTemp - tRef);
	std::fprintf(f, "core temp    = %.3f   (T_core lump)\n", r.GetTemp());
	std::fprintf(f, "heat output  = %.6e   (fission power rate)\n", r.GetHeatOutput());

	std::fprintf(f, "-- Plant (coolant loop) --\n");
	std::fprintf(f, "coolant flow = %.3f\n", coolant_->GetCoolantFlowRate());
	std::fprintf(f, "T_in (cold)  = %.3f\n", coolant_->GetCoolantTempIn());
	std::fprintf(f, "T_out (hot)  = %.3f\n", coolant_->GetCoolantTempOut());
	std::fprintf(f, "void frac a  = %.4f   (1.0 = full steam)\n", coolant_->GetVoidFraction());
	std::fprintf(f, "inventory    = %.4f   (1.0 = full)\n", coolant_->GetCoolantInventory());
	std::fprintf(f, "pressure     = %.3f   (void contrib %.3f)\n",
	             coolant_->GetPressure(), coolant_->GetVoidPressureContribution());
	std::fprintf(f, "heat extract = %.3f   (rate, core->coolant)\n", coolant_->GetHeatExtracted());
	std::fprintf(f, "to turbine   = %.3f   (rate, coolant->turbine)\n", coolant_->GetCoolantThermalTransfer());
	std::fprintf(f, "turbine RPM  = %.2f\n", turbine_->GetRPM());
	std::fprintf(f, "power out    = %.3f\n", turbine_->GetPowerOut());
	std::fprintf(f, "revenue      = %.3f\n", totalRevenue_);
	std::fprintf(f, "FAIL: meltdown=%d  promptcrit=%d  overpressure=%d  (latched kaboom=%d)\n",
	             r.IsMeltdown(), r.IsKaboom(), coolant_->IsOverpressure(), kaboom_);

	std::fprintf(f, "-- Precursors (Keepin 6-group) --\n");
	for (std::size_t i = 0; i < prec.size(); ++i) {
		const float lam = tunables_.delayed[i].lambda_i;
		std::fprintf(f, "  G%zu: C=%.6e  lambda=%.4f  lambda*C=%.6e\n",
		             i, prec[i], lam, lam * prec[i]);
	}

	std::fprintf(f, "-- Tunables --\n");
	std::fprintf(f, "Lambda=%.3e  beta=%.6f  rodWorth=%.4f  rodSpeed=%.3f\n",
	             tunables_.Lambda, beta, tunables_.rodWorth, tunables_.rodSpeed);
	std::fprintf(f, "alphaFuelDoppler=%.3e  fuelHeatRate=%.2f  fuelToBulkCoolRate=%.3f\n",
	             tunables_.alphaFuelDoppler, tunables_.fuelHeatRate, tunables_.fuelToBulkCoolRate);
	std::fprintf(f, "heatPerNeutron=%.3f  kineticsTimeScale=%.3f\n\n",
	             tunables_.heatPerNeutron, tunables_.kineticsTimeScale);

	std::fclose(f);
	return dumpIndex;
}
#endif
