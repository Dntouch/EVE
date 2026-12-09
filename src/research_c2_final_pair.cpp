// Same checkpoint before the final two episodes; cross order and weight writes.
#include <random>
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    if (argc != 2) throw std::invalid_argument("usage: <output directory>");
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream train(dir / "final-pair.csv"), probe(dir / "probes.csv");
    if (!train || !probe) throw std::runtime_error("cannot open final-pair outputs");
    train << "seed,task,inverse,arm,order,intervention,checkpoint,position,logical_episode,"
        "assigned_explorer,explored,early_a,early_b,response_a,response_b,correct,feedback,"
        "feedback_delivered,positive_writes,negative_writes,suppressed_writes,changed_edges_since_checkpoint\n";
    probe << "seed,task,inverse,arm,order,intervention,checkpoint,state,cue,"
        "early_a,early_b,response_a,response_b,correct\n";
    for (const auto& group : std::array<std::pair<std::uint64_t, const char*>, 2>{{
            {8120320, "P_to_Q_or_R"}, {8140320, "mixed_A_B"}}}) {
        for (const bool inverse : {false, true}) {
            for (std::uint64_t sample = 0; sample < 16; ++sample) {
                const auto seed = group.first + (inverse ? 5000 : 0) + sample;
                B511Circuit circuit;
                auto initial = c1_runtime(32, seed, circuit);
                initial.set_structural_growth_enabled(false);
                initial.set_autonomous_exploration_enabled(false);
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
                for (const std::string arm : {"archive", "balanced"}) {
                    const auto assigned = [&](std::uint32_t ep) {
                        return arm == "balanced" ? balanced[ep]
                            : static_cast<std::uint8_t>((seed + ep) & 1U);
                    };
                    auto checkpoint = initial;
                    for (std::uint32_t ep = 0; ep < 14; ++ep)
                        static_cast<void>(b511_episode(checkpoint, circuit, pattern(ep),
                            assigned(ep), c1_learning_enabled(group.second, ep)));
                    const auto fingerprint = checkpoint.state_fingerprint();
                    const auto& original = checkpoint.network().synapses();
                    for (const std::string order : {"QR", "RQ"}) {
                        for (const std::string intervention : {"natural", "freeze", "no_feedback"}) {
                            auto run = checkpoint;
                            if (run.state_fingerprint() != fingerprint)
                                throw std::runtime_error("fork differs");
                            if (intervention != "natural")
                                run.set_experimental_plasticity_writes_suppressed(true);
                            for (std::uint32_t ep = 14; ep < 16; ++ep) {
                                const auto logical = ep ^ static_cast<std::uint32_t>(order == "RQ");
                                const auto choice = assigned(logical);
                                const auto before = run.metrics();
                                const bool deliver_feedback = intervention != "no_feedback";
                                const auto row = b511_episode(run, circuit, pattern(logical), choice,
                                    deliver_feedback);
                                const auto after = run.metrics();
                                const auto& edges = run.network().synapses();
                                std::size_t changed = 0;
                                if (edges.size() != original.size())
                                    throw std::runtime_error("growth was not disabled");
                                for (eve::SynapseId id = 0; id < edges.size(); ++id)
                                    changed += edges[id].weight != original[id].weight;
                                if (intervention != "natural" &&
                                    (changed || row.positive_writes || row.negative_writes))
                                    throw std::runtime_error("unexpected frozen weight change");
                                train << seed << ',' << group.second << ',' << inverse << ',' << arm
                                    << ',' << order << ',' << intervention << ',' << fingerprint
                                    << ',' << ep << ',' << logical << ',' << (choice ? 'B' : 'A')
                                    << ',' << row.explored << ',' << row.early_a << ',' << row.early_b
                                    << ',' << row.response_a << ',' << row.response_b
                                    << ',' << row.correct << ',' << static_cast<int>(row.modulation)
                                    << ',' << deliver_feedback << ',' << row.positive_writes
                                    << ',' << row.negative_writes << ','
                                    << after.plasticity_suppressed_writes - before.plasticity_suppressed_writes
                                    << ',' << changed << '\n';
                            }
                            for (const bool zero : {false, true}) {
                                for (std::uint32_t cue = 0; cue < 2; ++cue) {
                                    auto copy = run;
                                    copy.set_experimental_plasticity_writes_suppressed(true);
                                    if (zero)
                                        for (eve::NeuronId id = 0; id < copy.network().neuron_count(); ++id)
                                            copy.set_experimental_neuron_membrane(id, 0);
                                    const auto p = pattern(cue);
                                    const auto row = b511_episode(copy, circuit, p, 0, false, false);
                                    if (row.explored || row.positive_writes || row.negative_writes ||
                                        checkpoint.state_fingerprint() != fingerprint ||
                                        !copy.network().validate())
                                        throw std::runtime_error("invalid final-pair probe");
                                    probe << seed << ',' << group.second << ',' << inverse << ',' << arm
                                        << ',' << order << ',' << intervention << ',' << fingerprint
                                        << ',' << (zero ? "membrane_zero" : "native")
                                        << ',' << (cue ? 'R' : 'Q') << ',' << row.early_a << ','
                                        << row.early_b << ',' << row.response_a << ',' << row.response_b
                                        << ',' << row.correct << '\n';
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
