#pragma once

#include "eve/bios/runtime.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace eve::research {

enum class C2ContributionClass : std::uint8_t {
    unavailable = 0,
    zero = 1,
    necessary_excitation = 2,
    redundant_excitation = 3,
    suppressive_inhibition = 4,
};

// Behaviour-neutral C.2 research diagnosis.  Every field is derived only from
// the receiver's local fire-decision snapshot.  It carries no task, action,
// reward, episode, or target label and never changes neural state.
struct C2LocalContribution {
    bool available{};
    SynapseId candidate{kInvalidIndex};
    NeuronId receiver{kInvalidIndex};
    std::int32_t signed_contribution{};
    std::int64_t observed_margin{};
    std::int64_t counterfactual_margin_without_candidate{};
    bool observed_fire{};
    bool predicted_receiver_flip{};
    bool local_competition{};
    std::uint32_t competing_inputs{};
    std::uint8_t magnitude_quartile{};
    C2ContributionClass classification{C2ContributionClass::unavailable};
};

inline C2LocalContribution diagnose_c2_local_contribution(
    const bios::ImpulseObservation& observation,
    const SynapseId candidate) {
    C2LocalContribution result;
    result.candidate = candidate;
    result.receiver = observation.receiver;
    result.observed_margin = observation.decision_margin;
    result.observed_fire = observation.receiver_fired;

    const auto item = std::find(
        observation.simultaneous_synapses.begin(),
        observation.simultaneous_synapses.end(), candidate);
    if (item == observation.simultaneous_synapses.end()) return result;
    const auto index = static_cast<std::size_t>(
        std::distance(observation.simultaneous_synapses.begin(), item));
    if (index >= observation.simultaneous_applied_weights.size()) return result;

    result.available = true;
    result.signed_contribution = observation.simultaneous_applied_weights[index];
    result.counterfactual_margin_without_candidate =
        observation.decision_margin - result.signed_contribution;
    result.predicted_receiver_flip = observation.receiver_fired &&
        !observation.refractory_at_decision &&
        result.counterfactual_margin_without_candidate < 0;
    result.competing_inputs = static_cast<std::uint32_t>(
        observation.simultaneous_synapses.size() - 1);
    result.local_competition = result.competing_inputs != 0 ||
        (observation.excitatory_contribution > 0 &&
         observation.inhibitory_contribution > 0);

    const auto total = std::llabs(observation.excitatory_contribution) +
        std::llabs(observation.inhibitory_contribution);
    if (total != 0) {
        const auto magnitude = std::llabs(
            static_cast<long long>(result.signed_contribution));
        result.magnitude_quartile = static_cast<std::uint8_t>(
            std::min<long long>(4, magnitude * 4 / total));
    }

    if (result.signed_contribution == 0) {
        result.classification = C2ContributionClass::zero;
    } else if (result.signed_contribution < 0) {
        result.classification = C2ContributionClass::suppressive_inhibition;
    } else if (result.predicted_receiver_flip) {
        result.classification = C2ContributionClass::necessary_excitation;
    } else {
        result.classification = C2ContributionClass::redundant_excitation;
    }
    return result;
}

inline const char* c2_contribution_class_name(
    const C2ContributionClass value) noexcept {
    switch (value) {
    case C2ContributionClass::zero: return "zero";
    case C2ContributionClass::necessary_excitation:
        return "necessary_excitation";
    case C2ContributionClass::redundant_excitation:
        return "redundant_excitation";
    case C2ContributionClass::suppressive_inhibition:
        return "suppressive_inhibition";
    case C2ContributionClass::unavailable: return "unavailable";
    }
    return "unavailable";
}

}  // namespace eve::research
