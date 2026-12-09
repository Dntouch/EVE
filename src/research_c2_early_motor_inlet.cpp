// Reuse the exact C.1 cohort generator and B511 episode, without changing runtime.
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main() {
    constexpr std::uint64_t seed = 2720322;
    constexpr std::uint32_t case_episode = 10;
    constexpr eve::SynapseId candidate = 6;
    const std::string task = "P_to_Q_or_R";
    B511Circuit circuit;
    auto baseline = c1_runtime(32, seed, circuit);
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
    if (edge.weight != 2 || edge.sender != 4 || edge.receiver != 6)
        throw std::runtime_error("archive edge missing at episode start");

    std::string natural_trace;
    std::uint64_t natural_final = 0, natural_network = 0;
    std::cout << "arm,phase0_edge_deliveries,first_later_edge_delivery,"
        "early_a_event,later_a_event,early_a,early_b,response_a,response_b,"
        "explored,exploration_a,exploration_b,correct,feedback,weight_after,"
        "trace_matches_natural,state_matches_natural,network_matches_natural,"
        "new_positive_candidates,new_zero_candidates\n";
    std::cerr << "arm,phase,event,weight,membrane_before,membrane_at_decision,refractory_before,fired\n";
    for (const std::string arm : {"natural", "sham", "mask_phase0"}) {
        auto run = baseline;
        std::ostringstream trace;
        run.set_trace_stream(&trace);
        std::function<void(eve::bios::Runtime&, bool)> gate;
        if (arm != "natural") {
            run.set_experimental_synapse_weight(candidate, arm == "sham" ? edge.weight : 0);
            gate = [&](eve::bios::Runtime& active, bool entering) {
                if (entering) active.set_experimental_synapse_weight(candidate, edge.weight);
            };
        }
        std::size_t phase0 = 0;
        std::uint64_t next_input = 0, early_fire = 0, later_fire = 0;
        const auto row = b511_episode(run, circuit, pattern(case_episode),
            explore(case_episode), true, true, kB511ElementGap, {},
            [&](std::uint8_t phase, const eve::bios::FireObservation& f) {
                if (f.neuron != circuit.base.motors[0]) return;
                if (phase == 0 && !early_fire) early_fire = f.event_index;
                if (phase != 0 && !later_fire) later_fire = f.event_index;
            },
            [&](std::uint8_t phase, const eve::bios::ImpulseObservation& e) {
                if (e.synapse != candidate) return;
                const auto expected = phase == 0 && arm == "mask_phase0" ? 0 : edge.weight;
                if (e.applied_weight != expected)
                    throw std::runtime_error("wrong effective weight at delivery");
                std::cerr << arm << ',' << static_cast<int>(phase) << ',' << e.event_index
                    << ',' << e.applied_weight << ',' << e.membrane_before << ','
                    << e.membrane_at_decision << ',' << e.refractory_before << ','
                    << e.receiver_fired << '\n';
                if (phase == 0) ++phase0;
                else if (!next_input) next_input = e.event_index;
            }, gate);
        run.set_trace_stream(nullptr);
        const auto fingerprint = run.state_fingerprint();
        if (arm == "natural") {
            natural_trace = trace.str();
            natural_final = fingerprint;
            natural_network = run.network().state_fingerprint();
            if (natural_trace.empty() || phase0 != 1 || early_fire != 434 ||
                next_input != 442 || later_fire != 445 || !row.response_a || row.explored ||
                row.correct || row.modulation != -1)
                throw std::runtime_error("natural replay differs from archive");
        }
        const bool same_trace = trace.str() == natural_trace;
        const bool same_state = fingerprint == natural_final;
        if (arm == "sham" && (!same_trace || !same_state))
            throw std::runtime_error("invalid sham");
        if (!run.network().validate()) throw std::runtime_error("invalid network");
        std::cout << arm << ',' << phase0 << ',' << next_input << ',' << early_fire
            << ',' << later_fire << ',' << row.early_a << ',' << row.early_b
            << ',' << row.response_a << ',' << row.response_b << ',' << row.explored
            << ',' << row.exploration_a << ',' << row.exploration_b << ',' << row.correct
            << ',' << static_cast<int>(row.modulation) << ','
            << run.network().synapse(candidate).weight << ',' << same_trace << ','
            << same_state << ',' << (run.network().state_fingerprint() == natural_network)
            << ',' << run.metrics().eligibility_positive_candidates -
                       baseline.metrics().eligibility_positive_candidates
            << ',' << run.metrics().eligibility_zero_weight_candidates -
                       baseline.metrics().eligibility_zero_weight_candidates << '\n';
    }
}
