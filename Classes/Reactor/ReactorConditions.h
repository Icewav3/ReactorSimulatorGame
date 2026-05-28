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
 * Phase 1: intentionally empty — exists so the signature change lands once.
 * Phase 4 will add moderatorTemp; the pressure migration will add systemPressure;
 * later phases will add xenon, boron, burnup inputs.
 */
struct ReactorConditions {
};

#endif //CPP_PROJECTS_REACTORCONDITIONS_H
