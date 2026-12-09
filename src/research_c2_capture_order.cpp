#include "eve/bios/runtime.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void require(const bool ok, const char* text) {
    if (!ok) throw std::runtime_error(text);
}

struct Result {
    bool selected{};
    unsigned writes{};
    std::int32_t final_weight{};
    std::uint64_t fingerprint{};
};

Result run(const bool before, const std::int8_t feedback) {
    eve::ExperimentConfig config;
    config.neuron_count = 32;
    config.width = 4;
    config.height = 4;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 24;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.batch_simultaneous_inputs = true;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_representation = eve::EligibilityRepresentation::unique;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.consume_trace_on_modulation = true;
    config.reset_mode = eve::ResetMode::to_zero;
    config.refractory_input_events = 0;
    config.plasticity_maximum_weight = 3;
    config.plasticity_positive_step = 1;
    config.plasticity_negative_step = 1;

    eve::bios::Runtime runtime(config, 0xC2058ULL);
    constexpr eve::NeuronId receiver = 8;
    const auto edge = runtime.add_experimental_synapse(0, receiver, 1);
    const auto driver = runtime.add_experimental_synapse(1, receiver, 2, true);
    eve::brainstem::EvaluationRouteConfig route;
    route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
    route.first_input_neuron = 16;
    route.graded_channel_count = 5;
    route.fanout_per_source = 1;
    route.weight = 1;
    const auto configured = runtime.configure_evaluation_route(route);
    static_cast<void>(runtime.add_experimental_synapse(
        configured.input_neurons.front(), receiver, 0, true));

    std::vector<eve::SynapseId> delivered;
    runtime.set_impulse_observer([&](const eve::bios::ImpulseObservation& row) {
        if (row.receiver == receiver) delivered.push_back(row.synapse);
    });
    const auto tick = runtime.simulated_time();
    const auto edge_input = [&] {
        require(!runtime.process_simultaneous_impulses({edge}).fired,
                "the measured edge must not create a second trace");
    };
    if (before) edge_input();
    require(runtime.process_simultaneous_impulses({driver}).fired,
            "the driver must create one trace");
    if (!before) edge_input();
    require(runtime.simulated_time() == tick && delivered ==
            (before ? std::vector<eve::SynapseId>{edge, driver}
                    : std::vector<eve::SynapseId>{driver, edge}),
            "only the input order may differ");
    const auto traces = runtime.network().eligibility_records(receiver);
    require(traces.size() == 1, "there must be exactly one captured trace");
    const auto& candidates = traces.front().candidates;
    const bool selected = std::find(candidates.begin(), candidates.end(), edge) != candidates.end();
    require(selected == before, "the selected edge does not match the capture order");
    require(runtime.network().synapse(edge).weight == 1, "edge changed before feedback");
    unsigned writes = 0;
    runtime.set_plasticity_observer([&](const eve::bios::PlasticityObservation& row) {
        if (row.candidate == edge && row.changed) {
            require(row.weight_before == 1 && row.weight_after == 2,
                    "unexpected weight transition");
            ++writes;
        }
    });
    static_cast<void>(runtime.process_modulatory_feedback(feedback));
    const auto weight = runtime.network().synapse(edge).weight;
    require(writes == (before && feedback == 1 ? 1U : 0U),
            "positive control or sham failed");
    require(weight == static_cast<int>(1 + writes), "write and final weight disagree");
    return {selected, writes, weight, runtime.state_fingerprint()};
}
}  // namespace

int main() {
    try {
        std::cout << "delivery_order,modulation,selected,writes_1_to_2,final_weight\n";
        for (const bool before : {false, true}) {
            for (const std::int8_t feedback : std::array<std::int8_t, 2>{0, 1}) {
                const auto arm = run(before, feedback);
                const auto sham_repeat = run(before, feedback);
                require(arm.fingerprint == sham_repeat.fingerprint,
                        "same schedule must reproduce the complete state");
                std::cout << (before ? "before" : "after") << ','
                          << static_cast<int>(feedback) << ',' << arm.selected
                          << ',' << arm.writes << ',' << arm.final_weight << '\n';
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

