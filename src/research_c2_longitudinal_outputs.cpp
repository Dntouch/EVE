// Longitudinal old/new task retention with independent frozen readouts.
#include <random>
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    const bool growth_off = argc == 3 && std::string(argv[2]) == "--growth-off";
    if (argc != 2 && !growth_off)
        throw std::invalid_argument("usage: <output directory> [--growth-off]");
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream train(dir / "training.csv"), probe(dir / "probes.csv");
    std::ofstream faults(dir / "event-limits.csv");
    if (!train || !probe || !faults) throw std::runtime_error("cannot open longitudinal outputs");
    faults << "seed,arm,slot,stage,state,cue,detail\n";
    const auto is_limit = [](const std::exception& e) {
        const std::string msg = e.what();
        return msg.find("event processing limit reached") != std::string::npos ||
            msg.find("time advance event limit reached") != std::string::npos;
    };
    train << "seed,inverse,arm,slot,cue,assigned,target,explored,correct,feedback,grown\n";
    probe << "seed,inverse,arm,slot,time,state,cue,target,early_a,early_b,"
        "response_a,response_b,correct,phase0_nonzero_edges,phase1_nonzero_edges,checkpoint\n";
    const std::array<const char*, 4> names{"PQ", "PR", "ST", "UV"};
    for (const bool inverse : {false, true}) {
        for (std::uint64_t sample = 0; sample < 16; ++sample) {
            const auto seed = 9250200 + (inverse ? 5000 : 0) + sample;
            B511Circuit circuit;
            auto prefix = c1_runtime(32, seed, circuit);
            if (growth_off) prefix.set_structural_growth_enabled(false);
            const auto pattern = [&](std::uint32_t cue) {
                return b511_pattern(cue % 2 == 0 ? B511Task::a : B511Task::b, cue >= 2, inverse);
            };
            std::mt19937_64 schedule_rng(seed ^ 0x07549A67ULL);
            std::array<std::array<std::uint8_t, 128>, 4> planned{};
            for (auto& agenda : planned)
                for (std::size_t n = 0; n < agenda.size(); n += 2) {
                    const auto first = static_cast<std::uint8_t>(schedule_rng() & 1U);
                    agenda[n] = first;
                    agenda[n + 1] = 1U - first;
                }
            const auto measure = [&](const eve::bios::Runtime& source, const std::string& arm,
                                     std::uint32_t slot) {
                const auto fingerprint = source.state_fingerprint();
                for (const bool zero : {false, true}) {
                    for (std::uint32_t cue = 0; cue < names.size(); ++cue) {
                        auto copy = source;
                        copy.set_structural_growth_enabled(false);
                        copy.set_autonomous_exploration_enabled(false);
                        copy.set_experimental_plasticity_writes_suppressed(true);
                        if (zero)
                            for (eve::NeuronId id = 0; id < copy.network().neuron_count(); ++id)
                                copy.set_experimental_neuron_membrane(id, 0);
                        const auto p = pattern(cue);
                        std::array<std::ostringstream, 2> trace;
                        B511Episode row;
                        try {
                            row = b511_episode(copy, circuit, p, 0, false, false,
                            kB511ElementGap, {}, {},
                            [&](std::uint8_t phase, const eve::bios::ImpulseObservation& e) {
                                if (phase > 1 || e.applied_weight == 0) return;
                                auto& s = trace[phase];
                                if (s.tellp() > 0) s << ';';
                                s << e.synapse << ':' << e.sender << '>' << e.receiver
                                    << ':' << e.applied_weight;
                            });
                        } catch (const std::runtime_error& error) {
                            if (!is_limit(error)) throw;
                            faults << seed << ',' << arm << ',' << slot << ",probe,"
                                << (zero ? "membrane_zero" : "native") << ',' << names[cue]
                                << ',' << error.what() << '\n';
                            continue;
                        }
                        if (row.explored || row.positive_writes || row.negative_writes ||
                            copy.network().synapse_count() != source.network().synapse_count() ||
                            fingerprint != source.state_fingerprint() || !copy.network().validate())
                            throw std::runtime_error("invalid isolated longitudinal probe");
                        probe << seed << ',' << inverse << ',' << arm << ',' << slot
                            << ',' << source.simulated_time() << ',' << (zero ? "membrane_zero" : "native")
                            << ',' << names[cue] << ',' << (p.target_a ? 'A' : 'B')
                            << ',' << row.early_a << ',' << row.early_b << ',' << row.response_a
                            << ',' << row.response_b << ',' << row.correct << ',' << trace[0].str()
                            << ',' << trace[1].str() << ',' << fingerprint << '\n';
                    }
                }
            };
            const auto teach = [&](eve::bios::Runtime& run, const std::string& arm,
                                   std::array<std::size_t, 4>& occurrences,
                                   std::uint32_t slot, std::uint32_t cue) {
                const auto p = pattern(cue);
                const auto choice = planned[cue].at(occurrences[cue]++);
                const auto before = run.metrics().grown_synapses;
                B511Episode row;
                try {
                    row = b511_episode(run, circuit, p, choice, true);
                } catch (const std::runtime_error& error) {
                    if (!is_limit(error)) throw;
                    faults << seed << ',' << arm << ',' << slot + 1 << ",training,native,"
                        << names[cue] << ',' << error.what() << '\n';
                    return false;
                }
                train << seed << ',' << inverse << ',' << arm << ',' << slot << ','
                    << names[cue] << ',' << (choice ? 'B' : 'A') << ','
                    << (p.target_a ? 'A' : 'B') << ',' << row.explored << ',' << row.correct
                    << ',' << static_cast<int>(row.modulation) << ','
                    << run.metrics().grown_synapses - before << '\n';
                return true;
            };
            std::array<std::size_t, 4> counts{};
            measure(prefix, "shared", 0);
            bool prefix_valid = true;
            for (std::uint32_t slot = 0; slot < 32; ++slot) {
                if (!teach(prefix, "shared", counts, slot, slot % 2)) {
                    prefix_valid = false;
                    break;
                }
                if ((slot + 1) % 8 == 0) measure(prefix, "shared", slot + 1);
            }
            if (!prefix_valid) continue;
            const auto reference = prefix.state_fingerprint();
            for (const std::string arm : {"mixed", "idle_control", "old_practice"}) {
                auto run = prefix;
                auto visits = counts;
                for (std::uint32_t slot = 32; slot < 128; ++slot) {
                    const auto phase = (slot - 32) % 4;
                    if (arm == "idle_control" && phase >= 2) {
                        try {
                            static_cast<void>(run.advance_time_by(kB511EpisodeSpan));
                        } catch (const std::runtime_error& error) {
                            if (!is_limit(error)) throw;
                            faults << seed << ',' << arm << ',' << slot + 1
                                << ",idle,native,-," << error.what() << '\n';
                            break;
                        }
                        train << seed << ',' << inverse << ',' << arm << ',' << slot
                            << ",idle,,,,,,\n";
                    } else {
                        const auto cue = arm == "mixed" ? phase : phase % 2;
                        if (!teach(run, arm, visits, slot, cue)) break;
                    }
                    const auto elapsed = slot + 1;
                    if (elapsed == 40 || elapsed == 48 || elapsed == 64 ||
                        elapsed == 80 || elapsed == 96 || elapsed == 112 || elapsed == 128)
                        measure(run, arm, elapsed);
                }
                if (prefix.state_fingerprint() != reference || !run.network().validate())
                    throw std::runtime_error("invalid branch from shared training prefix");
            }
        }
    }
}
