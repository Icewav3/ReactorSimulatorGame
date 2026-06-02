#ifndef CPP_PROJECTS_REACTORCONDITIONS_H
#define CPP_PROJECTS_REACTORCONDITIONS_H

/**
 * @struct ReactorConditions
 * @brief Per-frame inputs to Reactor::Update from elsewhere in the simulation.
 *
 * Bundles every cross-class value the core needs into one parameter so the
 * IReactor::Update signature stays stable as new feedback terms come online.
 * Populated by ReactorManager each frame before calling reactor_->Update().
 *
 * Phase 4 will add moderatorTemp; later phases will add xenon, boron, burnup inputs.
 */
struct ReactorConditions {
	// Intentionally empty: pressure moved entirely into the coolant loop, so the
	// core no longer takes any cross-subsystem inputs. Kept as the stable Update
	// parameter for the feedback terms still to come (moderator temp, xenon, boron).
};

#endif //CPP_PROJECTS_REACTORCONDITIONS_H
