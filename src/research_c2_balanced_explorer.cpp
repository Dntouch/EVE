// Compare fallback schedules, leaving all circuit and learning rules unchanged.
#include <random>
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    if (argc != 2) throw std::invalid_argument("usage: <output directory>");
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream train(dir / "training.csv"), probe(dir / "probes.csv"),
        summary(dir / "seeds.csv");
    if (!train || !probe || !summary) throw std::runtime_error("cannot open report outputs");
    train << "seed,task,inverse,arm,episode,cue,target,assigned_explorer,explored,"
        "early_a,early_b,response_a,response_b,exploration_a,exploration_b,correct,feedback\n";
    probe << "seed,task,inverse,arm,episodes_trained,cue,target,early_a,early_b,"
        "response_a,response_b,correct\n";
    summary << "seed,task,inverse,arm,grown,ever_reached_one,ever_reached_two\n";
    for (const auto& group : std::array<std::pair<std::uint64_t, const char*>, 2>{{
         {2720320, "P_to_Q_or_R"}, {2740320, "mixed_A_B"}}}) {
        for (const bool inverse : {false, true}) {
            for (std::uint64_t sample = 0; sample < 4; ++sample) {
                const auto seed = group.first + (inverse ? 5000 : 0) + sample;
                B511Circuit circuit;
                const auto initial = c1_runtime(32, seed, circuit);
                const auto initial_edges = initial.network().synapse_count();
                const auto pattern = [&](std::uint32_t ep) {
                    return b511_pattern(c1_task_for_episode(group.second, ep), false, inverse);
                };
                // Adjacent occurrences of each cue form a block of two. Counterbalance
                // order with a separate deterministic RNG, never consulting the target.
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
                    auto run = initial;
                    std::set<eve::SynapseId> reached_one, reached_two;
                    const auto measure = [&](std::uint32_t trained) {
                        const auto reference = run.state_fingerprint();
                        for (std::uint32_t cue = 0; cue < 2; ++cue) {
                            auto copy = run;
                            copy.set_structural_growth_enabled(false);
                            copy.set_experimental_plasticity_writes_suppressed(true);
                            const auto p = pattern(cue);
                            const auto row = b511_episode(copy, circuit, p, 0,
                                false, false);
                            if (row.explored || row.positive_writes || row.negative_writes ||
                                copy.network().synapse_count() != run.network().synapse_count() ||
                                run.state_fingerprint() != reference || !copy.network().validate())
                                throw std::runtime_error("invalid isolated evaluation");
                            probe << seed << ',' << group.second << ',' << inverse << ',' << arm
                                << ',' << trained << ',' << (cue ? 'R' : 'Q') << ','
                                << (p.target_a ? 'A' : 'B') << ',' << row.early_a << ','
                                << row.early_b << ',' << row.response_a << ',' << row.response_b
                                << ',' << row.correct << '\n';
                        }
                    };
                    measure(0);
                    for (std::uint32_t ep = 0; ep < 16; ++ep) {
                        const auto p = pattern(ep);
                        const auto choice = arm == "balanced" ? balanced[ep]
                            : static_cast<std::uint8_t>((seed + ep) & 1U);
                        const auto row = b511_episode(run, circuit, p, choice,
                            c1_learning_enabled(group.second, ep));
                        train << seed << ',' << group.second << ',' << inverse << ',' << arm
                            << ',' << ep << ',' << (ep % 2 ? 'R' : 'Q') << ','
                            << (p.target_a ? 'A' : 'B') << ',' << (choice ? 'B' : 'A')
                            << ',' << row.explored << ',' << row.early_a << ',' << row.early_b
                            << ',' << row.response_a << ',' << row.response_b << ','
                            << row.exploration_a << ',' << row.exploration_b << ','
                            << row.correct << ',' << static_cast<int>(row.modulation) << '\n';
                        for (auto id = initial_edges; id < run.network().synapse_count(); ++id) {
                            const auto weight = run.network().synapse(id).weight;
                            if (weight >= 1) reached_one.insert(id);
                            if (weight >= 2) reached_two.insert(id);
                        }
                        if (ep == 7 || ep == 15) measure(ep + 1);
                    }
                    if (!run.network().validate()) throw std::runtime_error("invalid trained state");
                    summary << seed << ',' << group.second << ',' << inverse << ',' << arm
                        << ',' << run.network().synapse_count() - initial_edges << ','
                        << reached_one.size() << ',' << reached_two.size() << '\n';
                }
            }
        }
    }
}
