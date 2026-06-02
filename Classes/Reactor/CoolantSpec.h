#ifndef CPP_PROJECTS_COOLANTSPEC_H
#define CPP_PROJECTS_COOLANTSPEC_H

/**
 * @struct CoolantSpec
 * @brief Material properties of a coolant — everything physics-tunable about it.
 *
 * Pulled out of Coolant so different coolants (water, or fictional variants for
 * challenge modes / future swappable parts) are just different specs, not new
 * classes. Coolant::Update reads these; nothing here is per-frame state.
 *
 * Default values below are STARTING GUESSES, tuned for game-feel in Step 10 of
 * plan_coolant_rework.md — not physically calibrated yet.
 */
struct CoolantSpec {
	// Effective heat-transfer coefficient, liquid phase. Higher = pulls heat from
	// the core faster. Drives the Newton's-law extraction rate.
	float kLiquid = 5.0f;

	// Heat-transfer coefficient, gas (steam) phase. Realistically ~40-50x worse
	// than liquid — this collapse is what makes voiding a crisis.
	float kGas = 0.1f;

	// Coolant temp (deg C) at which steam bubbles start forming (voiding begins).
	float boilingPoint = 100.0f;

	// Degrees above boilingPoint over which void fraction ramps 0 -> 1. Wider =
	// more gradual boil-off (more recovery window); narrower = sharper crisis.
	float boilingRange = 25.0f;

	// How much coolant temp rises per unit of absorbed heat. Higher = coolant is
	// a bigger heat sink (heats up slower, more forgiving).
	float heatCapacity = 4.0f;

	// Max flow rate at valve = 1.0 (before inventory gating).
	float maxFlowRate = 100.0f;

	// How aggressively the turbine leg pulls heat out of the hot leg (T_out),
	// cooling it back toward T_in. This transfer does NOT degrade with steam
	// (steam drives turbines fine) — only the core-side transfer collapses.
	float turbineCoupling = 0.3f;

	// Void fraction (alpha, 0..1) -> pressure. Steam volume is the main pressure
	// driver; this scales how hard voiding pushes vessel pressure up.
	float voidPressureScale = 150.0f;

	// Relief valve, pressure side: pressure bled per (valveOpen x pressure) per
	// second. Higher pressure vents faster (choked-flow intuition).
	float reliefPressureCoeff = 0.4f;

	// Relief valve, inventory side: coolant (0..1) lost per (valveOpen x pressure)
	// per second. Same vent act that drops pressure permanently costs coolant.
	float reliefInventoryCoeff = 0.0005f;

	// Temperature the closed loop (T_in / T_out / coolantTemp) seeds to at start,
	// so it boots in a stable cold state rather than mid-transient. deg C.
	float seedTemp = 20.0f;

	// Nominal loop pressure with no steam (alpha = 0). The pressurized "resting"
	// pressure the relief valve bleeds below and steam pushes above.
	float basePressure = 15.0f;

	// How fast vessel pressure tracks its steam-driven target (1/s). Higher = pressure
	// responds near-instantly to voiding; lower = laggy. Keeps the pressure state stable.
	float pressureResponse = 1.0f;

	// Vessel pressure rating — KABOOM (overpressure rupture) above this. With the
	// defaults (base 15, voidPressureScale 150) this is reached near void fraction
	// ~0.7, just past the "core exposure imminent" warning. Tuned in Step 10.
	float pressureLimit = 120.0f;

	/// Default water-like coolant.
	static CoolantSpec Water() { return CoolantSpec{}; }
};

#endif //CPP_PROJECTS_COOLANTSPEC_H
