#ifndef CPP_PROJECTS_IREACTOR_H
#define CPP_PROJECTS_IREACTOR_H
#include "ReactorConditions.h"
#include <array>
/**
 * @interface IReactor
 * @brief Interface for reactor implementations
 * This allows swapping physics models without changing dependent code
 */
class IReactor {
public:
	virtual ~IReactor() = default;

	// Update
	virtual void Update(float deltaTime, const ReactorConditions& conditions) = 0;

	// Control
	virtual void UpdateControlRodPosition(float position) = 0;
	virtual void RemoveHeat(float heatAmount) = 0;

	// State queries
	virtual float GetTemp() const = 0;
	virtual float GetHeatOutput() const = 0;
	virtual bool IsMeltdown() const = 0;
	virtual bool IsKaboom() const = 0;

	// Kinetics state — exposed for the debug overlay so we can see the PJA
	// curve directly, independent of the thermal layer that masks it in-game.
	virtual float GetReactivity() const = 0;
	virtual float GetNeutronPopulation() const = 0;
	virtual std::array<float, 6> GetPrecursors() const = 0;
	virtual float GetControlRodPosition() const = 0;
	virtual float GetFuelTemp() const = 0;
	virtual float GetDopplerReactivity() const = 0;
};

#endif //CPP_PROJECTS_IREACTOR_H