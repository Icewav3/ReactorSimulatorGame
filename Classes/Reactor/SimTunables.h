#ifndef CPP_PROJECTS_SIMTUNABLES_H
#define CPP_PROJECTS_SIMTUNABLES_H

#include <array>

/**
 * @struct SimTunables
 * @brief Single source of truth for every numeric coefficient the core simulation uses.
 *
 * No class is allowed to bake in its own magic numbers — every constant a subsystem
 * needs comes from here. Keep this header pure data: no behavior, no dependencies
 * beyond <array>.
 *
 * Defaults are reasonable starting points for a U-235 thermal reactor; expect
 * to tune `rodWorth`, `heatPerNeutron`, and the time-scale knobs against gameplay
 * feel rather than treat them as physically authoritative.
 */
struct SimTunables {
	// --- Point-kinetics constants ---

	/// Prompt neutron generation time Λ, in seconds. Sets how quickly n responds to ρ.
	float Lambda = 1.0e-5f;

	/// Total delayed neutron fraction β. Sum of the six group fractions below.
	/// Prompt-critical (and the kaboom trigger) occurs at ρ ≥ β.
	float beta_total = 0.006502f;

	// --- Delayed-neutron precursors (Keepin 6-group U-235 model) ---
	//
	// When U-235 fissions, ~99.35% of neutrons come out instantly ("prompt").
	// The remaining ~0.65% (= beta_total) are released *late*, emitted by
	// unstable fission fragments ("precursors") that decay seconds-to-minutes
	// after the fission event. Those delayed neutrons are what makes a reactor
	// controllable — without them, every rod tweak would behave like a bomb.
	//
	// We bin the precursors into six groups by decay rate. Group 0 is slowest
	// (~56 s half-life); group 5 is fastest (~0.23 s). Reactor::precursors_
	// tracks one live population per group, indexed to match `delayed` below.

	/// One Keepin delayed-neutron precursor group.
	struct DelayedGroup {
		float beta_i;   ///< Fraction of fissions producing this group's precursor.
		float lambda_i; ///< Decay constant (1/s) of this group's precursor.
	};

	/// Keepin's 6-group U-235 thermal-fission data. Slowest group first.
	std::array<DelayedGroup, 6> delayed = {{
		{0.000215f, 0.0124f},
		{0.001424f, 0.0305f},
		{0.001274f, 0.111f},
		{0.002568f, 0.301f},
		{0.000748f, 1.14f},
		{0.000273f, 3.01f},
	}};

	/// Background neutron source S. Small constant; keeps n from collapsing to zero
	/// when ρ is deeply negative and prevents a divide-by-zero deadlock at startup.
	float sourceNeutrons = 1.0e-6f;

	/// Initial neutron population the reactor is seeded with at construction (precursors
	/// are seeded to match). Rods start fully inserted, so a low cold-start value means
	/// the player must withdraw rods to bring the core up — a realistic startup. The PJA
	/// re-solves n immediately, so this is a starting condition, not a clamp.
	float initialNeutronPopulation = 1.0e-3f;

	// --- Reactivity coefficients (placeholders — calibrate via gameplay) ---

	/// Total reactivity swing across the rod's travel. Reactor maps symmetrically:
	/// position=0 (fully inserted) → ρ_rod = -rodWorth (shutdown side);
	/// position=1 (fully withdrawn) → ρ_rod = +rodWorth (supercritical side);
	/// position=0.5 → ρ_rod = 0 (critical). Prompt-critical (kaboom) hits at ρ ≥ β_total.
	///
	/// At 0.02f the prompt-critical edge is at pos ≈ 0.662, so positions 0.50-0.66
	/// give a controllable supercritical band. Drop further (toward ~β = 0.0065)
	/// later if a wider operating window is wanted; raise if you want a tighter cliff.
	float rodWorth = 0.02f;

	/// Control-rod drive speed. Governs how fast controlRodPosition_ chases its
	/// commanded target each frame via first-order lag:
	///   pos += (target − pos) · rodSpeed · dt.
	/// Pure player-feel knob — higher = snappier drives, lower = sluggish.
	/// (Future: swap the lag model for a constant-rate max-speed cap.)
	float rodSpeed = 0.25f;

	// --- Doppler feedback (Phase 2) ---
	//
	// As fuel heats, U-238 absorption resonances broaden and eat more neutrons →
	// prompt-negative reactivity. This is the safety bedrock: any power spike heats
	// the fuel and self-limits. We track a dedicated fuel temperature that heats from
	// neutron population and bleeds toward the bulk temp via Newton cooling.

	/// Doppler reactivity coefficient α_F (per K, negative). Calibrated so a 100 K
	/// fuel-temp rise above reference gives ≈ −0.003 reactivity — enough to
	/// compensate a moderate rod pull. ρ_doppler = α_F · (fuelTemp − T_ref).
	float alphaFuelDoppler = -3.0e-5f;

	/// Fuel heating rate: degrees per unit neutron population per second. Sets how
	/// hard the fuel heats under power. Pairs with fuelToBulkCoolRate to set the
	/// steady-state fuel-temp offset above bulk (offset = fuelHeatRate/coolRate · n).
	float fuelHeatRate = 50.0f;

	/// Newton-cooling rate (1/s) of fuel toward bulk temp. Sets the Doppler response
	/// timescale (≈ 1/rate seconds). Doppler is a *prompt* feedback, so keep this
	/// fast relative to the precursor timescales — 0.5 ≈ a 2 s fuel time constant.
	float fuelToBulkCoolRate = 0.5f;

	// --- Thermal coupling (Phase 2 will actually consume this) ---

	/// Heat units released per unit neutron population per second. Placeholder until
	/// the thermal model is wired in.
	float heatPerNeutron = 1.0f;

	/// Core specific heat C_p (energy per degree). The core is modeled as a single
	/// conductive lump: T_core += (P_fission − P_to_coolant) / coreHeatCapacity · dt.
	/// Higher = more thermal inertia (slower to heat, more forgiving). Starts at 1.0
	/// so the lump behaves exactly like the old direct-heating model until tuned.
	float coreHeatCapacity = 1.0f;

	// --- Per-phenomenon time scaling ---

	/// Multiplier applied to dt inside the kinetics update. 1.0 = real-time;
	/// raise for snappier gameplay, lower for slow-mo debugging.
	float kineticsTimeScale = 1.0f;
};

#endif //CPP_PROJECTS_SIMTUNABLES_H
