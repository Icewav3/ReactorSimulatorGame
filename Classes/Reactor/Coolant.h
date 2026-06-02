#ifndef CPP_PROJECTS_COOLANT_H
#define CPP_PROJECTS_COOLANT_H
#include "ICoolant.h"
#include "CoolantSpec.h"

/**
 * @class Coolant
 * @brief Simulates the coolant system of the reactor.
 * This class calculates the amount of heat transferred from the reactor core
 * based on the coolant flow rate, which is controlled by a valve.
 */
class Coolant : public ICoolant {
public:
	/// All configuration now lives in spec_ (CoolantSpec). Default = water.
	Coolant();

	/// Updates the coolant's state and calculates heat transfer.
	void Update(float deltaTime, float reactorTemp);

	/// Sets the coolant valve position, which determines the flow rate.
	void UpdateCoolantValve(float input);

	/// Sets the pressure relief valve position (0 = shut). Venting costs inventory.
	void UpdateReliefValve(float input);

	// --- Accessors ---
	float GetCoolantThermalTransfer() const;
	float GetCoolantFlowRate() const;
	float GetCoolantTempIn() const;
	float GetCoolantTempOut() const;
	float GetHeatExtracted() const;
	float GetVoidFraction() const;
	float GetCoolantInventory() const;
	float GetVoidPressureContribution() const;
	float GetPressure() const;
	bool IsOverpressure() const;

private:
	/// Calculates the amount of heat to transfer from the reactor to the coolant.
	void CalculateThermalTransfer(float deltaTime, float reactorTemp);

	// Configuration — material properties live in the spec (modding/variants).
	CoolantSpec spec_ = CoolantSpec::Water();

	// State
	float flowRate_;
	float tempIn_;
	float tempOut_;
	float thermalTransfer_;
	float heatExtracted_; // Heat removed from reactor (RATE post-rewrite)

	// --- Void / phase state (post-rework) ---
	float coolantTemp_ = 20.0f;             // live coolant temp, starts ambient
	float voidFraction_ = 0.0f;             // alpha, 0=liquid .. 1=steam
	float coolantLevels_ = 1.0f;         // 0=empty .. 1=full
	float reliefValvePos_ = 0.0f;           // operator relief valve, 0=shut
	float voidPressureContribution_ = 0.0f; // pressure added by steam volume
	float pressure_ = 0.0f;                 // vessel pressure (state); seeded to basePressure
};


#endif //CPP_PROJECTS_COOLANT_H
