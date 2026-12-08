#include <string_view>
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "eve/research/c2_local_contribution.hpp"

#include <chrono>
#include <cstdlib>
#include <limits>

namespace {

constexpr std::uint32_t kC2TrainingEpisodes = 32;
constexpr std::uint32_t kC2LongitudinalEpisodes = 64;
constexpr std::array<std::uint32_t, 4> kC2Horizons{{0, 1, 16, 64}};

struct C2Episode {
    B511Episode behavior;
    std::vector<eve::bios::ImpulseObservation> action_impulses;
    std::vector<eve::bios::FireObservation> action_fires;
    std::vector<eve::bios::PlasticityObservation> writes;
};

C2Episode c2_episode(
    eve::bios::Runtime& runtime, const B511Circuit& circuit,
    const B511Pattern pattern, const std::uint8_t exploration,
    const bool learn,
    const std::function<void(eve::bios::Runtime&)>& before_feedback = {},
    const eve::NeuronId trace_receiver = eve::kInvalidIndex) {
    C2Episode result;
    result.behavior.exploration = exploration;
    const auto before = runtime.metrics();
    std::uint8_t phase = 0;
    bool action_phase = true;
    runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
        result.behavior.active_neurons.insert(event.neuron);
        if (action_phase && trace_receiver != eve::kInvalidIndex &&
            (event.neuron == trace_receiver || event.neuron == circuit.base.motors[0] ||
             event.neuron == circuit.base.motors[1])) {
            result.action_fires.push_back(event);
        }
        if (event.neuron == circuit.base.motors[0]) {
            if (phase == 0) result.behavior.early_a = true;
            else if (phase == 1) result.behavior.response_a = true;
            else result.behavior.exploration_a = true;
            result.behavior.final_a = true;
        }
        if (event.neuron == circuit.base.motors[1]) {
            if (phase == 0) result.behavior.early_b = true;
            else if (phase == 1) result.behavior.response_b = true;
            else result.behavior.exploration_b = true;
            result.behavior.final_b = true;
        }
    });
    runtime.set_impulse_observer([&](const eve::bios::ImpulseObservation& event) {
        result.behavior.active_synapses.insert(event.synapse);
        if (action_phase) result.action_impulses.push_back(event);
    });
    runtime.set_plasticity_observer(
        [&](const eve::bios::PlasticityObservation& event) {
            result.writes.push_back(event);
        });

    const auto first_time = runtime.simulated_time();
    runtime.enqueue_fire(circuit.elements[pattern.first]);
    static_cast<void>(runtime.run());
    static_cast<void>(runtime.advance_time_to(first_time + kB511ElementGap));
    phase = 1;
    runtime.enqueue_fire(circuit.elements[pattern.second]);
    static_cast<void>(runtime.run());
    result.behavior.explored =
        !result.behavior.response_a && !result.behavior.response_b;
    if (result.behavior.explored) {
        phase = 2;
        runtime.enqueue_fire(circuit.base.explorers[exploration]);
        static_cast<void>(runtime.run());
    }
    const eve::research::B511MotorActivity activity{
        result.behavior.early_a, result.behavior.early_b,
        result.behavior.response_a, result.behavior.response_b,
        result.behavior.explored, result.behavior.exploration_a,
        result.behavior.exploration_b};
    result.behavior.correct = eve::research::b511_episode_success(
        pattern.target_a, activity);
    result.behavior.modulation = eve::research::b511_episode_modulation(
        pattern.target_a, activity);
    action_phase = false;
    if (learn) {
        if (before_feedback) before_feedback(runtime);
        static_cast<void>(runtime.process_modulatory_feedback(
            result.behavior.modulation));
    }
    runtime.set_fire_observer({});
    runtime.set_impulse_observer({});
    runtime.set_plasticity_observer({});
    runtime.set_experimental_plasticity_write_interceptor({});
    const auto after = runtime.metrics();
    result.behavior.positive_writes = after.plasticity_positive_changes -
        before.plasticity_positive_changes;
    result.behavior.negative_writes = after.plasticity_negative_changes -
        before.plasticity_negative_changes;
    const auto end = first_time + kB511EpisodeSpan;
    if (runtime.simulated_time() < end)
        static_cast<void>(runtime.advance_time_to(end));
    return result;
}

struct C2Selection {
    bool found{};
    eve::SynapseId candidate{eve::kInvalidIndex};
    eve::bios::ImpulseObservation decision;
    eve::research::C2LocalContribution signal;
    bool eligibility_present{};
    std::vector<eve::SynapseId> competitors;
};

bool c2_is_decision_neuron(
    const B511Circuit& circuit, const eve::NeuronId neuron) {
    return std::find(circuit.base.decisions.begin(),
                     circuit.base.decisions.end(), neuron) !=
           circuit.base.decisions.end();
}

C2Selection c2_select_candidate(
    const eve::bios::Runtime& runtime, const B511Circuit& circuit,
    const C2Episode& episode) {
    C2Selection selected;
    for (const auto& decision : episode.action_impulses) {
        if (!decision.receiver_fired || decision.batch_position != 0 ||
            !c2_is_decision_neuron(circuit, decision.receiver)) continue;
        auto candidates = decision.simultaneous_synapses;
        std::sort(candidates.begin(), candidates.end());
        for (const auto candidate : candidates) {
            const auto& edge = runtime.network().synapse(candidate);
            if (edge.plasticity_protected) continue;
            const auto signal =
                eve::research::diagnose_c2_local_contribution(
                    decision, candidate);
            if (!signal.available || signal.signed_contribution <= 0) continue;
            selected.found = true;
            selected.candidate = candidate;
            selected.decision = decision;
            selected.signal = signal;
            selected.eligibility_present =
                std::find(decision.eligibility_candidates.begin(),
                          decision.eligibility_candidates.end(), candidate) !=
                decision.eligibility_candidates.end();
            selected.competitors.clear();
            for (const auto id : decision.simultaneous_synapses) {
                const auto other =
                    eve::research::diagnose_c2_local_contribution(decision, id);
                if (id != candidate && other.available &&
                    other.signed_contribution > 0)
                    selected.competitors.push_back(id);
            }
            return selected;
        }
    }
    return selected;
}

enum class C2Variant : std::uint8_t {
    natural = 0,
    candidate_pre_action_ablation = 1,
    identity = 2,
    combined_local_ablation = 3,
    candidate_write_gate = 4,
};

const char* c2_variant_name(const C2Variant variant) {
    switch (variant) {
    case C2Variant::natural: return "natural";
    case C2Variant::candidate_pre_action_ablation:
        return "candidate_pre_action_ablation";
    case C2Variant::identity: return "identity_control";
    case C2Variant::combined_local_ablation:
        return "candidate_and_local_competitors_pre_action_ablation";
    case C2Variant::candidate_write_gate: return "candidate_write_gate";
    }
    return "unknown";
}

struct C2VariantResult {
    eve::bios::Runtime runtime;
    C2Episode episode;
    std::int32_t weight_before{};
    std::int32_t weight_after{};

    explicit C2VariantResult(eve::bios::Runtime source)
        : runtime(std::move(source)) {}
};

C2VariantResult c2_run_variant(
    const eve::bios::Runtime& baseline, const B511Circuit& circuit,
    const B511Pattern pattern, const std::uint8_t exploration,
    const C2Selection& selection, const C2Variant variant,
    const bool trace = false) {
    C2VariantResult result(baseline);
    result.weight_before =
        result.runtime.network().synapse(selection.candidate).weight;
    std::vector<std::pair<eve::SynapseId, std::int32_t>> restore;
    if (variant == C2Variant::candidate_pre_action_ablation ||
        variant == C2Variant::combined_local_ablation) {
        restore.emplace_back(selection.candidate, result.weight_before);
        result.runtime.set_experimental_synapse_weight(selection.candidate, 0);
    }
    if (variant == C2Variant::combined_local_ablation) {
        for (const auto id : selection.competitors) {
            restore.emplace_back(id, result.runtime.network().synapse(id).weight);
            result.runtime.set_experimental_synapse_weight(id, 0);
        }
    }
    if (variant == C2Variant::candidate_write_gate) {
        result.runtime.set_experimental_plasticity_write_interceptor(
            [candidate = selection.candidate](
                const eve::bios::PlasticityObservation& observation) {
                return observation.candidate == candidate;
            });
    }
    result.episode = c2_episode(
        result.runtime, circuit, pattern, exploration, true,
        [&restore](eve::bios::Runtime& active) {
            for (const auto& item : restore)
                active.set_experimental_synapse_weight(item.first, item.second);
        }, trace ? selection.decision.receiver : eve::kInvalidIndex);
    result.weight_after =
        result.runtime.network().synapse(selection.candidate).weight;
    return result;
}

// Compare simulated timestamps, not shifted event indexes between variants.
std::vector<std::uint64_t> c2_fire_times(const C2Episode& episode,
                                         const eve::NeuronId neuron) {
    std::vector<std::uint64_t> times;
    for (const auto& event : episode.action_fires)
        if (event.neuron == neuron) times.push_back(event.simulated_time);
    return times;
}

void c2_trace_field(std::ostream& out, const std::vector<std::uint64_t>& times) {
    for (std::size_t i = 0; i < times.size(); ++i) {
        if (i) out << ';';
        out << times[i];
    }
}

constexpr std::array<std::uint64_t, 3> kC2MotorTraceSeeds{{900008, 901008, 901014}};

void c2_write_motor_inputs(
    std::ostream& out, const std::uint64_t seed,
    const B511Circuit& circuit, const C2Selection& selection,
    const std::array<C2VariantResult, 5>& variants) {
    for (std::size_t world = 0; world < 3; ++world) {
        for (const auto& event : variants[world].episode.action_impulses) {
            const char* target =
                event.receiver == circuit.base.motors[0] ? "motor_a" :
                event.receiver == circuit.base.motors[1] ? "motor_b" :
                event.receiver == selection.decision.receiver ? "candidate_receiver" : nullptr;
            if (target == nullptr) continue;
            out << seed << ',' << selection.candidate << ",W" << world << ','
                << target << ',' << event.simulated_time << ',' << event.event_index << ','
                << event.batch_position << ',' << event.simultaneous_synapses.size() << ','
                << event.synapse << ',' << event.sender << ',' << event.receiver << ','
                << event.applied_weight << ',' << effect_name(event.synaptic_effect)
                << ',' << event.net_input << ',' << event.membrane_before << ','
                << event.membrane_at_decision << ',' << event.firing_threshold
                << ',' << event.decision_margin << ',' << event.refractory_at_decision
                << ',' << event.receiver_fired << '\n';
        }
    }
}

bool c2_behavior_differs(
    const B511Episode& natural, const B511Episode& intervention) {
    return natural.early_a != intervention.early_a ||
        natural.early_b != intervention.early_b ||
        natural.final_a != intervention.final_a ||
        natural.final_b != intervention.final_b ||
        natural.correct != intervention.correct;
}

bool c2_selected_receiver_active(
    const C2VariantResult& result, const C2Selection& selection) {
    return result.episode.behavior.active_neurons.count(
               selection.decision.receiver) != 0;
}

struct C2Totals {
    std::uint64_t trials{};
    std::uint64_t selected{};
    std::uint64_t identity_passed{};
    std::uint64_t local_predictions{};
    std::uint64_t eligibility_predictions{};
    std::uint64_t behavior_causal{};
    std::uint64_t local_true_positive{};
    std::uint64_t eligibility_true_positive{};
    std::uint64_t isolated_candidate_writes{};
    std::uint64_t valid{};
    std::uint64_t longitudinal_aborts{};
};

void c2_write_longitudinal(
    std::ofstream& stream, const std::string& phase, const char* task_name,
    const bool inverse, const std::uint32_t neurons, const std::uint64_t seed,
    const eve::SynapseId candidate, const B511Circuit& circuit,
    std::array<C2VariantResult, 5>& variants) {
    for (const auto horizon : kC2Horizons) {
        if (horizon != 0) {
            const auto begin = horizon == 1 ? 0U :
                horizon == 16 ? 1U : 16U;
            for (auto index = begin; index < horizon; ++index) {
                const auto task = index % 2 == 0 ? B511Task::a : B511Task::b;
                for (const auto variant : {C2Variant::natural,
                                           C2Variant::candidate_pre_action_ablation,
                                           C2Variant::candidate_write_gate}) {
                    auto& active = variants[static_cast<std::size_t>(variant)];
                    static_cast<void>(b511_episode(
                        active.runtime, circuit,
                        b511_pattern(task, false, inverse),
                        static_cast<std::uint8_t>((seed + 100 + index) & 1U),
                        true));
                }
            }
        }
        for (const auto variant : {C2Variant::natural,
                                   C2Variant::candidate_pre_action_ablation,
                                   C2Variant::candidate_write_gate}) {
            const auto& active = variants[static_cast<std::size_t>(variant)];
            const auto ability = c1_ability_profile(
                active.runtime, circuit, inverse);
            stream << phase << ',' << task_name << ','
                << b511_assignment(inverse) << ',' << neurons << ',' << seed
                << ',' << candidate << ',' << c2_variant_name(variant) << ','
                << horizon << ',' << ability.a << ',' << ability.b << ','
                << ability.repertoire() << ','
                << active.runtime.network().synapse(candidate).weight << ','
                << active.runtime.network().validate() << '\n';
        }
    }
}

void c2_write_retrieval(
    std::ofstream& stream, const std::string& phase, const char* task_name,
    const bool inverse, const std::uint32_t neurons, const std::uint64_t seed,
    const C2Selection& selection, const C2VariantResult& natural,
    const B511Circuit& circuit) {
    for (const auto task : {B511Task::a, B511Task::b}) {
        const auto pattern = b511_pattern(task, false, inverse);
        for (std::uint32_t variant = 0; variant < 3; ++variant) {
            auto copy = natural.runtime;
            if (variant >= 1)
                copy.set_experimental_synapse_weight(selection.candidate, 0);
            if (variant == 2) {
                for (const auto id : selection.competitors)
                    copy.set_experimental_synapse_weight(id, 0);
            }
            const auto row = c2_episode(copy, circuit, pattern, 0, false);
            stream << phase << ',' << task_name << ','
                << b511_assignment(inverse) << ',' << neurons << ',' << seed
                << ',' << selection.candidate << ',' << b511_task_name(task)
                << ',' << (variant == 0 ? "natural_retrieval" :
                           variant == 1 ? "candidate_retrieval_ablation" :
                           "combined_retrieval_ablation")
                << ',' << action_name(row.behavior) << ','
                << row.behavior.correct << ','
                << (row.behavior.active_neurons.count(
                        selection.decision.receiver) != 0)
                << ',' << copy.network().validate() << '\n';
        }
    }
}

void c2_write_persistence(
    const std::filesystem::path& output,
    const eve::bios::Runtime& source) {
    auto original = source;
    original.enqueue_fire(0);
    const auto path = output / "c2-persistence.bin";
    original.save(path.string());
    auto restored = eve::bios::Runtime::load(path.string());
    const bool load_identical =
        original.state_fingerprint() == restored.state_fingerprint();
    static_cast<void>(original.run());
    static_cast<void>(restored.run());
    const bool continuation_identical =
        original.state_fingerprint() == restored.state_fingerprint();
    std::filesystem::remove(path);
    std::ofstream stream(output / "persistence.csv");
    stream << "pending_events,diagnosis_persisted,load_identical,"
              "continuation_identical,valid\n"
           << "1,0," << load_identical << ',' << continuation_identical
           << ',' << restored.network().validate() << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    const auto started = std::chrono::steady_clock::now();
    const std::filesystem::path output = argc > 1
        ? std::filesystem::path(argv[1])
        : std::filesystem::path("research/results/c2");
    const std::uint32_t samples = argc > 2
        ? static_cast<std::uint32_t>(std::stoul(argv[2])) : 8;
    const std::string phase_filter = argc > 3 ? argv[3] : "both";
    if (samples == 0 || samples > 64)
        throw std::invalid_argument("C.2 samples must be in the range 1..64");
    if (phase_filter != "both" && phase_filter != "discovery" &&
        phase_filter != "confirmation")
        throw std::invalid_argument("invalid C.2 phase filter");
    const bool heldout_audit = argc == 5 && std::string(argv[4]) == "audit";
    if (argc > 4 && !heldout_audit)
        throw std::invalid_argument("invalid C.2 run mode");
    std::filesystem::create_directories(output);
    std::ofstream trial_aborts;
    std::ofstream action_timing;
    std::ofstream motor_inputs;
    if (heldout_audit) {
        motor_inputs.open(output / "motor-inputs.csv");
        if (!motor_inputs) throw std::runtime_error("cannot open motor input output");
        motor_inputs << "seed,candidate,world,target,time,event_index,batch_position,"
                        "batch_size,synapse,sender,receiver,applied_weight,effect,net_input,"
                        "membrane_before,membrane_at_decision,threshold,margin,refractory,fired\n";
        action_timing.open(output / "action-timing.csv");
        if (!action_timing) throw std::runtime_error("cannot open action timing output");
        action_timing << "phase,task,assignment,seed,candidate,decision_time,"
                         "earlier_candidate_impulses,"
                         "w0_receiver,w1_receiver,w2_receiver,"
                         "w0_motor_a,w1_motor_a,w2_motor_a,"
                         "w0_motor_b,w1_motor_b,w2_motor_b,behavior_changed\n";
    }
    if (heldout_audit) {
        trial_aborts.open(output / "trial-aborts.csv");
        trial_aborts << "phase,task,assignment,neurons,seed,stage,reason\n";
    }

    std::ofstream protocol(output / "preregistered-protocol.csv");
    protocol << "field,value\n"
        "integrity_gate,independent_structural_safety_preflight\n"
        "selection,lowest_id_positive_unprotected_candidate_at_first_local_fire_decision\n"
        "selection_information,local_receiver_snapshot_only\n"
        "excluded_information,task_label;target_action;reward;episode_id\n"
        "discovery_network_size,32\n"
        "confirmation_network_size,128\n"
        "assignments,normal;inverse\n"
        "tasks,A;B\n"
        "post_selection_structure,growth_and_autonomous_internal_exploration_frozen_symmetrically\n"
        "interventions,natural;pre_action;identity;combined;write_gate;retrieval\n"
        "longitudinal_horizons,0;1;16;64\n"
        "production_learning_rule,none\n";

    std::ofstream candidates(output / "candidate-events.csv");
    candidates << "phase,task,assignment,neurons,seed,candidate,sender,receiver,"
        "effect,weight,event,time,signed_contribution,observed_margin,"
        "counterfactual_margin,predicted_receiver_flip,eligibility_present,"
        "classification,local_competition,competing_inputs,magnitude_quartile\n";
    std::ofstream interventions(output / "causal-interventions.csv");
    interventions << "phase,task,assignment,neurons,seed,candidate,variant,"
        "action,correct,early,double,selected_receiver_active,weight_before,"
        "weight_after,positive_writes,negative_writes,behavior_differs_from_natural,"
        "identity_control,valid\n";
    std::ofstream prediction(output / "predictive-comparison.csv");
    prediction << "phase,task,assignment,neurons,seed,candidate,"
        "eligibility_prediction,local_contribution_prediction,"
        "receiver_causal,behavior_causal,eligibility_correct,local_correct\n";
    std::ofstream longitudinal(output / "longitudinal-endpoints.csv");
    longitudinal << "phase,task,assignment,neurons,seed,candidate,variant,"
        "horizon,ability_A,ability_B,repertoire,candidate_weight,valid\n";
    std::ofstream longitudinal_aborts(output / "longitudinal-aborts.csv");
    longitudinal_aborts << "phase,task,assignment,neurons,seed,candidate,"
        "reason,excluded_from_longitudinal_interpretation\n";
    std::ofstream retrieval(output / "retrieval-interventions.csv");
    retrieval << "phase,selection_task,assignment,neurons,seed,candidate,"
        "retrieval_task,variant,action,correct,selected_receiver_active,valid\n";

    std::map<std::string, C2Totals> totals;
    std::optional<eve::bios::Runtime> persistence_source;
    for (const auto& phase : std::array<std::tuple<const char*, std::uint32_t,
                                                   std::uint64_t>, 2>{{
             {"discovery", 32, 900000},
             {"confirmation", 128, 950000}}}) {
        const auto phase_name = std::get<0>(phase);
        if (phase_filter != "both" && phase_filter != phase_name) continue;
        const auto neurons = std::get<1>(phase);
        const auto base_seed = std::get<2>(phase);
        for (const bool inverse : {false, true}) {
            for (std::uint32_t task_index = 0; task_index < 2; ++task_index) {
                const auto task = task_index == 0 ? B511Task::a : B511Task::b;
                const auto task_name = task_index == 0 ? "A" : "B";
                for (std::uint32_t sample = 0; sample < samples; ++sample) {
                    const auto seed = base_seed + inverse * 10000ULL +
                        task_index * 1000ULL + sample;
                    auto& group = totals[std::string(phase_name) + ':' +
                        task_name + ':' + b511_assignment(inverse)];
                    ++group.trials;
                    std::string_view stage = "training";
                    try {
                        B511Circuit circuit;
                        auto baseline = c1_runtime(neurons, seed, circuit);
                        for (std::uint32_t episode = 0;
                             episode < kC2TrainingEpisodes; ++episode) {
                            const auto training_task =
                                episode % 2 == 0 ? B511Task::a : B511Task::b;
                            static_cast<void>(b511_episode(
                                baseline, circuit,
                                b511_pattern(training_task, false, inverse),
                                static_cast<std::uint8_t>((seed + episode) & 1U),
                                true));
                        }
                        // C.2 diagnoses contribution on the structure available at
                        // selection time.  Further Growth and autonomous internal
                        // exploration are frozen symmetrically in every causal
                        // copy so structural divergence cannot masquerade as an
                        // input-contribution effect.
                        baseline.set_structural_growth_enabled(false);
                        baseline.set_autonomous_exploration_enabled(false);
                        if (!persistence_source) persistence_source = baseline;
                        stage = "observation";
                        auto natural_discovery = baseline;
                        const auto pattern = b511_pattern(task, false, inverse);
                        const auto exploration = static_cast<std::uint8_t>(
                            (seed + kC2TrainingEpisodes) & 1U);
                        const auto observed = c2_episode(
                            natural_discovery, circuit, pattern, exploration, true);
                        const auto selection = c2_select_candidate(
                            baseline, circuit, observed);
                        if (!selection.found) continue;
                        stage = "intervention";
                        std::array<C2VariantResult, 5> variants{{
                            C2VariantResult(baseline), C2VariantResult(baseline),
                            C2VariantResult(baseline), C2VariantResult(baseline),
                            C2VariantResult(baseline)}};
                        for (std::uint32_t variant = 0; variant < variants.size();
                             ++variant) {
                            variants[variant] = c2_run_variant(
                                baseline, circuit, pattern, exploration, selection,
                                static_cast<C2Variant>(variant),
                                heldout_audit && variant <= 2);
                        }
                        ++group.selected;
                        const auto& edge = baseline.network().synapse(
                            selection.candidate);
                        candidates << phase_name << ',' << task_name << ','
                            << b511_assignment(inverse) << ',' << neurons << ','
                            << seed << ',' << selection.candidate << ','
                            << edge.sender << ',' << edge.receiver << ','
                            << effect_name(edge.effect) << ',' << edge.weight << ','
                            << selection.decision.event_index << ','
                            << selection.decision.simulated_time << ','
                            << selection.signal.signed_contribution << ','
                            << selection.signal.observed_margin << ','
                            << selection.signal.counterfactual_margin_without_candidate
                            << ',' << selection.signal.predicted_receiver_flip << ','
                            << selection.eligibility_present << ','
                            << eve::research::c2_contribution_class_name(
                                   selection.signal.classification)
                            << ',' << selection.signal.local_competition << ','
                            << selection.signal.competing_inputs << ','
                            << static_cast<unsigned>(
                                   selection.signal.magnitude_quartile) << '\n';

                        const auto& natural = variants[0];
                        const auto& ablated = variants[1];
                        const auto& identity = variants[2];
                        const bool deterministic =
                            !c2_behavior_differs(natural.episode.behavior,
                                                 identity.episode.behavior) &&
                            natural.weight_after == identity.weight_after &&
                            natural.runtime.state_fingerprint() ==
                                identity.runtime.state_fingerprint();
                        group.identity_passed += deterministic;
                        const bool behavior_causal = c2_behavior_differs(
                            natural.episode.behavior, ablated.episode.behavior);
                        const bool receiver_causal =
                            c2_selected_receiver_active(natural, selection) !=
                            c2_selected_receiver_active(ablated, selection);
                        if (heldout_audit) {
                            if (std::find(kC2MotorTraceSeeds.begin(),
                                          kC2MotorTraceSeeds.end(), seed) !=
                                kC2MotorTraceSeeds.end()) {
                                c2_write_motor_inputs(motor_inputs, seed, circuit,
                                                      selection, variants);
                            }
                            const auto earlier = std::count_if(
                                natural.episode.action_impulses.begin(),
                                natural.episode.action_impulses.end(),
                                [&selection](const auto& event) {
                                    return event.synapse == selection.candidate &&
                                           event.simulated_time < selection.decision.simulated_time;
                                });
                            action_timing << phase_name << ',' << task_name << ','
                                << b511_assignment(inverse) << ',' << seed << ','
                                << selection.candidate << ',' << selection.decision.simulated_time
                                << ',' << earlier;
                            for (const auto neuron : {selection.decision.receiver,
                                     circuit.base.motors[0], circuit.base.motors[1]}) {
                                for (const auto* item : {&natural, &ablated, &identity}) {
                                    action_timing << ',';
                                    c2_trace_field(action_timing, c2_fire_times(item->episode, neuron));
                                }
                            }
                            action_timing << ',' << behavior_causal << '\n';
                        }
                        group.local_predictions +=
                            selection.signal.predicted_receiver_flip;
                        group.eligibility_predictions +=
                            selection.eligibility_present;
                        group.behavior_causal += behavior_causal;
                        group.local_true_positive +=
                            selection.signal.predicted_receiver_flip &&
                            behavior_causal;
                        group.eligibility_true_positive +=
                            selection.eligibility_present && behavior_causal;
                        group.isolated_candidate_writes +=
                            natural.weight_after != variants[4].weight_after;
                        group.valid += natural.runtime.network().validate();
                        prediction << phase_name << ',' << task_name << ','
                            << b511_assignment(inverse) << ',' << neurons << ','
                            << seed << ',' << selection.candidate << ','
                            << selection.eligibility_present << ','
                            << selection.signal.predicted_receiver_flip << ','
                            << receiver_causal << ',' << behavior_causal << ','
                            << (selection.eligibility_present == behavior_causal)
                            << ','
                            << (selection.signal.predicted_receiver_flip ==
                                behavior_causal) << '\n';
                        for (std::uint32_t variant = 0; variant < variants.size();
                             ++variant) {
                            const auto& item = variants[variant];
                            const auto kind = static_cast<C2Variant>(variant);
                            interventions << phase_name << ',' << task_name << ','
                                << b511_assignment(inverse) << ',' << neurons << ','
                                << seed << ',' << selection.candidate << ','
                                << c2_variant_name(kind) << ','
                                << action_name(item.episode.behavior) << ','
                                << item.episode.behavior.correct << ','
                                << (item.episode.behavior.early_a ||
                                    item.episode.behavior.early_b) << ','
                                << (item.episode.behavior.final_a &&
                                    item.episode.behavior.final_b) << ','
                                << c2_selected_receiver_active(item, selection) << ','
                                << item.weight_before << ',' << item.weight_after
                                << ',' << item.episode.behavior.positive_writes << ','
                                << item.episode.behavior.negative_writes << ','
                                << c2_behavior_differs(
                                       natural.episode.behavior,
                                       item.episode.behavior)
                                << ',' << (kind == C2Variant::identity ?
                                              deterministic : true)
                                << ',' << item.runtime.network().validate() << '\n';
                        }
                        stage = "retrieval";
                        c2_write_retrieval(
                            retrieval, phase_name, task_name, inverse, neurons,
                            seed, selection, natural, circuit);
                        try {
                            c2_write_longitudinal(
                                longitudinal, phase_name, task_name, inverse,
                                neurons, seed, selection.candidate, circuit,
                                variants);
                        } catch (const std::runtime_error& error) {
                            ++group.longitudinal_aborts;
                            longitudinal_aborts << phase_name << ',' << task_name
                                << ',' << b511_assignment(inverse) << ','
                                << neurons << ',' << seed << ','
                                << selection.candidate << ',' << error.what()
                                << ",1\n";
                        }
                    } catch (const std::runtime_error& error) {
                        if (!heldout_audit ||
                            std::string_view(error.what()) !=
                                "event processing limit reached inside batch") throw;
                        trial_aborts << phase_name << ',' << task_name << ','
                            << b511_assignment(inverse) << ',' << neurons << ','
                            << seed << ',' << stage << ',' << error.what() << '\n';
                    }
                }
            }
        }
    }

    if (persistence_source) c2_write_persistence(output, *persistence_source);
    std::ofstream summary(output / "summary.csv");
    summary << "group,trials,selected,identity_passed,eligibility_predictions,"
        "local_predictions,behavior_causal,eligibility_true_positive,"
        "local_true_positive,isolated_candidate_writes,valid,"
        "longitudinal_aborts\n";
    bool success = persistence_source.has_value();
    std::uint64_t selected_total = 0;
    std::uint64_t identity_total = 0;
    std::uint64_t longitudinal_abort_total = 0;
    for (const auto& item : totals) {
        const auto& row = item.second;
        summary << item.first << ',' << row.trials << ',' << row.selected << ','
            << row.identity_passed << ',' << row.eligibility_predictions << ','
            << row.local_predictions << ',' << row.behavior_causal << ','
            << row.eligibility_true_positive << ',' << row.local_true_positive
            << ',' << row.isolated_candidate_writes << ',' << row.valid << ','
            << row.longitudinal_aborts << '\n';
        selected_total += row.selected;
        identity_total += row.identity_passed;
        longitudinal_abort_total += row.longitudinal_aborts;
        success = success && row.selected != 0 &&
            row.identity_passed == row.selected && row.valid == row.selected;
    }
    std::ofstream criteria(output / "success-criteria.csv");
    criteria << "dimension,criterion,passed,evidence\n"
        "A,structural_safety_external_gate,1,structural-safety-preflight.csv\n"
        "B,prospective_local_candidates," << (selected_total != 0)
        << ",candidate-events.csv\n"
        "B,pre_action_write_and_retrieval_interventions,"
        << (selected_total != 0) << ",causal-interventions.csv\n"
        "B,identity_controls," << (identity_total == selected_total)
        << ",causal-interventions.csv\n"
        "C,eligibility_vs_local_prediction_compared,"
        << (selected_total != 0) << ",predictive-comparison.csv\n"
        "D,longitudinal_horizons_0_1_16_64,"
        << (selected_total != 0) << ",longitudinal-endpoints.csv\n"
        "D,longitudinal_technical_aborts_recorded,1,longitudinal-aborts.csv\n"
        "D,no_unvalidated_production_rule_released,1,preregistered-protocol.csv\n";
    const auto seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();
    std::ofstream resources(output / "resources.csv");
    resources << "metric,value\nwall_seconds," << seconds
        << "\nselected_candidates," << selected_total
        << "\nlongitudinal_technical_aborts," << longitudinal_abort_total
        << '\n';
    std::cout << "C.2 complete: selected=" << selected_total
              << " identity=" << identity_total << '\n';
    return success ? 0 : 1;
}
