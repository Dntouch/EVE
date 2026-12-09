// Compare fallback schedules, leaving all circuit and learning rules unchanged.
#include <random>
#define EVE_RESEARCH_STAGE_C1_EMBEDDED
#include "research_stage_c1.cpp"
#undef EVE_RESEARCH_STAGE_C1_EMBEDDED

int main(int argc, char** argv) {
    const bool ablation_audit = argc == 3 && std::string(argv[2]) == "--ablation-audit";
    const bool graph_audit = ablation_audit ||
        (argc == 3 && std::string(argv[2]) == "--graph-audit");
    const bool membrane_audit = argc == 3 && std::string(argv[2]) == "--membrane-audit";
    const bool idle_audit = membrane_audit ||
        (argc == 3 && std::string(argv[2]) == "--idle-audit");
    if (argc != 2 && !idle_audit && !graph_audit)
        throw std::invalid_argument(
            "usage: <output directory> [--idle-audit | --membrane-audit | --graph-audit | --ablation-audit]");
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    std::ofstream train(dir / "training.csv"), probe(dir / "probes.csv"),
        summary(dir / "seeds.csv");
    if (!train || !probe || !summary) throw std::runtime_error("cannot open report outputs");
    std::ofstream idle;
    if (idle_audit) {
        idle.open(dir / "idle-probes.csv");
        if (!idle) throw std::runtime_error("cannot open idle report");
        idle << "seed,task,inverse,arm,idle_ticks,elapsed_ticks,idle_events,"
            "membrane_nonzero,refractory_nonzero,active_eligibility,context_traces,"
            "local_events,active_synapses,persistent_match,cue,target,"
            "early_a,early_b,response_a,response_b,correct\n";
    }
    std::ofstream membrane;
    if (membrane_audit) {
        membrane.open(dir / "membrane-probes.csv");
        if (!membrane) throw std::runtime_error("cannot open membrane report");
        membrane << "seed,task,inverse,arm,idle_ticks,intervention,residuals_before,"
            "residuals_after,fingerprint_matches_base,cue,target,early_a,early_b,"
            "response_a,response_b,correct\n";
    }
    std::ofstream graph;
    if (graph_audit) {
        graph.open(dir / "graph-probes.csv");
        if (!graph) throw std::runtime_error("cannot open graph report");
        graph << "seed,task,inverse,arm,intervention,time,synapses,static_graph_matches,"
            "membrane_nonzero,local_events,synapses_active,active_eligibility,"
            "cue,target,early_a,early_b,response_a,response_b,correct\n";
    }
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
                    const auto measure_idle = [&] {
                        const auto reference = run.state_fingerprint();
                        const auto& original_edges = run.network().synapses();
                        for (const std::uint64_t delay : {0, 16, 64, 256}) {
                            auto waited = run;
                            waited.set_structural_growth_enabled(false);
                            waited.set_experimental_plasticity_writes_suppressed(true);
                            const auto start = waited.simulated_time();
                            const auto events = delay ? waited.advance_time_to(start + delay) : 0;
                            const auto elapsed = waited.simulated_time() - start;
                            const auto& n = waited.network();
                            const auto& edges = n.synapses();
                            const auto persistent = edges.size() == original_edges.size() &&
                                std::equal(edges.begin(), edges.end(), original_edges.begin(),
                                    [](const auto& a, const auto& b) {
                                        return a.sender == b.sender && a.receiver == b.receiver &&
                                            a.weight == b.weight && a.effect == b.effect &&
                                            a.plasticity_protected == b.plasticity_protected;
                                    });
                            if (!persistent || elapsed != delay || !n.validate())
                                throw std::runtime_error("idle period changed persistent state or failed");
                            std::size_t nonzero = 0, refractory = 0, contexts = 0, local = 0, active = 0;
                            for (eve::NeuronId id = 0; id < n.neuron_count(); ++id) {
                                nonzero += n.neuron(id).membrane_potential != 0;
                                refractory += n.neuron(id).refractory_events_remaining != 0;
                                contexts += n.context_traces(id).size();
                                local += n.local_event_memory(id).size();
                            }
                            for (const auto& e : edges) active += e.activity_count != 0;
                            const auto fork_state = waited.state_fingerprint();
                            if (membrane_audit && (delay == 0 || delay == 256)) {
                                std::vector<std::pair<eve::NeuronId, std::int64_t>> potentials;
                                for (eve::NeuronId id = 0; id < n.neuron_count(); ++id) {
                                    const auto val = n.neuron(id).membrane_potential;
                                    if (val != 0) potentials.emplace_back(id, val);
                                }
                                std::ostringstream residuals;
                                for (const auto& entry : potentials) {
                                    if (residuals.tellp() > 0) residuals << ';';
                                    residuals << entry.first << ':' << entry.second;
                                }
                                for (const std::string intervention : {"baseline", "sham", "clear", "restore"}) {
                                    auto altered = waited;
                                    if (intervention != "baseline") {
                                        for (const auto& [id, value] : potentials)
                                            altered.set_experimental_neuron_membrane(
                                                id, intervention == "sham" ? value : 0);
                                    }
                                    if (intervention == "restore") {
                                        for (const auto& [id, value] : potentials)
                                            altered.set_experimental_neuron_membrane(id, value);
                                    }
                                    const auto altered_state = altered.state_fingerprint();
                                    const auto same = altered_state == fork_state;
                                    if (same != (intervention != "clear" || potentials.empty()))
                                        throw std::runtime_error("unexpected probe fingerprint");
                                    for (std::uint32_t cue = 0; cue < 2; ++cue) {
                                        auto copy = altered;
                                        const auto p = pattern(cue);
                                        const auto row = b511_episode(copy, circuit, p, 0, false, false);
                                        if (row.explored || row.positive_writes || row.negative_writes ||
                                            run.state_fingerprint() != reference ||
                                            waited.state_fingerprint() != fork_state ||
                                            altered.state_fingerprint() != altered_state ||
                                            copy.network().synapse_count() != n.synapse_count() ||
                                            !copy.network().validate())
                                            throw std::runtime_error("invalid isolated membrane probe");
                                        membrane << seed << ',' << group.second << ',' << inverse << ',' << arm
                                            << ',' << delay << ',' << intervention << ',' << residuals.str()
                                            << ',' << (intervention == "clear" ? "" : residuals.str())
                                            << ',' << same << ',' << (cue ? 'R' : 'Q') << ','
                                            << (p.target_a ? 'A' : 'B') << ',' << row.early_a << ','
                                            << row.early_b << ',' << row.response_a << ',' << row.response_b
                                            << ',' << row.correct << '\n';
                                    }
                                }
                            }
                            for (std::uint32_t cue = 0; cue < 2; ++cue) {
                                auto copy = waited;
                                const auto p = pattern(cue);
                                const auto row = b511_episode(copy, circuit, p, 0, false, false);
                                if (row.explored || row.positive_writes || row.negative_writes ||
                                    run.state_fingerprint() != reference ||
                                    waited.state_fingerprint() != fork_state ||
                                    copy.network().synapse_count() != n.synapse_count() ||
                                    !copy.network().validate())
                                    throw std::runtime_error("invalid isolated idle probe");
                                idle << seed << ',' << group.second << ',' << inverse << ',' << arm
                                    << ',' << delay << ',' << elapsed << ',' << events << ',' << nonzero
                                    << ',' << refractory << ',' << n.active_eligibility_count() << ','
                                    << contexts << ',' << local << ',' << active << ',' << persistent
                                    << ',' << (cue ? 'R' : 'Q') << ',' << (p.target_a ? 'A' : 'B')
                                    << ',' << row.early_a << ',' << row.early_b << ',' << row.response_a
                                    << ',' << row.response_b << ',' << row.correct << '\n';
                            }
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
                    if (idle_audit) measure_idle();
                    if (graph_audit) {
                        auto trained = run;
                        trained.set_structural_growth_enabled(false);
                        trained.set_experimental_plasticity_writes_suppressed(true);
                        const auto& original = trained.network();
                        const auto& edges = original.synapses();
                        const auto same_definition = [](const eve::neural::Synapse& a,
                                                        const eve::neural::Synapse& b) {
                            return a.sender == b.sender && a.receiver == b.receiver &&
                                a.effect == b.effect && a.plasticity_protected == b.plasticity_protected;
                        };
                        const auto same_graph = [&](const eve::neural::Network& net,
                                                    const eve::neural::Network& original) {
                            if (net.width() != original.width() || net.height() != original.height() ||
                                net.depth() != original.depth() || net.neuron_count() != original.neuron_count() ||
                                net.synapse_count() != original.synapse_count()) return false;
                            for (eve::NeuronId id = 0; id < net.neuron_count(); ++id) {
                                const auto& a = net.neuron(id);
                                const auto& b = original.neuron(id);
                                if (a.firing_threshold != b.firing_threshold ||
                                    a.first_incoming != b.first_incoming || a.first_outgoing != b.first_outgoing ||
                                    a.incoming_count != b.incoming_count || a.outgoing_count != b.outgoing_count)
                                    return false;
                            }
                            for (eve::SynapseId id = 0; id < net.synapse_count(); ++id) {
                                const auto& a = net.synapse(id);
                                const auto& b = original.synapse(id);
                                if (!same_definition(a, b) || a.next_incoming != b.next_incoming ||
                                    a.next_outgoing != b.next_outgoing || a.weight != b.weight) return false;
                            }
                            return true;
                        };

                        // Route A: production save/load preserves the whole trained state.
                        const auto checkpoint = dir / ("full-" + std::to_string(seed) + "-" + arm + ".bin");
                        trained.save(checkpoint.string());
                        auto roundtrip = eve::bios::Runtime::load(checkpoint.string());
                        std::filesystem::remove(checkpoint);
                        if (roundtrip.state_fingerprint() != trained.state_fingerprint() ||
                            !same_graph(roundtrip.network(), original))
                            throw std::runtime_error("invalid full checkpoint round-trip");

                        // Route B: reconstruct only ordered static fields from the live graph.
                        B511Circuit fresh_circuit;
                        auto graph_only = c1_runtime(32, seed, fresh_circuit);
                        if (graph_only.network().synapse_count() != initial_edges ||
                            fresh_circuit.elements != circuit.elements ||
                            fresh_circuit.base.motors != circuit.base.motors)
                            throw std::runtime_error("fresh circuit mismatch");
                        graph_only.set_structural_growth_enabled(false);
                        graph_only.set_experimental_plasticity_writes_suppressed(true);
                        for (eve::SynapseId id = 0; id < edges.size(); ++id) {
                            const auto& edge = edges[id];
                            if (id < initial_edges) {
                                auto base_edge = graph_only.network().synapse(id);
                                if (base_edge.sender != edge.sender || base_edge.receiver != edge.receiver)
                                    throw std::runtime_error("trained scaffold no longer matches prefix");
                                graph_only.set_experimental_synapse_weight(id, edge.weight);
                                graph_only.set_experimental_synapse_effect(id, edge.effect);
                                graph_only.set_experimental_synapse_protection(id, edge.plasticity_protected);
                            } else if (graph_only.add_experimental_synapse(edge.sender, edge.receiver,
                                           edge.weight, edge.plasticity_protected, edge.effect) != id) {
                                throw std::runtime_error("learned edge ID/order mismatch");
                            }
                        }
                        if (!same_graph(graph_only.network(), original) || !graph_only.network().validate())
                            throw std::runtime_error("rebuilt static fields differ");
                        auto time_matched = graph_only;
                        if (time_matched.advance_time_to(trained.simulated_time()) != 0)
                            throw std::runtime_error("unexpected pending work in fresh runtime");

                        const auto observe = [&](const std::string& kind, eve::bios::Runtime fork) {
                            const auto& net = fork.network();
                            const bool matches = same_graph(net, original);
                            if (!matches && !ablation_audit)
                                throw std::runtime_error("probe graph differs");
                            std::size_t nonzero = 0, events = 0, active = 0;
                            for (eve::NeuronId id = 0; id < net.neuron_count(); ++id) {
                                nonzero += net.neuron(id).membrane_potential != 0;
                                events += net.local_event_memory(id).size();
                            }
                            for (const auto& edge : net.synapses()) active += edge.activity_count != 0;
                            const auto reference = fork.state_fingerprint();
                            for (std::uint32_t cue = 0; cue < 2; ++cue) {
                                auto copy = fork;
                                const auto p = pattern(cue);
                                const auto row = b511_episode(copy, circuit, p, 0, false, false);
                                if (row.explored || row.positive_writes || row.negative_writes ||
                                    fork.state_fingerprint() != reference || !same_graph(copy.network(), net) ||
                                    !copy.network().validate())
                                    throw std::runtime_error("invalid static graph probe");
                                graph << seed << ',' << group.second << ',' << inverse << ',' << arm
                                    << ',' << kind << ',' << fork.simulated_time() << ',' << net.synapse_count()
                                    << ',' << matches << ',' << nonzero << ',' << events << ',' << active << ','
                                    << net.active_eligibility_count() << ',' << (cue ? 'R' : 'Q') << ','
                                    << (p.target_a ? 'A' : 'B') << ',' << row.early_a << ',' << row.early_b
                                    << ',' << row.response_a << ',' << row.response_b << ',' << row.correct << '\n';
                            }
                        };
                        observe("trained", trained);
                        observe("full_roundtrip", roundtrip);
                        for (eve::NeuronId id = 0; id < original.neuron_count(); ++id)
                            if (trained.network().neuron(id).membrane_potential != 0)
                                trained.set_experimental_neuron_membrane(id, 0);
                        observe("trained_membrane_zero", trained);
                        observe("static_fresh", graph_only);
                        observe("static_time_matched", time_matched);
                        if (ablation_audit) {
                            for (const bool reset_original : {false, true}) {
                                for (const bool zero_grown : {false, true}) {
                                    if (!reset_original && !zero_grown) continue;
                                    auto edit = graph_only;
                                    for (eve::SynapseId id = 0; id < edges.size(); ++id) {
                                        const auto target = id < initial_edges
                                            ? (reset_original ? initial.network().synapse(id).weight
                                                              : edges[id].weight)
                                            : (zero_grown ? 0 : edges[id].weight);
                                        edit.set_experimental_synapse_weight(id, target);
                                    }
                                    const auto& net = edit.network();
                                    for (eve::SynapseId id = 0; id < edges.size(); ++id) {
                                        const auto& a = net.synapse(id);
                                        const auto& b = edges[id];
                                        const auto target = id < initial_edges
                                            ? (reset_original ? initial.network().synapse(id).weight : b.weight)
                                            : (zero_grown ? 0 : b.weight);
                                        if (!same_definition(a, b) || a.next_incoming != b.next_incoming ||
                                            a.next_outgoing != b.next_outgoing || a.weight != target)
                                            throw std::runtime_error("ablation changed an unassigned field");
                                    }
                                    observe(reset_original
                                        ? (zero_grown ? "reset_both" : "reset_original")
                                        : "zero_grown", edit);
                                }
                            }
                            // Separate absence control: same prefix, no added edges.
                            for (const bool reset_original : {false, true}) {
                                auto omitted = initial;
                                omitted.set_structural_growth_enabled(false);
                                omitted.set_experimental_plasticity_writes_suppressed(true);
                                for (eve::SynapseId id = 0; id < initial_edges; ++id) {
                                    const auto& e = edges[id];
                                    omitted.set_experimental_synapse_weight(id,
                                        reset_original ? initial.network().synapse(id).weight : e.weight);
                                    omitted.set_experimental_synapse_effect(id, e.effect);
                                    omitted.set_experimental_synapse_protection(id, e.plasticity_protected);
                                    if (!same_definition(omitted.network().synapse(id), e))
                                        throw std::runtime_error("omission changed original edge identity");
                                }
                                if (omitted.network().synapse_count() != initial_edges)
                                    throw std::runtime_error("omission still contains grown edges");
                                observe(reset_original ? "omit_grown_reset_original" : "omit_grown", omitted);
                            }
                        }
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
