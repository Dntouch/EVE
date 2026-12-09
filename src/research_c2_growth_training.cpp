// Training intervention: external fallback schedule x growth x autonomous exploration.
#include <random>
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    const bool order_audit = argc == 3 && std::string(argv[2]) == "--order-audit";
    const bool holdout = order_audit || (argc == 3 && std::string(argv[2]) == "--holdout");
    if (argc != 2 && !holdout)
        throw std::invalid_argument("usage: <output directory> [--holdout | --order-audit]");
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream train(dir / "training.csv"), probe(dir / "probes.csv");
    if (!train || !probe) throw std::runtime_error("cannot open growth outputs");
    train << "seed,task,inverse,arm,growth,autonomous,episode,assigned_explorer,"
        "target,explored,early_a,early_b,response_a,response_b,exploration_a,"
        "exploration_b,correct,feedback,internal_activations,growth_attempts,"
         "grown,positive_writes,negative_writes"
        << (order_audit ? ",order,logical_episode,cue" : "") << '\n';
    probe << "seed,task,inverse,arm,growth,autonomous,episodes_trained,state,"
         "cue,target,early_a,early_b,response_a,response_b,correct"
        << (order_audit ? ",order" : "") << '\n';
    for (const auto& group : std::array<std::pair<std::uint64_t, const char*>, 2>{{
         {holdout ? 8120320 : 2720320, "P_to_Q_or_R"},
         {holdout ? 8140320 : 2740320, "mixed_A_B"}}}) {
        for (const bool inverse : {false, true}) {
            for (std::uint64_t sample = 0; sample < (holdout ? 16U : 4U); ++sample) {
                const auto seed = group.first + (inverse ? 5000 : 0) + sample;
                B511Circuit circuit;
                const auto initial = c1_runtime(32, seed, circuit);
                const auto initial_edges = initial.network().synapse_count();
                const auto pattern = [&](std::uint32_t ep) {
                    return b511_pattern(c1_task_for_episode(group.second, ep), false, inverse);
                };
                std::mt19937_64 schedule_rng(seed ^ 0x066E9B3DULL);
                std::array<std::uint8_t, 16> balanced{};
                for (std::size_t start = 0; start < balanced.size(); start += 4) {
                    for (std::size_t cue = 0; cue < 2; ++cue) {
                        const auto order = static_cast<std::uint8_t>(schedule_rng() & 1U);
                        balanced[start + cue] = order;
                        balanced[start + cue + 2] = 1U - order;
                    }
                }
                std::vector<std::string> orders{"original"};
                if (order_audit)
                    orders.insert(orders.end(), {"swap_middle", "swap_last", "reverse_all_pairs"});
                for (const auto& order : orders)
                for (const std::string arm : {"archive", "balanced"})
                for (const bool growth : {true, false})
                for (const bool autonomous : {true, false}) {
                    if (holdout && (growth || autonomous)) continue;
                    auto run = initial;
                    run.set_structural_growth_enabled(growth);
                    run.set_autonomous_exploration_enabled(autonomous);
                    const auto measure = [&](std::uint32_t trained) {
                        const auto reference = run.state_fingerprint();
                        for (const bool zero : {false, true}) {
                            for (std::uint32_t cue = 0; cue < 2; ++cue) {
                                auto copy = run;
                                copy.set_structural_growth_enabled(false);
                                copy.set_autonomous_exploration_enabled(false);
                                copy.set_experimental_plasticity_writes_suppressed(true);
                                if (zero)
                                    for (eve::NeuronId id = 0; id < copy.network().neuron_count(); ++id)
                                        copy.set_experimental_neuron_membrane(id, 0);
                                const auto p = pattern(cue);
                                const auto row = b511_episode(copy, circuit, p, 0, false, false);
                                if (row.explored || row.positive_writes || row.negative_writes ||
                                    run.state_fingerprint() != reference ||
                                    copy.network().synapse_count() != run.network().synapse_count() ||
                                    !copy.network().validate())
                                    throw std::runtime_error("invalid isolated evaluation");
                                probe << seed << ',' << group.second << ',' << inverse << ',' << arm
                                    << ',' << growth << ',' << autonomous << ',' << trained
                                    << ',' << (zero ? "membrane_zero" : "native")
                                    << ',' << (cue ? 'R' : 'Q') << ',' << (p.target_a ? 'A' : 'B')
                                    << ',' << row.early_a << ',' << row.early_b << ',' << row.response_a
                                    << ',' << row.response_b << ',' << row.correct;
                                if (order_audit) probe << ',' << order;
                                probe << '\n';
                            }
                        }
                    };
                    measure(0);
                    for (std::uint32_t ep = 0; ep < 16; ++ep) {
                        const bool swap = order == "reverse_all_pairs" ||
                            (order == "swap_last" && ep >= 14) ||
                            (order == "swap_middle" && ep >= 6 && ep < 8);
                        const auto logical = ep ^ static_cast<std::uint32_t>(swap);
                        const auto p = pattern(logical);
                        const auto choice = arm == "balanced" ? balanced[logical]
                            : static_cast<std::uint8_t>((seed + logical) & 1U);
                        const auto activations = run.autonomous_exploration_activations();
                        const auto before = run.metrics();
                        const auto row = b511_episode(run, circuit, p, choice,
                            c1_learning_enabled(group.second, ep));
                        const auto after = run.metrics();
                        const auto activated = run.autonomous_exploration_activations() - activations;
                        const auto attempts = after.growth_attempts - before.growth_attempts;
                        const auto grown = after.grown_synapses - before.grown_synapses;
                        if ((!growth && (attempts || grown ||
                                         run.network().synapse_count() != initial_edges)) ||
                            (!autonomous && activated))
                            throw std::runtime_error("disabled factor remained active");
                        train << seed << ',' << group.second << ',' << inverse << ',' << arm
                            << ',' << growth << ',' << autonomous << ',' << ep
                            << ',' << (choice ? 'B' : 'A') << ',' << (p.target_a ? 'A' : 'B')
                            << ',' << row.explored << ',' << row.early_a << ',' << row.early_b
                            << ',' << row.response_a << ',' << row.response_b << ',' << row.exploration_a
                            << ',' << row.exploration_b << ',' << row.correct << ','
                            << static_cast<int>(row.modulation) << ',' << activated << ',' << attempts
                            << ',' << grown << ',' << row.positive_writes << ',' << row.negative_writes;
                        if (order_audit)
                            train << ',' << order << ',' << logical << ',' << (logical % 2 ? 'R' : 'Q');
                        train << '\n';
                        if (ep == 7 || ep == 15) measure(ep + 1);
                    }
                    if (!run.network().validate()) throw std::runtime_error("invalid trained state");
                }
            }
        }
    }
}
