// Report 062: mask one grown cross-relay edge only during the first cue.
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    const bool rescue = argc == 5 && std::string(argv[4]) == "--relay5-rescue";
    const bool extended = (argc == 3 || argc == 4 || rescue) &&
        std::string(argv[1]) == "--motor-inlet-control";
    if (argc != 1 && !extended)
        throw std::invalid_argument(
            "usage: [--motor-inlet-control pre-q.csv [q-decisions.csv [--relay5-rescue]]]");
    std::ofstream snapshots, q_decisions;
    if (extended) {
        snapshots.open(argv[2]);
        if (!snapshots) throw std::runtime_error("could not write pre-Q snapshots");
        snapshots << "arm,neuron,membrane,threshold,input_count,refractory,recovery_generation,"
            "recovery_time,relaxation_generation,relaxation_time,incoming_id_weight_activity,"
            "local_events,eligibility_generation,eligibility_count,context_trace_count\n";
    }
    if (argc >= 4) {
        q_decisions.open(argv[3]);
        if (!q_decisions) throw std::runtime_error("could not write Q decisions");
        q_decisions << "arm,receiver,first_event,time,input_edges,applied_weights,membrane_before,"
            "excitation,inhibition,net_input,membrane_at_decision,threshold,margin,"
            "refractory_before,fired,suppressed\n";
    }
    constexpr std::uint64_t seed = 2740322;
    constexpr std::uint32_t case_episode = 8;
    constexpr eve::SynapseId candidate = 43;
    const std::string task = "mixed_A_B";
    B511Circuit circuit;
    auto baseline = c1_runtime(32, seed, circuit);
    const auto initial_edges = baseline.network().synapse_count();
    const auto pattern = [&](std::uint32_t ep) {
        return b511_pattern(c1_task_for_episode(task, ep), false, false);
    };
    const auto explore = [&](std::uint32_t ep) {
        return static_cast<std::uint8_t>((seed + ep) & 1U);
    };
    for (std::uint32_t ep = 0; ep < case_episode; ++ep)
        static_cast<void>(b511_episode(baseline, circuit, pattern(ep),
            explore(ep), c1_learning_enabled(task, ep)));
    const auto edge = baseline.network().synapse(candidate);
    if (candidate < initial_edges || edge.weight != 1 || edge.sender != 4 ||
        edge.receiver != 5 || !pattern(case_episode).target_a)
        throw std::runtime_error("archive starting condition differs");

    constexpr eve::SynapseId motor_b = 8;
    const auto b_edge = baseline.network().synapse(motor_b);
    if (b_edge.sender != 5 || b_edge.receiver != 7 || b_edge.weight != 2)
        throw std::runtime_error("archive B inlet differs");

    std::string natural_trace;
    std::uint64_t natural_state = 0;
    std::cout << "arm,early_a,early_b,response_a,response_b,explored,exploration_a,"
        "exploration_b,correct,feedback,weight_before_p,weight_before_q,"
        "weight_after_q,weight_at_end,trace_matches_natural,state_matches_natural\n";
    std::cerr << "arm,phase,event,time,kind,neuron,sender,edge,applied_weight,"
        "membrane_before,membrane_at_decision,refractory_before,fired\n";
    std::vector<std::string> arms{"natural", "sham", "mask_phase0"};
    if (extended) {
        arms.push_back("sham_motor8");
        arms.push_back("mask_motor8");
    }
    if (rescue) {
        arms.push_back("sham_relay5");
        arms.push_back("rescue_relay5");
    }
    std::string masked_trace;
    std::uint64_t masked_state = 0, masked_pre_q_state = 0;
    for (const auto& arm : arms) {
        const auto intervened = (arm == "sham_motor8" || arm == "mask_motor8")
            ? motor_b : candidate;
        const auto original_weight = baseline.network().synapse(intervened).weight;
        const bool relay_probe = arm == "sham_relay5" || arm == "rescue_relay5";
        const bool mask = arm == "mask_phase0" || arm == "mask_motor8" || relay_probe;
        auto run = baseline;
        std::ostringstream trace;
        run.set_trace_stream(&trace);
        if (arm != "natural")
            run.set_experimental_synapse_weight(intervened, mask ? 0 : original_weight);
        const auto before_p = run.network().synapse(intervened).weight;
        std::int32_t before_q = -1, after_q = -1;
        std::array<std::uint64_t, 4> first_motor_fire{};
        std::array<std::uint64_t, 2> first_candidate_input{};
        const auto row = b511_episode(run, circuit, pattern(case_episode),
            explore(case_episode), true, true, kB511ElementGap, {},
            [&](std::uint8_t phase, const eve::bios::FireObservation& f) {
                if (f.neuron > 7 || f.neuron == 2 || f.neuron == 3) return;
                if (phase < 2 && (f.neuron == 6 || f.neuron == 7)) {
                    auto& event = first_motor_fire[2 * phase + f.neuron - 6];
                    if (!event) event = f.event_index;
                }
                std::cerr << arm << ',' << static_cast<int>(phase) << ',' << f.event_index
                    << ',' << f.simulated_time << ",fire," << f.neuron << ",,,,,,,\n";
            },
            [&](std::uint8_t phase, const eve::bios::ImpulseObservation& e) {
                if (e.receiver < 4 || e.receiver > 7) return;
                // Emit one row per receiver-local decision, not one row per delivery.
                if (q_decisions.is_open() && phase == 1 && e.batch_position == 0) {
                    if (e.simultaneous_synapses.empty() ||
                        e.simultaneous_synapses.size() != e.simultaneous_applied_weights.size() ||
                        e.simultaneous_synapses.front() != e.synapse)
                        throw std::runtime_error("inconsistent decision observation");
                    std::ostringstream weights;
                    bool first = true;
                    for (const auto weight : e.simultaneous_applied_weights) {
                        if (!first) weights << ';';
                        weights << weight;
                        first = false;
                    }
                    q_decisions << arm << ',' << e.receiver << ',' << e.event_index << ','
                        << e.simulated_time << ',' << join_ids(e.simultaneous_synapses) << ','
                        << weights.str() << ',' << e.membrane_before << ',' << e.excitatory_contribution
                        << ',' << e.inhibitory_contribution << ',' << e.net_input << ','
                        << e.membrane_at_decision << ',' << e.firing_threshold << ','
                        << e.decision_margin << ',' << e.refractory_before << ','
                        << e.receiver_fired << ',' << e.firing_suppressed << '\n';
                }
                if (e.synapse == intervened && phase < 2) {
                    const auto expected = phase == 0 && mask ? 0 : original_weight;
                    if (e.applied_weight != expected)
                        throw std::runtime_error("wrong effective weight at delivery");
                }
                if (e.synapse == candidate && phase < 2 && !first_candidate_input[phase])
                    first_candidate_input[phase] = e.event_index;
                std::cerr << arm << ',' << static_cast<int>(phase) << ',' << e.event_index
                    << ',' << e.simulated_time << ",impulse," << e.receiver << ',' << e.sender
                    << ',' << e.synapse << ',' << e.applied_weight << ',' << e.membrane_before
                    << ',' << e.membrane_at_decision << ',' << e.refractory_before
                    << ',' << e.receiver_fired << '\n';
            },
            [&](eve::bios::Runtime& active, bool entering) {
                if (entering) {
                    if (arm != "natural")
                        active.set_experimental_synapse_weight(intervened, original_weight);
                    const auto& net = active.network();
                    before_q = net.synapse(intervened).weight;
                    if (rescue && (arm == "mask_phase0" || relay_probe)) {
                        const auto before = active.state_fingerprint();
                        if (net.neuron(5).membrane_potential != 1)
                            throw std::runtime_error("masked pre-Q residual membrane differs");
                        if (arm == "mask_phase0") {
                            masked_pre_q_state = before;
                        } else {
                            if (before != masked_pre_q_state)
                                throw std::runtime_error("relay probe diverged before probe");
                            const bool intervene = arm == "rescue_relay5";
                            active.set_experimental_neuron_membrane(5, intervene ? 0 : 1);
                            if (intervene == (active.state_fingerprint() == before))
                                throw std::runtime_error("unexpected state fingerprint after probe");
                            auto undo = active;
                            undo.set_experimental_neuron_membrane(5, 1);
                            if (undo.state_fingerprint() != before)
                                throw std::runtime_error("restoring membrane did not restore pre-Q state");
                        }
                    }
                    if (extended) {
                        for (eve::NeuronId id = 4; id <= 7; ++id) {
                            const auto& n = net.neuron(id);
                            snapshots << arm << ',' << id << ',' << n.membrane_potential
                                << ',' << n.firing_threshold << ',' << n.input_event_count
                                << ',' << n.refractory_events_remaining << ',' << n.recovery_generation
                                << ',' << n.scheduled_recovery_time << ',' << n.subthreshold_relaxation_generation
                                << ',' << n.scheduled_subthreshold_relaxation_time << ',';
                            bool first = true;
                            for (const auto in : net.incoming_synapses(id)) {
                                const auto& w = net.synapse(in);
                                if (!first) snapshots << ';';
                                first = false;
                                snapshots << in << ':' << w.weight << ':' << w.activity_count;
                            }
                            snapshots << ',' << join_ids(net.local_event_memory(id)) << ','
                                << net.eligibility_generation(id) << ',' << net.eligibility_records(id).size()
                                << ',' << net.context_traces(id).size() << '\n';
                        }
                    }
                } else {
                    after_q = active.network().synapse(intervened).weight;
                }
            });
        run.set_trace_stream(nullptr);
        const auto state = run.state_fingerprint();
        if (arm == "natural") {
            natural_trace = trace.str();
            natural_state = state;
            if (natural_trace.empty() ||
                first_motor_fire != std::array<std::uint64_t, 4>{345, 350, 363, 368} ||
                first_candidate_input != std::array<std::uint64_t, 2>{340, 357} ||
                row.explored || row.correct || row.modulation != -1)
                throw std::runtime_error("natural replay differs from archive");
        }
        if (rescue && arm == "mask_phase0") {
            masked_trace = trace.str();
            masked_state = state;
        }
        if (arm == "sham_relay5" &&
            (trace.str() != masked_trace || state != masked_state))
            throw std::runtime_error("invalid sham for masked relay state");
        const bool same_trace = trace.str() == natural_trace;
        const bool same_state = state == natural_state;
        if (((arm == "sham" || arm == "sham_motor8") && (!same_trace || !same_state)) ||
            before_q != original_weight || !run.network().validate())
            throw std::runtime_error("invalid control or failed weight restoration");
        std::cout << arm << ',' << row.early_a << ',' << row.early_b << ','
            << row.response_a << ',' << row.response_b << ',' << row.explored << ','
            << row.exploration_a << ',' << row.exploration_b << ',' << row.correct << ','
            << static_cast<int>(row.modulation) << ',' << before_p << ',' << before_q
            << ',' << after_q << ',' << run.network().synapse(intervened).weight
            << ',' << same_trace << ',' << same_state << '\n';
    }
}
