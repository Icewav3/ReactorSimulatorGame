#ifndef CPP_PROJECTS_ICOOLANT_H
#define CPP_PROJECTS_ICOOLANT_H

class ICoolant {
public:
	virtual ~ICoolant() = default;

	virtual void Update(float deltaTime, float reactorTemp) = 0;
	virtual void UpdateCoolantValve(float input) = 0;
	// Pressure relief valve: vents steam to drop vessel pressure, but venting
	// expels coolant, so it permanently costs inventory this session. 0 = shut.
	virtual void UpdateReliefValve(float input) = 0;

	virtual float GetCoolantThermalTransfer() const = 0;
	virtual float GetCoolantFlowRate() const = 0;
	virtual float GetCoolantTempIn() const = 0;
	virtual float GetCoolantTempOut() const = 0;
	// Heat pulled from the core. POST-REWORK: this is a RATE (energy/sec), not a
	// per-frame energy — the Manager multiplies by dt before applying it. The old
	// formula baked dt in here, which is the unit bug the rework removes.
	virtual float GetHeatExtracted() const = 0;

	// --- Void / phase state (post-rework) ---
	// Void fraction alpha: 0 = all liquid (full cooling), 1 = all steam (cooling
	// has collapsed — steam conducts ~40x worse than water).
	virtual float GetVoidFraction() const = 0;
	// Remaining coolant, 0 = empty (no recovery possible) .. 1 = full.
	virtual float GetCoolantInventory() const = 0;
	// Pressure added by steam volume as the coolant voids. The Manager reads this
	// and feeds it into the reactor via ReactorConditions so pressure (and the
	// kaboom check) account for boiling, not just temperature.
	virtual float GetVoidPressureContribution() const = 0;
	// Vessel pressure of the coolant loop. Pressure lives here now (not the core);
	// the Manager reads this for the gauge and the kaboom (overpressure) check.
	virtual float GetPressure() const = 0;
	// True when vessel pressure has exceeded the spec's rating — the coolant-side
	// failure (KABOOM). The threshold lives with the pressure it governs.
	virtual bool IsOverpressure() const = 0;
};

#endif //CPP_PROJECTS_ICOOLANT_H