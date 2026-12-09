// Report 062: mask one grown cross-relay edge only during the first cue.
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main() {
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

    std::string natural_trace;
    std::uint64_t natural_state = 0;
    std::cout << "arm,early_a,early_b,response_a,response_b,explored,exploration_a,"
        "exploration_b,correct,feedback,weight_before_p,weight_before_q,"
        "weight_after_q,weight_at_end,trace_matches_natural,state_matches_natural\n";
    std::cerr << "arm,phase,event,time,kind,neuron,sender,edge,applied_weight,"
        "membrane_before,membrane_at_decision,refractory_before,fired\n";
    for (const std::string arm : {"natural", "sham", "mask_phase0"}) {
        auto run = baseline;
        std::ostringstream trace;
        run.set_trace_stream(&trace);
        if (arm != "natural")
            run.set_experimental_synapse_weight(candidate, arm == "sham" ? edge.weight : 0);
        const auto before_p = run.network().synapse(candidate).weight;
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
                if (e.synapse == candidate && phase < 2) {
                    const auto expected = phase == 0 && arm == "mask_phase0" ? 0 : edge.weight;
                    if (e.applied_weight != expected)
                        throw std::runtime_error("wrong effective weight at delivery");
                    if (!first_candidate_input[phase])
                        first_candidate_input[phase] = e.event_index;
                }
                std::cerr << arm << ',' << static_cast<int>(phase) << ',' << e.event_index
                    << ',' << e.simulated_time << ",impulse," << e.receiver << ',' << e.sender
                    << ',' << e.synapse << ',' << e.applied_weight << ',' << e.membrane_before
                    << ',' << e.membrane_at_decision << ',' << e.refractory_before
                    << ',' << e.receiver_fired << '\n';
            },
            [&](eve::bios::Runtime& active, bool entering) {
                if (entering) {
                    if (arm != "natural")
                        active.set_experimental_synapse_weight(candidate, edge.weight);
                    before_q = active.network().synapse(candidate).weight;
                } else {
                    after_q = active.network().synapse(candidate).weight;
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
        const bool same_trace = trace.str() == natural_trace;
        const bool same_state = state == natural_state;
        if ((arm == "sham" && (!same_trace || !same_state)) ||
            before_q != edge.weight || !run.network().validate())
            throw std::runtime_error("invalid control or failed weight restoration");
        std::cout << arm << ',' << row.early_a << ',' << row.early_b << ','
            << row.response_a << ',' << row.response_b << ',' << row.explored << ','
            << row.exploration_a << ',' << row.exploration_b << ',' << row.correct << ','
            << static_cast<int>(row.modulation) << ',' << before_p << ',' << before_q
            << ',' << after_q << ',' << run.network().synapse(candidate).weight
            << ',' << same_trace << ',' << same_state << '\n';
    }
}
