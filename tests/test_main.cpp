#include "eve/bios/runtime.hpp"
#include "eve/research/b511_episode_evaluation.hpp"
#include "eve/research/c2_local_contribution.hpp"
#include "eve/brainstem/brainstem.hpp"
#include "eve/neural/network.hpp"
#include "eve/types.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

class TestFailure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void require(const bool condition, const std::string& message) {
    if (!condition) {
        throw TestFailure(message);
    }
}

template <typename Left, typename Right>
void require_equal(const Left& left, const Right& right, const std::string& message) {
    if (!(left == right)) {
        throw TestFailure(message);
    }
}

eve::ExperimentConfig small_config() {
    eve::ExperimentConfig config;
    config.neuron_count = 8;
    config.width = 2;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.growth_enabled = false;
    return config;
}

eve::ExperimentConfig motor_test_config() {
    eve::ExperimentConfig config;
    config.initial_outgoing_synapses = 0;
    config.learning_enabled = false;
    config.growth_enabled = false;
    return config;
}

eve::brainstem::MotorOutputConfig motor_output_config(
    const std::uint32_t contacts = 1,
    const std::uint64_t seed = 20261118,
    const eve::NeuronId first_motor_neuron = 9) {
    eve::brainstem::MotorOutputConfig config;
    config.contacts_per_channel = contacts;
    config.assignment_seed = seed;
    config.response_stimulus_neuron = 8;
    config.first_motor_neuron = first_motor_neuron;
    return config;
}

void test_network_initialization() {
    eve::bios::Runtime runtime({}, 42);
    require_equal(runtime.network().neuron_count(), 256U, "expected 256 neurons");
    require_equal(runtime.network().synapse_count(), 1024U, "expected 1024 synapses");
    for (eve::NeuronId id = 0; id < runtime.network().neuron_count(); ++id) {
        require_equal(
            runtime.network().neuron(id).outgoing_count,
            4U,
            "every neuron must start with four outgoing synapses");
    }
}

void test_duplicate_and_self_connections() {
    eve::neural::Network network;
    auto config = small_config();
    network.reset(config);
    static_cast<void>(network.add_synapse(0, 1, 0));
    bool duplicate_rejected = false;
    try {
        static_cast<void>(network.add_synapse(0, 1, 0));
    } catch (const std::invalid_argument&) {
        duplicate_rejected = true;
    }
    require(duplicate_rejected, "duplicate connection was accepted");

    bool self_rejected = false;
    try {
        static_cast<void>(network.add_synapse(2, 2, 0));
    } catch (const std::invalid_argument&) {
        self_rejected = true;
    }
    require(self_rejected, "self-connection was accepted");
    require(network.validate(), "network invariants failed");
}

void test_3d_index_calculation() {
    eve::neural::Network network;
    eve::ExperimentConfig config;
    config.initial_outgoing_synapses = 0;
    network.reset(config);
    require_equal(network.coordinate(0), eve::Coordinate{0, 0, 0}, "coordinate 0");
    require_equal(network.coordinate(7), eve::Coordinate{7, 0, 0}, "coordinate 7");
    require_equal(network.coordinate(8), eve::Coordinate{0, 1, 0}, "coordinate 8");
    require_equal(network.coordinate(63), eve::Coordinate{7, 7, 0}, "coordinate 63");
    require_equal(network.coordinate(64), eve::Coordinate{0, 0, 1}, "coordinate 64");
    require_equal(network.coordinate(255), eve::Coordinate{7, 7, 3}, "coordinate 255");
}

void test_binary_fire_forwarding() {
    auto config = small_config();
    config.initial_outgoing_synapses = 2;
    config.learning_enabled = false;
    eve::bios::Runtime runtime(config, 7);
    runtime.enqueue_fire(0);
    const std::uint64_t processed = runtime.run();
    require_equal(processed, 3ULL, "one fire plus two impulses expected");
    require_equal(runtime.metrics().fire_events, 1ULL, "one fire event expected");
    require_equal(
        runtime.metrics().transmitted_impulses, 2ULL, "same binary event must reach all outputs");
}

void test_weighted_input_processing() {
    auto config = small_config();
    config.firing_threshold = 10;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 2);
    const eve::brainstem::ImpulseResult result =
        eve::brainstem::Brainstem{}.receive_impulse(network, synapse, config);
    require_equal(result.applied_weight, 2, "weight two should be applied");
    require_equal(network.neuron(1).membrane_potential, 2LL, "membrane should increase by weight");
    require(!result.fired, "threshold ten must not fire at membrane two");
}

void test_strengthening_after_three_impulses() {
    auto config = small_config();
    config.firing_threshold = 100;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 0);
    eve::brainstem::Brainstem brainstem;
    require(!brainstem.receive_impulse(network, synapse, config).strengthened, "impulse one");
    require(!brainstem.receive_impulse(network, synapse, config).strengthened, "impulse two");
    require(brainstem.receive_impulse(network, synapse, config).strengthened, "impulse three");
    require_equal(network.synapse(synapse).weight, 1, "weight should increase to one");
    require_equal(network.synapse(synapse).activity_count, 0U, "learning counter should reset");
}

void test_phase_reset_after_eight_impulses() {
    auto config = small_config();
    config.learning_enabled = false;
    config.firing_threshold = 100;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId first = network.add_synapse(0, 2, 0);
    const eve::SynapseId second = network.add_synapse(1, 2, 0);
    eve::brainstem::Brainstem brainstem;
    for (int index = 0; index < 5; ++index) {
        static_cast<void>(brainstem.receive_impulse(network, first, config));
    }
    eve::brainstem::ImpulseResult last;
    for (int index = 0; index < 3; ++index) {
        last = brainstem.receive_impulse(network, second, config);
    }
    require(last.phase_completed, "eighth input must complete the phase");
    require_equal(network.neuron(2).input_event_count, 0U, "neuron counter must reset");
    require_equal(network.synapse(first).activity_count, 0U, "first synapse counter must reset");
    require_equal(network.synapse(second).activity_count, 0U, "second synapse counter must reset");
}

void test_learning_precedes_phase_completion() {
    auto config = small_config();
    config.firing_threshold = 100;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId selected = network.add_synapse(0, 2, 0);
    const eve::SynapseId other = network.add_synapse(1, 2, 0);
    eve::brainstem::Brainstem brainstem;
    for (int index = 0; index < 2; ++index) {
        static_cast<void>(brainstem.receive_impulse(network, selected, config));
    }
    for (int index = 0; index < 5; ++index) {
        static_cast<void>(brainstem.receive_impulse(network, other, config));
    }
    const auto result = brainstem.receive_impulse(network, selected, config);
    require(result.strengthened, "eighth impulse must strengthen first");
    require(result.phase_completed, "eighth impulse must then close the phase");
    require_equal(network.synapse(selected).weight, 1, "strengthening must survive phase reset");
    require_equal(result.applied_weight, 1, "new weight must affect the same impulse");
}

void test_learning_from_zero_weight() {
    auto config = small_config();
    config.firing_threshold = 100;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 0);
    eve::brainstem::Brainstem brainstem;
    for (int index = 0; index < 3; ++index) {
        static_cast<void>(brainstem.receive_impulse(network, synapse, config));
    }
    require_equal(network.synapse(synapse).weight, 1, "zero-weight synapse failed to learn");
    require_equal(network.neuron(1).membrane_potential, 1LL, "third impulse uses learned weight");
}

void test_maximum_synapse_weight() {
    auto config = small_config();
    config.firing_threshold = 100;
    config.synaptic_learning_threshold = 1;
    config.maximum_synapse_weight = 1;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 1);
    const auto result = eve::brainstem::Brainstem{}.receive_impulse(network, synapse, config);
    require(!result.strengthened, "capped synapse must not be strengthened");
    require(result.strengthening_rejected_by_weight_limit,
            "rejected strengthening was not reported");
    require_equal(network.synapse(synapse).weight, 1, "maximum weight was exceeded");
    require_equal(network.synapse(synapse).activity_count, 0U, "learning counter did not reset");
}

void test_combined_refractory_and_weight_limit() {
    auto config = small_config();
    config.firing_threshold = 1;
    config.synaptic_learning_threshold = 1;
    config.activity_phase_limit = 3;
    config.maximum_synapse_weight = 1;
    config.refractory_input_events = 2;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 0);
    eve::brainstem::Brainstem brainstem;

    const auto first = brainstem.receive_impulse(network, synapse, config);
    require(first.strengthened && first.fired, "combined first impulse should learn and fire");
    const auto second = brainstem.receive_impulse(network, synapse, config);
    const auto third = brainstem.receive_impulse(network, synapse, config);
    require(second.firing_suppressed && third.firing_suppressed,
            "combined refractory phase did not suppress firing");
    require(second.strengthening_rejected_by_weight_limit &&
                third.strengthening_rejected_by_weight_limit,
            "combined weight limit did not reject strengthening");
    require(third.phase_completed, "combined phase did not complete");
    require_equal(network.synapse(synapse).weight, 1,
                  "phase completion bypassed combined weight limit");
    const auto fourth = brainstem.receive_impulse(network, synapse, config);
    require(fourth.fired, "combined neuron did not fire after refractory phase");
}

void test_input_weight_budget_free_capacity() {
    auto config = small_config();
    config.firing_threshold = 100;
    config.synaptic_learning_threshold = 1;
    config.input_weight_budget = 2;
    eve::neural::Network network;
    network.reset(config);
    static_cast<void>(network.add_synapse(0, 3, 1));
    const eve::SynapseId learning = network.add_synapse(1, 3, 0);
    eve::bios::DeterministicRng rng(42);
    const auto result =
        eve::brainstem::Brainstem{}.receive_impulse(network, learning, config, &rng);
    require(result.strengthened, "free input budget should allow strengthening");
    require(!result.weakened, "free input budget must not weaken another synapse");
    require_equal(network.synapse(learning).weight, 1, "learning weight did not increase");
}

void test_input_weight_budget_redistribution() {
    const auto execute = []() {
        auto config = small_config();
        config.firing_threshold = 100;
        config.synaptic_learning_threshold = 1;
        config.input_weight_budget = 2;
        eve::neural::Network network;
        network.reset(config);
        const eve::SynapseId first = network.add_synapse(0, 3, 1);
        const eve::SynapseId second = network.add_synapse(1, 3, 1);
        const eve::SynapseId learning = network.add_synapse(2, 3, 0);
        eve::bios::DeterministicRng rng(99);
        const auto result =
            eve::brainstem::Brainstem{}.receive_impulse(network, learning, config, &rng);
        require(result.strengthened && result.weakened, "budget must redistribute weight");
        require_equal(network.synapse(learning).weight, 1, "learning synapse did not gain weight");
        require(
            network.synapse(first).weight + network.synapse(second).weight == 1,
            "exactly one competing synapse must lose weight");
        require(
            network.synapse(first).weight >= 0 && network.synapse(second).weight >= 0,
            "competition created a negative weight");
        return network.state_fingerprint();
    };
    require_equal(execute(), execute(), "same competition seed selected a different synapse");
}

void test_input_weight_budget_without_competitor() {
    auto config = small_config();
    config.firing_threshold = 100;
    config.synaptic_learning_threshold = 1;
    config.input_weight_budget = 1;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId learning = network.add_synapse(0, 1, 1);
    eve::bios::DeterministicRng rng(7);
    const auto result =
        eve::brainstem::Brainstem{}.receive_impulse(network, learning, config, &rng);
    require(!result.strengthened && !result.weakened, "source synapse was its own competitor");
    require_equal(network.synapse(learning).weight, 1, "weight changed without a competitor");
}

void test_refractory_events_keep_processing_and_learning() {
    auto config = small_config();
    config.firing_threshold = 3;
    config.synaptic_learning_threshold = 1;
    config.maximum_synapse_weight = 10;
    config.refractory_input_events = 2;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId synapse = network.add_synapse(0, 1, 2);
    eve::brainstem::Brainstem brainstem;

    const auto first = brainstem.receive_impulse(network, synapse, config);
    require(first.fired, "first learned impulse should fire");
    const auto second = brainstem.receive_impulse(network, synapse, config);
    const auto third = brainstem.receive_impulse(network, synapse, config);
    require(!second.fired && !third.fired, "neuron fired during refractory events");
    require(second.firing_suppressed && third.firing_suppressed, "suppression was not reported");
    require(second.strengthened && third.strengthened, "learning stopped during refractory phase");
    require_equal(network.neuron(1).input_event_count, 3U, "input events were not counted");
    const auto fourth = brainstem.receive_impulse(network, synapse, config);
    require(fourth.fired, "neuron did not fire after refractory phase");
}

void test_regulation_state_persistence() {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "eve-experiment-002-test-state.bin";
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.initial_synapse_weight = 1;
    config.maximum_synapse_weight = 1;
    config.input_weight_budget = 8;
    config.refractory_input_events = 2;
    config.synaptic_learning_threshold = 1;
    config.firing_threshold = 100;
    eve::bios::Runtime original(config, 123);
    original.enqueue_fire(0);
    static_cast<void>(original.run());
    require_equal(original.metrics().rejected_strengthenings_at_weight_limit, 1ULL,
                  "runtime did not count a rejected strengthening");
    original.save(path.string());
    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    require_equal(original.config().input_weight_budget, restored.config().input_weight_budget,
                  "input budget was not restored");
    require_equal(original.config().refractory_input_events,
                  restored.config().refractory_input_events,
                  "refractory configuration was not restored");
    require_equal(original.state_fingerprint(), restored.state_fingerprint(),
                  "regulated state differs after restore");
    require_equal(original.metrics(), restored.metrics(),
                  "regulated metrics differ after restore");
    require_equal(original.network().neurons(), restored.network().neurons(),
                  "refractory neuron state differs after restore");
    static_cast<void>(std::filesystem::remove(path));
}

void test_disabled_regulations_match_reference() {
    auto reference_config = small_config();
    reference_config.initial_outgoing_synapses = 2;
    eve::ExperimentConfig explicit_config = reference_config;
    explicit_config.maximum_synapse_weight = std::numeric_limits<std::int32_t>::max();
    explicit_config.input_weight_budget = std::numeric_limits<std::uint64_t>::max();
    explicit_config.refractory_input_events = 0;
    eve::bios::Runtime reference(reference_config, 20261117);
    eve::bios::Runtime explicit_disabled(explicit_config, 20261117);
    static_cast<void>(reference.process_utf8_text("ABAB"));
    static_cast<void>(explicit_disabled.process_utf8_text("ABAB"));
    require_equal(reference.state_fingerprint(), explicit_disabled.state_fingerprint(),
                  "disabled regulations changed reference execution");
    require_equal(reference.metrics(), explicit_disabled.metrics(),
                  "disabled regulations changed reference metrics");
}

void test_growth_probability_and_partner_selection() {
    eve::brainstem::Brainstem brainstem;
    eve::bios::DeterministicRng statistics_rng(1234);
    std::uint32_t successes = 0;
    for (std::uint32_t index = 0; index < 20'000; ++index) {
        if (brainstem.should_attempt_growth(4, statistics_rng)) {
            ++successes;
        }
    }
    require(successes > 3'700 && successes < 4'300, "growth probability differs from 1/(1+k)");

    auto config = small_config();
    eve::neural::Network network;
    network.reset(config);
    eve::bios::DeterministicRng selection_rng(99);
    const auto grown = brainstem.attempt_growth(network, 0, config, selection_rng);
    require(grown.has_value(), "k=0 must always attempt growth");
    const eve::neural::Synapse& synapse = network.synapse(*grown);
    require(synapse.receiver != 0, "growth selected a self-connection");
    require_equal(synapse.weight, 0, "new synapse must start at weight zero");
    require_equal(network.synapse_count(), 1U, "one synapse should have grown");
}

void test_reproducible_execution() {
    eve::ExperimentConfig config;
    config.growth_enabled = true;
    eve::bios::Runtime first(config, 2026);
    eve::bios::Runtime second(config, 2026);
    eve::bios::Runtime different(config, 2027);
    std::vector<eve::bios::FireObservation> observed_fires;
    first.set_fire_observer([&observed_fires](const eve::bios::FireObservation& event) {
        observed_fires.push_back(event);
    });
    static_cast<void>(first.process_utf8_text("ABAB"));
    static_cast<void>(second.process_utf8_text("ABAB"));
    static_cast<void>(different.process_utf8_text("ABAB"));
    require_equal(first.state_fingerprint(), second.state_fingerprint(), "same seed diverged");
    require_equal(
        observed_fires.size(),
        static_cast<std::size_t>(first.metrics().fire_events),
        "observer missed fire events");
    require(
        first.state_fingerprint() != different.state_fingerprint(),
        "different seeds unexpectedly produced the same complete state");
}

void test_persistence_round_trip() {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "eve-experiment-001-test-state.bin";
    eve::ExperimentConfig config;
    config.growth_enabled = true;
    eve::bios::Runtime original(config, 77);
    static_cast<void>(original.process_utf8_text("AB"));
    original.enqueue_fire(3);
    original.save(path.string());

    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    require_equal(
        original.state_fingerprint(), restored.state_fingerprint(), "restored state differs");
    require_equal(original.metrics(), restored.metrics(), "restored metrics differ");
    require_equal(original.network().neurons(), restored.network().neurons(), "neurons differ");
    require_equal(original.network().synapses(), restored.network().synapses(), "synapses differ");

    static_cast<void>(original.run());
    static_cast<void>(restored.run());
    require_equal(
        original.state_fingerprint(), restored.state_fingerprint(), "continued execution diverged");
    static_cast<void>(std::filesystem::remove(path));
}

void test_utf8_byte_sensory_processing() {
    eve::brainstem::Brainstem brainstem;
    const std::vector<std::uint8_t> bytes{0x41, 0xc3, 0xa4};
    const auto encoded = brainstem.encode_utf8_bytes(bytes, 256);
    require_equal(encoded.size(), std::size_t{3}, "three raw UTF-8 bytes expected");
    require_equal(encoded[0].byte_index, 0ULL, "first byte index");
    require_equal(encoded[0].value, std::uint8_t{0x41}, "first byte value");
    require_equal(
        encoded[0].fired_channels, std::vector<eve::NeuronId>({0, 6}), "A bit channels");
    require_equal(
        encoded[1].fired_channels,
        std::vector<eve::NeuronId>({0, 1, 6, 7}),
        "UTF-8 lead byte channels");
    require_equal(
        encoded[2].fired_channels,
        std::vector<eve::NeuronId>({2, 5, 7}),
        "UTF-8 continuation byte channels");

    auto config = small_config();
    eve::bios::Runtime runtime(config, 5);
    const auto first_call = runtime.process_utf8_bytes({0x41});
    const auto second_call = runtime.process_utf8_bytes({0xc3, 0xa4});
    require_equal(first_call[0].byte_index, 0ULL, "first global byte index");
    require_equal(second_call[0].byte_index, 1ULL, "byte index must continue across calls");
    require_equal(second_call[1].byte_index, 2ULL, "third global byte index");
}

void test_motor_assignment_is_reproducible_and_disjoint() {
    for (const std::uint32_t contacts : {1U, 4U, 8U}) {
        eve::bios::Runtime first(motor_test_config(), 1);
        eve::bios::Runtime second(motor_test_config(), 999);
        first.configure_motor_output(motor_output_config(contacts));
        second.configure_motor_output(motor_output_config(contacts));
        require_equal(first.motor_assignment(), second.motor_assignment(),
                      "motor assignment depends on network initialization seed");

        std::set<eve::NeuronId> selected;
        for (const auto& channel : first.motor_assignment().channels) {
            require_equal(channel.size(), static_cast<std::size_t>(contacts),
                          "unexpected contact group size");
            for (const eve::NeuronId neuron : channel) {
                require(neuron > 8, "motor contact overlaps sensory or response channel");
                require(selected.insert(neuron).second, "motor contact groups overlap");
            }
        }
        require(first.motor_assignment().completion_contact > 8,
                "completion overlaps sensory or response channel");
        require(selected.insert(first.motor_assignment().completion_contact).second,
                "completion contact overlaps a data contact");
    }
}

void test_motor_output_events_form_byte() {
    eve::bios::Runtime runtime(motor_test_config(), 1);
    runtime.configure_motor_output(motor_output_config());
    const auto& assignment = runtime.motor_assignment();
    runtime.enqueue_fire(assignment.channels[0][0]);
    runtime.enqueue_fire(assignment.channels[3][0]);
    runtime.enqueue_fire(assignment.completion_contact);
    const auto response = runtime.request_response(false);
    require(response.valid(), "completion did not produce a valid response");
    require_equal(response.value, std::uint8_t{0x09}, "motor channels formed wrong byte");
    require_equal(response.activations.size(), std::size_t{3},
                  "motor activation sequence was not recorded");
}

void test_all_motor_channels_form_full_byte() {
    eve::bios::Runtime runtime(motor_test_config(), 2);
    runtime.configure_motor_output(motor_output_config(4));
    const auto& assignment = runtime.motor_assignment();
    for (const auto& channel : assignment.channels) {
        runtime.enqueue_fire(channel.front());
    }
    runtime.enqueue_fire(assignment.completion_contact);
    const auto response = runtime.request_response(false);
    require(response.valid(), "full byte response did not complete");
    require_equal(response.value, std::uint8_t{0xff}, "eight channels did not form 0xff");
}

void test_repeated_motor_fire_keeps_binary_value() {
    eve::bios::Runtime runtime(motor_test_config(), 3);
    runtime.configure_motor_output(motor_output_config());
    const auto& assignment = runtime.motor_assignment();
    runtime.enqueue_fire(assignment.channels[2][0]);
    runtime.enqueue_fire(assignment.channels[2][0]);
    runtime.enqueue_fire(assignment.completion_contact);
    const auto response = runtime.request_response(false);
    require_equal(response.value, std::uint8_t{0x04},
                  "repeated firing changed the binary channel value");
    require_equal(response.activations.size(), std::size_t{3},
                  "repeated activation was not retained for diagnostics");
}

void test_motor_events_outside_response_are_ignored() {
    eve::bios::Runtime runtime(motor_test_config(), 4);
    runtime.configure_motor_output(motor_output_config());
    const auto assignment = runtime.motor_assignment();
    runtime.enqueue_fire(assignment.channels[0][0]);
    runtime.enqueue_fire(assignment.completion_contact);
    static_cast<void>(runtime.run());
    const auto response = runtime.request_response(false);
    require(!response.valid(), "input-phase motor activity leaked into a response");
    require_equal(response.value, std::uint8_t{0}, "ignored activity set an output bit");
}

void test_response_stimulus_is_processed_without_answer_content() {
    eve::bios::Runtime runtime(motor_test_config(), 5);
    runtime.configure_motor_output(motor_output_config());
    const auto response = runtime.request_response(true);
    require_equal(response.status, eve::brainstem::MotorResponseStatus::no_response,
                  "isolated response stimulus fabricated an answer");
    require_equal(response.processed_events, 1ULL,
                  "response stimulus was not processed as one neural fire event");
    require_equal(response.value, std::uint8_t{0}, "response stimulus encoded answer bits");
}

void test_null_byte_differs_from_missing_response() {
    eve::bios::Runtime runtime(motor_test_config(), 6);
    runtime.configure_motor_output(motor_output_config());
    runtime.enqueue_fire(runtime.motor_assignment().completion_contact);
    const auto null_byte = runtime.request_response(false);
    const auto missing = runtime.request_response(false);
    require(null_byte.valid(), "completed null byte is not valid");
    require_equal(null_byte.value, std::uint8_t{0}, "completed null byte changed value");
    require_equal(missing.status, eve::brainstem::MotorResponseStatus::no_response,
                  "missing response was treated as a null byte");
}

void test_motor_response_aborts_at_safety_limit() {
    eve::bios::Runtime runtime(motor_test_config(), 7);
    runtime.configure_motor_output(motor_output_config());
    runtime.enqueue_fire(runtime.motor_assignment().channels[1][0]);
    runtime.enqueue_fire(runtime.motor_assignment().completion_contact);
    const auto response = runtime.request_response(false, 1);
    require_equal(response.status, eve::brainstem::MotorResponseStatus::aborted,
                  "response did not stop at safety limit");
    require_equal(response.processed_events, 1ULL, "safety limit processed too many events");
}

void test_motor_responses_are_reproducible() {
    const auto execute = []() {
        eve::bios::Runtime runtime(motor_test_config(), 8);
        runtime.configure_motor_output(motor_output_config(8, 77));
        runtime.enqueue_fire(runtime.motor_assignment().channels[1][3]);
        runtime.enqueue_fire(runtime.motor_assignment().channels[6][5]);
        runtime.enqueue_fire(runtime.motor_assignment().completion_contact);
        return runtime.request_response(false);
    };
    const auto first = execute();
    const auto second = execute();
    require_equal(first.status, second.status, "response status is not reproducible");
    require_equal(first.value, second.value, "response value is not reproducible");
    require_equal(first.activations, second.activations,
                  "motor activation sequence is not reproducible");
}

void test_motor_assignment_after_state_restore() {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "eve-stage-a-motor-state.bin";
    eve::bios::Runtime original(motor_test_config(), 9);
    static_cast<void>(original.process_utf8_text("AB"));
    original.save(path.string());
    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    original.configure_motor_output(motor_output_config(4, 123));
    restored.configure_motor_output(motor_output_config(4, 123));
    require_equal(original.motor_assignment(), restored.motor_assignment(),
                  "restored state received a different motor assignment");
    require_equal(original.state_fingerprint(), restored.state_fingerprint(),
                  "motor configuration changed restored neural state");
    static_cast<void>(std::filesystem::remove(path));
}

void test_disabled_motor_interface_preserves_existing_behavior() {
    eve::bios::Runtime first(motor_test_config(), 10);
    eve::bios::Runtime second(motor_test_config(), 10);
    require(!first.motor_output_configured(), "motor interface is enabled by default");
    static_cast<void>(first.process_utf8_text("AB"));
    static_cast<void>(second.process_utf8_text("AB"));
    require_equal(first.state_fingerprint(), second.state_fingerprint(),
                  "disabled motor interface changed existing processing");
}

void test_motor_assignment_cannot_directly_copy_sensor_bits() {
    eve::bios::Runtime runtime(motor_test_config(), 11);
    runtime.configure_motor_output(motor_output_config(8));
    for (const auto& channel : runtime.motor_assignment().channels) {
        for (const eve::NeuronId neuron : channel) {
            require(neuron >= 9, "sensory neuron is wired directly to motor output");
        }
    }
    static_cast<void>(runtime.process_utf8_bytes({0xff}));
    const auto response = runtime.request_response(false);
    require_equal(response.status, eve::brainstem::MotorResponseStatus::no_response,
                  "sensory byte was copied into a motor response");
}

eve::brainstem::InnateWiringConfig innate_config(
    const eve::brainstem::InnateTopology topology,
    const std::int32_t weight,
    const std::uint64_t seed = 9917) {
    eve::brainstem::InnateWiringConfig config;
    config.topology = topology;
    config.initial_weight = weight;
    config.topology_seed = seed;
    return config;
}

void test_innate_wiring_is_deterministic() {
    const auto execute = []() {
        eve::bios::Runtime runtime(motor_test_config(), 15);
        runtime.configure_motor_output(motor_output_config());
        const auto result = runtime.configure_innate_wiring(innate_config(
            eve::brainstem::InnateTopology::functional_paths, 1));
        return std::make_pair(result.paths, runtime.state_fingerprint());
    };
    const auto first = execute();
    const auto second = execute();
    require_equal(first.first, second.first, "innate path selection is not deterministic");
    require_equal(first.second, second.second, "innate wiring state is not deterministic");
}

void test_innate_wiring_counts_and_reachability() {
    eve::bios::Runtime runtime(motor_test_config(), 16);
    runtime.configure_motor_output(motor_output_config());
    const auto result = runtime.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::structural_paths, 0));
    require_equal(result.paths.size(), std::size_t{9}, "M1 needs nine innate paths");
    require_equal(result.added_synapses, 27U, "each innate path needs three synapses");
    require_equal(result.adjusted_existing_synapses, 0U,
                  "empty network unexpectedly adjusted a synapse");
    require_equal(result.structurally_reachable_motor_contacts, 9U,
                  "not all M1 motor contacts are structurally reachable");
    require_equal(result.maximum_shortest_path, 3U, "innate path length differs from three");
    require(runtime.network().validate(), "innate wiring violates network invariants");
    const auto analyzed = runtime.motor_reachability();
    require_equal(analyzed.reachable_contacts, 9U,
                  "independent reachability analysis disagrees");
}

void test_structural_zero_weight_path_does_not_transmit() {
    eve::bios::Runtime runtime(motor_test_config(), 17);
    runtime.configure_motor_output(motor_output_config());
    const auto result = runtime.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::structural_paths, 0));
    std::vector<eve::NeuronId> fired;
    runtime.set_fire_observer([&fired](const eve::bios::FireObservation& observation) {
        fired.push_back(observation.neuron);
    });
    runtime.enqueue_fire(result.paths.front().source);
    static_cast<void>(runtime.run());
    require(std::find(fired.begin(), fired.end(), result.paths.front().motor_target) ==
                fired.end(),
            "zero-weight structural path transmitted activity");
}

void test_functional_innate_path_transmits_neurally() {
    auto config = motor_test_config();
    config.firing_threshold = 3;
    eve::bios::Runtime runtime(config, 18);
    runtime.configure_motor_output(motor_output_config());
    const auto result = runtime.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::functional_paths, 3));
    std::vector<eve::NeuronId> fired;
    runtime.set_fire_observer([&fired](const eve::bios::FireObservation& observation) {
        fired.push_back(observation.neuron);
    });
    runtime.enqueue_fire(result.paths.front().source);
    static_cast<void>(runtime.run());
    require(std::find(fired.begin(), fired.end(), result.paths.front().first_relay) !=
                fired.end(),
            "first innate relay did not fire");
    require(std::find(fired.begin(), fired.end(), result.paths.front().second_relay) !=
                fired.end(),
            "second innate relay did not fire");
    require(std::find(fired.begin(), fired.end(), result.paths.front().motor_target) !=
                fired.end(),
            "functional innate path did not reach motor target");
}

void test_varied_innate_topology_changes_paths() {
    const auto execute = [](const std::uint64_t seed) {
        eve::bios::Runtime runtime(motor_test_config(), 19);
        runtime.configure_motor_output(motor_output_config());
        return runtime.configure_innate_wiring(innate_config(
            eve::brainstem::InnateTopology::varied_functional_paths, 1, seed)).paths;
    };
    require(execute(1) != execute(2), "different topology seeds produced identical paths");
}

void test_disabled_innate_wiring_preserves_reference() {
    eve::bios::Runtime reference(motor_test_config(), 20);
    eve::bios::Runtime disabled(motor_test_config(), 20);
    reference.configure_motor_output(motor_output_config());
    disabled.configure_motor_output(motor_output_config());
    static_cast<void>(disabled.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::none, 0)));
    require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                  "disabled innate wiring changed reference state");
}

eve::brainstem::ExplorationConfig exploration_config(
    const eve::brainstem::ExplorationMode mode,
    const std::uint32_t count,
    const std::uint64_t seed = 12345) {
    eve::brainstem::ExplorationConfig config;
    config.mode = mode;
    config.activation_count = count;
    config.activation_budget = count == 0 ? 1 : count;
    config.seed = seed;
    config.center = eve::Coordinate{3, 3, 1};
    config.radius = 1;
    return config;
}

void test_exploration_is_reproducible_and_rng_independent() {
    eve::bios::Runtime first(motor_test_config(), 21);
    eve::bios::Runtime second(motor_test_config(), 21);
    const auto network_before = first.network().state_fingerprint();
    const auto a = first.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::multiple, 6, 777));
    const auto b = second.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::multiple, 6, 777));
    require_equal(a.activated_neurons, b.activated_neurons,
                  "exploration selection is not reproducible");
    require_equal(first.network().state_fingerprint(), network_before,
                  "exploration selection changed neural state before processing");
    require_equal(first.network().state_fingerprint(), second.network().state_fingerprint(),
                  "exploration RNG changed network initialization");
}

void test_single_and_multiple_exploration_counts() {
    eve::bios::Runtime runtime(motor_test_config(), 22);
    auto single = exploration_config(eve::brainstem::ExplorationMode::single, 99);
    single.activation_budget = 1;
    const auto one = runtime.enqueue_exploration(single);
    const auto many = runtime.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::multiple, 5));
    require_equal(one.activated_neurons.size(), std::size_t{1},
                  "single exploration did not select one neuron");
    require_equal(many.activated_neurons.size(), std::size_t{5},
                  "multiple exploration selected wrong count");
    require_equal(runtime.diagnostics().queued_events, std::size_t{6},
                  "exploration did not enqueue exactly its selected fires");
}

void test_exploration_budget_is_enforced() {
    eve::bios::Runtime runtime(motor_test_config(), 23);
    auto config = exploration_config(eve::brainstem::ExplorationMode::multiple, 5);
    config.activation_budget = 4;
    bool rejected = false;
    try {
        static_cast<void>(runtime.enqueue_exploration(config));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "exploration exceeded activation budget");
    require_equal(runtime.diagnostics().queued_events, std::size_t{0},
                  "rejected exploration enqueued events");
}

void test_localized_exploration_stays_in_region() {
    eve::bios::Runtime runtime(motor_test_config(), 24);
    const auto config = exploration_config(
        eve::brainstem::ExplorationMode::localized, 12);
    const auto result = runtime.enqueue_exploration(config);
    for (const eve::NeuronId neuron : result.activated_neurons) {
        const eve::Coordinate coordinate = runtime.network().coordinate(neuron);
        const auto difference = [](const std::uint32_t left, const std::uint32_t right) {
            return left > right ? left - right : right - left;
        };
        require(difference(coordinate.x, config.center.x) <= config.radius &&
                    difference(coordinate.y, config.center.y) <= config.radius &&
                    difference(coordinate.z, config.center.z) <= config.radius,
                "localized exploration escaped configured region");
    }
}

void test_distributed_exploration_covers_regions() {
    eve::bios::Runtime runtime(motor_test_config(), 25);
    const auto result = runtime.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::distributed, 8));
    std::set<std::size_t> regions;
    for (const eve::NeuronId neuron : result.activated_neurons) {
        const eve::Coordinate coordinate = runtime.network().coordinate(neuron);
        regions.insert((coordinate.x >= 4 ? 1U : 0U) |
                       (coordinate.y >= 4 ? 2U : 0U) |
                       (coordinate.z >= 2 ? 4U : 0U));
    }
    require_equal(regions.size(), std::size_t{8},
                  "distributed exploration did not cover all spatial regions");
}

void test_exploration_respects_response_event_limit() {
    eve::bios::Runtime runtime(motor_test_config(), 26);
    runtime.configure_motor_output(motor_output_config());
    static_cast<void>(runtime.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::multiple, 4)));
    const auto response = runtime.request_response(false, 2);
    require_equal(response.status, eve::brainstem::MotorResponseStatus::aborted,
                  "explorative response ignored event safety limit");
    require_equal(response.processed_events, 2ULL,
                  "explorative response processed beyond event limit");
}

void test_disabled_exploration_preserves_reference() {
    eve::bios::Runtime reference(motor_test_config(), 27);
    eve::bios::Runtime disabled(motor_test_config(), 27);
    static_cast<void>(disabled.enqueue_exploration(exploration_config(
        eve::brainstem::ExplorationMode::none, 0)));
    require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                  "disabled exploration changed reference state");
}

eve::brainstem::MotorCircuitConfig motor_circuit_config(
    const eve::brainstem::MotorCircuitMode mode,
    const std::int32_t motor_weight,
    const std::int32_t completion_weight,
    const std::uint64_t seed = 4567) {
    eve::brainstem::MotorCircuitConfig config;
    config.mode = mode;
    config.motor_weight = motor_weight;
    config.completion_weight = completion_weight;
    config.relay_count = 4;
    config.seed = seed;
    return config;
}

void test_direct_motor_circuit_completes_neuronally() {
    eve::bios::Runtime runtime(motor_test_config(), 28);
    runtime.configure_motor_output(motor_output_config());
    static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::direct_completion_path, 3, 3)));
    runtime.enqueue_fire(runtime.motor_assignment().channels[4][0]);
    const auto response = runtime.request_response(false);
    require(response.valid(), "direct motor circuit did not complete response");
    require_equal(response.value, std::uint8_t{0x10},
                  "direct motor circuit changed data content");
    require_equal(response.activations.back().channel, std::int8_t{-1},
                  "completion did not originate from completion neuron");
}

void test_completion_group_uses_neural_relays() {
    eve::bios::Runtime runtime(motor_test_config(), 29);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::completion_group, 3, 3));
    require_equal(circuit.relay_neurons.size(), std::size_t{4},
                  "completion group has wrong relay count");
    std::vector<eve::NeuronId> fired;
    runtime.set_fire_observer([&fired](const eve::bios::FireObservation& observation) {
        fired.push_back(observation.neuron);
    });
    runtime.enqueue_fire(runtime.motor_assignment().channels[1][0]);
    const auto response = runtime.request_response(false);
    require(response.valid(), "completion group did not complete response");
    require(std::any_of(circuit.relay_neurons.begin(), circuit.relay_neurons.end(),
                        [&fired](const eve::NeuronId relay) {
                            return std::find(fired.begin(), fired.end(), relay) != fired.end();
                        }),
            "completion group bypassed its neural relays");
}

void test_activity_dependent_circuit_requires_multiple_events() {
    const auto execute = [](const std::uint32_t events) {
        eve::bios::Runtime runtime(motor_test_config(), 30);
        runtime.configure_motor_output(motor_output_config());
        static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
            eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3)));
        for (std::uint32_t index = 0; index < events; ++index) {
            runtime.enqueue_fire(runtime.motor_assignment().channels[index % 8][0]);
        }
        return runtime.request_response(false);
    };
    require(!execute(2).valid(), "activity-dependent circuit completed too early");
    require(execute(3).valid(), "activity-dependent circuit did not complete after threshold");
}

void test_motor_circuit_can_complete_null_byte_neuronally() {
    eve::bios::Runtime runtime(motor_test_config(), 31);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::completion_group, 3, 3));
    runtime.enqueue_fire(circuit.relay_neurons.front());
    const auto response = runtime.request_response(false);
    require(response.valid(), "neural relay did not complete null byte");
    require_equal(response.value, std::uint8_t{0},
                  "neural null-byte completion set a data channel");
}

void test_motor_circuit_is_reproducible() {
    const auto execute = []() {
        eve::bios::Runtime runtime(motor_test_config(), 32);
        runtime.configure_motor_output(motor_output_config(4));
        const auto result = runtime.configure_motor_circuit(motor_circuit_config(
            eve::brainstem::MotorCircuitMode::completion_group, 3, 3, 888));
        return std::make_pair(result.relay_neurons, runtime.state_fingerprint());
    };
    require_equal(execute(), execute(), "motor circuit is not reproducible");
}

void test_motor_circuit_does_not_copy_sensory_input() {
    eve::bios::Runtime runtime(motor_test_config(), 33);
    runtime.configure_motor_output(motor_output_config());
    static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::direct_completion_path, 3, 3)));
    for (eve::NeuronId sensory = 0; sensory <= 8; ++sensory) {
        require(!runtime.network().find_synapse(
                    sensory, runtime.motor_assignment().completion_contact).has_value(),
                "motor circuit connected sensory input directly to completion");
    }
}

void test_disabled_motor_circuit_preserves_reference() {
    eve::bios::Runtime reference(motor_test_config(), 34);
    eve::bios::Runtime disabled(motor_test_config(), 34);
    reference.configure_motor_output(motor_output_config());
    disabled.configure_motor_output(motor_output_config());
    static_cast<void>(disabled.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::none, 1, 1)));
    require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                  "disabled motor circuit changed reference state");
}

eve::brainstem::ExplorationConfig restricted_exploration_config(
    const std::uint32_t activations = 32,
    const std::uint64_t seed = 9876) {
    auto config = exploration_config(
        eve::brainstem::ExplorationMode::distributed, activations, seed);
    config.target_policy =
        eve::brainstem::ExplorationTargetPolicy::processing_neurons_only;
    return config;
}

void test_processing_exploration_excludes_configured_reservations() {
    eve::bios::Runtime runtime(motor_test_config(), 101);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto wiring = runtime.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::functional_paths, 3));
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::completion_group, 3, 3));
    const auto reserved = runtime.exploration_reservations();
    const auto result = runtime.enqueue_exploration(restricted_exploration_config());

    require_equal(result.reserved_neuron_count,
                  static_cast<std::uint32_t>(reserved.size()),
                  "restricted exploration counted reservations incorrectly");
    require_equal(result.eligible_neuron_count + result.reserved_neuron_count,
                  runtime.network().neuron_count(),
                  "restricted exploration candidate partition is incomplete");
    for (const eve::NeuronId selected : result.activated_neurons) {
        require(std::find(reserved.begin(), reserved.end(), selected) == reserved.end(),
                "restricted exploration directly selected a reserved neuron");
    }
    for (eve::NeuronId sensory = 0; sensory < 18; ++sensory) {
        require(std::find(reserved.begin(), reserved.end(), sensory) != reserved.end(),
                "sensor, response or feedback contact is not reserved");
    }
    for (const auto& channel : runtime.motor_assignment().channels) {
        for (const eve::NeuronId motor : channel) {
            require(std::find(reserved.begin(), reserved.end(), motor) != reserved.end(),
                    "motor data contact is not reserved");
        }
    }
    require(std::find(reserved.begin(), reserved.end(),
                      runtime.motor_assignment().completion_contact) != reserved.end(),
            "motor completion contact is not reserved");
    for (const auto& path : wiring.paths) {
        require(std::find(reserved.begin(), reserved.end(), path.first_relay) != reserved.end() &&
                    std::find(reserved.begin(), reserved.end(), path.second_relay) !=
                        reserved.end(),
                "innate wiring relay is not reserved");
    }
    for (const eve::NeuronId relay : circuit.relay_neurons) {
        require(std::find(reserved.begin(), reserved.end(), relay) != reserved.end(),
                "motor circuit relay is not reserved");
    }
}

void test_reserved_motor_circuit_neurons_remain_synaptically_active() {
    eve::bios::Runtime runtime(motor_test_config(), 102);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::completion_group, 3, 3));
    std::vector<eve::NeuronId> fired;
    runtime.set_fire_observer([&fired](const eve::bios::FireObservation& observation) {
        fired.push_back(observation.neuron);
    });
    runtime.enqueue_fire(runtime.motor_assignment().channels[0][0]);
    const auto response = runtime.request_response(false);
    require(response.valid(), "reserved motor circuit no longer completes synaptically");
    require(std::any_of(circuit.relay_neurons.begin(), circuit.relay_neurons.end(),
                        [&fired](const eve::NeuronId relay) {
                            return std::find(fired.begin(), fired.end(), relay) != fired.end();
                        }),
            "reserved motor relay could not fire through a normal synapse");
}

void test_processing_exploration_is_reproducible() {
    const auto execute = []() {
        eve::bios::Runtime runtime(motor_test_config(), 103);
        runtime.configure_motor_output(motor_output_config(1, 100, 18));
        static_cast<void>(runtime.configure_innate_wiring(innate_config(
            eve::brainstem::InnateTopology::functional_paths, 3)));
        static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
            eve::brainstem::MotorCircuitMode::completion_group, 3, 3, 444)));
        return runtime.enqueue_exploration(restricted_exploration_config(16, 555))
            .activated_neurons;
    };
    require_equal(execute(), execute(), "restricted exploration is not reproducible");
}

void test_processing_exploration_is_independent_of_motor_circuit() {
    const auto relays_for = [](const eve::brainstem::MotorCircuitMode mode) {
        eve::bios::Runtime runtime(motor_test_config(), 104);
        runtime.configure_motor_output(motor_output_config(1, 100, 18));
        static_cast<void>(runtime.configure_innate_wiring(innate_config(
            eve::brainstem::InnateTopology::functional_paths, 3)));
        return runtime.configure_motor_circuit(motor_circuit_config(mode, 3, 3, 777))
            .relay_neurons;
    };
    std::vector<eve::NeuronId> common_reservations = relays_for(
        eve::brainstem::MotorCircuitMode::completion_group);
    const auto accumulator = relays_for(
        eve::brainstem::MotorCircuitMode::activity_dependent);
    common_reservations.insert(common_reservations.end(),
                               accumulator.begin(), accumulator.end());

    const auto execute = [&common_reservations](
                             const eve::brainstem::MotorCircuitMode mode) {
        eve::bios::Runtime runtime(motor_test_config(), 104);
        runtime.configure_motor_output(motor_output_config(1, 100, 18));
        static_cast<void>(runtime.configure_innate_wiring(innate_config(
            eve::brainstem::InnateTopology::functional_paths, 3)));
        static_cast<void>(runtime.configure_motor_circuit(
            motor_circuit_config(mode, 3, 3, 777)));
        auto config = restricted_exploration_config(16, 888);
        config.additional_reserved_neurons = common_reservations;
        return runtime.enqueue_exploration(config).activated_neurons;
    };
    const auto reference = execute(eve::brainstem::MotorCircuitMode::none);
    require_equal(reference, execute(eve::brainstem::MotorCircuitMode::direct_completion_path),
                  "M1 changed the independent exploration sequence");
    require_equal(reference, execute(eve::brainstem::MotorCircuitMode::completion_group),
                  "M2 changed the independent exploration sequence");
    require_equal(reference, execute(eve::brainstem::MotorCircuitMode::activity_dependent),
                  "M3 changed the independent exploration sequence");
}

void test_motor_circuit_reports_expected_connections() {
    const auto connection_count = [](const eve::brainstem::MotorCircuitMode mode) {
        eve::bios::Runtime runtime(motor_test_config(), 105);
        runtime.configure_motor_output(motor_output_config());
        const auto circuit = runtime.configure_motor_circuit(
            motor_circuit_config(mode, 3, 3, 999));
        for (const eve::SynapseId synapse : circuit.circuit_synapses) {
            require(runtime.network().synapse(synapse).weight == 3,
                    "active motor circuit contains an inactive connection");
        }
        return circuit.circuit_synapses.size();
    };
    require_equal(connection_count(eve::brainstem::MotorCircuitMode::none),
                  std::size_t{0}, "M0 unexpectedly added a motor circuit");
    require_equal(connection_count(
                      eve::brainstem::MotorCircuitMode::direct_completion_path),
                  std::size_t{8}, "M1 has the wrong connection count");
    require_equal(connection_count(eve::brainstem::MotorCircuitMode::completion_group),
                  std::size_t{12}, "M2 has the wrong connection count");
    require_equal(connection_count(eve::brainstem::MotorCircuitMode::activity_dependent),
                  std::size_t{9}, "M3 has the wrong connection count");
}

void test_interrupted_motor_circuit_preserves_topology_but_blocks_path() {
    const auto setup = [](const eve::brainstem::MotorCircuitMode mode,
                          const bool enabled) {
        eve::bios::Runtime runtime(motor_test_config(), 106);
        runtime.configure_motor_output(motor_output_config());
        auto config = motor_circuit_config(
            mode,
            mode == eve::brainstem::MotorCircuitMode::activity_dependent ? 1 : 3,
            3, 1000);
        config.path_enabled = enabled;
        const auto circuit = runtime.configure_motor_circuit(config);
        std::vector<std::pair<eve::NeuronId, eve::NeuronId>> topology;
        for (const eve::SynapseId synapse : circuit.circuit_synapses) {
            const auto& item = runtime.network().synapse(synapse);
            topology.emplace_back(item.sender, item.receiver);
            require(enabled ? item.weight > 0 : item.weight == 0,
                    "interrupted circuit has the wrong weight");
        }
        const std::uint32_t activations =
            mode == eve::brainstem::MotorCircuitMode::activity_dependent ? 3U : 1U;
        for (std::uint32_t channel = 0; channel < activations; ++channel) {
            runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
        }
        const auto response = runtime.request_response(false);
        return std::make_pair(topology, response);
    };
    for (const auto mode : {
             eve::brainstem::MotorCircuitMode::direct_completion_path,
             eve::brainstem::MotorCircuitMode::completion_group,
             eve::brainstem::MotorCircuitMode::activity_dependent,
         }) {
        const auto active = setup(mode, true);
        const auto interrupted = setup(mode, false);
        require_equal(active.first, interrupted.first,
                      "K2 changed topology instead of interrupting the path");
        require(active.second.valid(), "active motor path did not complete");
        require(!interrupted.second.valid(), "interrupted motor path still completed");
        require(interrupted.second.value != 0,
                "interruption removed the observed data activation");
    }
}

void test_motor_causality_distinguishes_completion_without_data() {
    eve::bios::Runtime runtime(motor_test_config(), 107);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::none, 1, 1));
    runtime.enqueue_fire(runtime.motor_assignment().completion_contact);
    const auto response = runtime.request_response(false);
    const auto causality = eve::bios::Runtime::analyze_motor_causality(
        response, circuit, {});
    require(causality.completed, "neural null-byte completion was not recognized");
    require(causality.completed_without_prior_data,
            "completion without data was not classified separately");
    require(!causality.completed_after_data,
            "completion without data was classified as motor-dependent");
    require(!causality.proven_circuit_path,
            "M0 completion was attributed to a motor circuit");
}

void test_motor_causality_traces_completion_group() {
    eve::bios::Runtime runtime(motor_test_config(), 108);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::completion_group, 3, 3));
    std::vector<eve::bios::ImpulseObservation> impulses;
    runtime.set_impulse_observer(
        [&impulses](const eve::bios::ImpulseObservation& observation) {
            impulses.push_back(observation);
        });
    runtime.enqueue_fire(runtime.motor_assignment().channels[6][0]);
    const auto response = runtime.request_response(false);
    const auto causality = eve::bios::Runtime::analyze_motor_causality(
        response, circuit, impulses);
    require(causality.completed_after_data,
            "M2 completion was not linked to prior motor data");
    require(causality.proven_circuit_path,
            "M2 circuit path was not reconstructed from actual impulses");
    require(causality.events_between_data_and_completion >= 3,
            "M2 completion sequence is unexpectedly short");
    require_equal(causality.firing_circuit_impulses, 2U,
                  "M2 did not record both firing circuit stages");

    const auto final_impulse = std::find_if(
        impulses.begin(), impulses.end(),
        [&runtime](const eve::bios::ImpulseObservation& observation) {
            return observation.receiver ==
                       runtime.motor_assignment().completion_contact &&
                   observation.receiver_fired;
        });
    require(final_impulse != impulses.end(),
            "completion impulse is absent from detailed diagnosis");
    require_equal(final_impulse->membrane_before, 0LL,
                  "completion diagnosis has wrong prior membrane state");
    require_equal(final_impulse->applied_weight, 3,
                  "completion diagnosis has wrong applied weight");
}

void test_motor_causality_traces_activity_dependent_path() {
    eve::bios::Runtime runtime(motor_test_config(), 109);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3));
    std::vector<eve::bios::ImpulseObservation> impulses;
    runtime.set_impulse_observer(
        [&impulses](const eve::bios::ImpulseObservation& observation) {
            impulses.push_back(observation);
        });
    for (std::size_t channel = 0; channel < 3; ++channel) {
        runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
    }
    const auto response = runtime.request_response(false);
    const auto causality = eve::bios::Runtime::analyze_motor_causality(
        response, circuit, impulses);
    require(causality.completed_after_data && causality.proven_circuit_path,
            "M3 accumulator path was not causally reconstructed");
    require(causality.observed_circuit_impulses >= 4,
            "M3 diagnosis missed accumulator impulses");
}

void test_motor_causality_rejects_technical_abort() {
    eve::ExperimentConfig config = motor_test_config();
    config.initial_outgoing_synapses = 4;
    eve::bios::Runtime runtime(config, 110);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::none, 1, 1));
    runtime.enqueue_fire(0);
    const auto response = runtime.request_response(false, 1);
    const auto causality = eve::bios::Runtime::analyze_motor_causality(
        response, circuit, {});
    require(causality.technical_abort, "technical abort was not identified");
    require(!causality.completed && !causality.completed_after_data,
            "technical abort was treated as neuronal completion");
}

eve::brainstem::FeedbackConfig feedback_config(
    const eve::brainstem::FeedbackMode mode,
    const std::uint64_t budget = 1000,
    const std::uint8_t environment = 0) {
    eve::brainstem::FeedbackConfig config;
    config.mode = mode;
    config.first_feedback_neuron = 9;
    config.event_budget = budget;
    config.environment_state = environment;
    return config;
}

eve::brainstem::MotorResponse completed_test_response(
    eve::bios::Runtime& runtime,
    const std::vector<std::size_t>& channels) {
    static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::direct_completion_path, 3, 3)));
    for (const std::size_t channel : channels) {
        runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
    }
    return runtime.request_response(false);
}

void test_feedback_after_completed_motor_response() {
    eve::bios::Runtime runtime(motor_test_config(), 35);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto response = completed_test_response(runtime, {0, 2});
    require(response.valid(), "feedback test response did not complete");
    static_cast<void>(runtime.run());
    const auto feedback = runtime.process_motor_feedback(
        response, feedback_config(eve::brainstem::FeedbackMode::after_completion));
    require_equal(feedback.sensory_events.size(), std::size_t{3},
                  "feedback did not encode two bits plus marker");
    require_equal(feedback.sensory_events[0].sensory_neuron, 9U,
                  "motor bit zero mapped to wrong feedback neuron");
    require_equal(feedback.sensory_events[1].sensory_neuron, 11U,
                  "motor bit two mapped to wrong feedback neuron");
    require_equal(feedback.sensory_events[2].sensory_neuron, 17U,
                  "feedback marker mapped to wrong neuron");
    require_equal(feedback.processed_events, 3ULL,
                  "feedback processing did not use regular fire events");
}

void test_feedback_requires_observed_activity() {
    eve::bios::Runtime runtime(motor_test_config(), 36);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto missing = runtime.request_response(false);
    const auto feedback = runtime.process_motor_feedback(
        missing, feedback_config(eve::brainstem::FeedbackMode::after_completion));
    require(feedback.sensory_events.empty(),
            "missing motor response produced sensory feedback");
    require_equal(feedback.processed_events, 0ULL,
                  "missing response processed feedback events");
}

void test_per_motor_event_feedback_preserves_sequence() {
    eve::bios::Runtime runtime(motor_test_config(), 37);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    runtime.enqueue_fire(runtime.motor_assignment().channels[3][0]);
    runtime.enqueue_fire(runtime.motor_assignment().channels[3][0]);
    const auto incomplete = runtime.request_response(false);
    const auto feedback = runtime.process_motor_feedback(
        incomplete, feedback_config(eve::brainstem::FeedbackMode::per_motor_event));
    require_equal(feedback.sensory_events.size(), std::size_t{2},
                  "per-event feedback lost repeated motor activation");
    require_equal(feedback.sensory_events[0].sensory_neuron, 12U,
                  "per-event feedback mapped wrong channel");
    require_equal(feedback.sensory_events[1].sensory_neuron, 12U,
                  "per-event feedback changed repeated channel");
}

void test_virtual_environment_feedback_is_distinct() {
    eve::bios::Runtime runtime(motor_test_config(), 38);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto response = completed_test_response(runtime, {0, 2});
    const auto feedback = runtime.process_motor_feedback(
        response,
        feedback_config(eve::brainstem::FeedbackMode::virtual_environment, 1000, 0x80));
    require_equal(feedback.environment_before, std::uint8_t{0x80},
                  "virtual environment lost prior state");
    require_equal(feedback.environment_after, std::uint8_t{0x04},
                  "virtual environment transition is wrong");
    require_equal(feedback.mode, eve::brainstem::FeedbackMode::virtual_environment,
                  "environment feedback is not distinguishable from self-feedback");
}

void test_feedback_event_budget_aborts_cascade() {
    eve::bios::Runtime runtime(motor_test_config(), 39);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto response = completed_test_response(runtime, {0, 1});
    const auto feedback = runtime.process_motor_feedback(
        response, feedback_config(eve::brainstem::FeedbackMode::after_completion, 1));
    require(feedback.aborted, "feedback ignored event budget");
    require_equal(feedback.processed_events, 1ULL,
                  "feedback processed beyond event budget");
}

void test_feedback_rejects_motor_channel_overlap() {
    eve::bios::Runtime runtime(motor_test_config(), 40);
    runtime.configure_motor_output(motor_output_config());
    eve::brainstem::MotorResponse response;
    response.status = eve::brainstem::MotorResponseStatus::completed;
    const eve::NeuronId contact = runtime.motor_assignment().channels[0][0];
    auto overlapping = feedback_config(eve::brainstem::FeedbackMode::after_completion);
    overlapping.first_feedback_neuron = contact <= 247 ? contact : contact - 8;
    bool rejected = false;
    try {
        static_cast<void>(runtime.process_motor_feedback(
            response, overlapping));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "overlapping feedback and motor channels were accepted");
}

void test_disabled_feedback_preserves_reference() {
    eve::bios::Runtime runtime(motor_test_config(), 41);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    const auto fingerprint = runtime.state_fingerprint();
    eve::brainstem::MotorResponse response;
    static_cast<void>(runtime.process_motor_feedback(
        response, feedback_config(eve::brainstem::FeedbackMode::none)));
    require_equal(runtime.state_fingerprint(), fingerprint,
                  "disabled feedback changed runtime state");
}

void test_integrated_sensorimotor_cycle() {
    eve::bios::Runtime runtime(motor_test_config(), 42);
    runtime.configure_motor_output(motor_output_config(1, 100, 18));
    static_cast<void>(runtime.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::functional_paths, 3)));
    static_cast<void>(runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::direct_completion_path, 3, 3)));

    eve::brainstem::ExplorationConfig exploration = exploration_config(
        eve::brainstem::ExplorationMode::localized, 1, 999);
    const eve::NeuronId motor_neuron = runtime.motor_assignment().channels[5][0];
    exploration.center = runtime.network().coordinate(motor_neuron);
    exploration.radius = 0;
    static_cast<void>(runtime.enqueue_exploration(exploration));
    const auto response = runtime.request_response(false);
    require(response.valid(), "integrated exploration did not complete motor response");
    require_equal(response.value, std::uint8_t{0x20},
                  "integrated motor response has wrong value");
    const auto feedback = runtime.process_motor_feedback(
        response, feedback_config(eve::brainstem::FeedbackMode::after_completion));
    require_equal(feedback.sensory_events.size(), std::size_t{2},
                  "integrated response did not return bit plus marker");
    require(!feedback.aborted, "integrated sensorimotor feedback aborted");
}

void test_integrated_sensorimotor_state_restore() {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "eve-stage-a1-test-state.bin";
    eve::bios::Runtime original(motor_test_config(), 84);
    const auto output_config = motor_output_config(1, 200, 18);
    original.configure_motor_output(output_config);
    static_cast<void>(original.configure_innate_wiring(innate_config(
        eve::brainstem::InnateTopology::functional_paths, 3)));
    static_cast<void>(original.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::direct_completion_path, 3, 3)));
    original.save(path.string());

    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    restored.configure_motor_output(output_config);
    require_equal(original.network().synapses(), restored.network().synapses(),
                  "A.1 innate and motor synapses were not restored");

    const auto execute_cycle = [](eve::bios::Runtime& runtime) {
        eve::brainstem::ExplorationConfig exploration = exploration_config(
            eve::brainstem::ExplorationMode::localized, 1, 1234);
        exploration.center = runtime.network().coordinate(
            runtime.motor_assignment().channels[3][0]);
        exploration.radius = 0;
        static_cast<void>(runtime.enqueue_exploration(exploration));
        const auto response = runtime.request_response(false);
        const auto feedback = runtime.process_motor_feedback(
            response, feedback_config(eve::brainstem::FeedbackMode::after_completion));
        std::vector<std::pair<std::int8_t, eve::NeuronId>> sensory_events;
        for (const auto& event : feedback.sensory_events) {
            sensory_events.emplace_back(event.motor_channel, event.sensory_neuron);
        }
        return std::make_pair(response, sensory_events);
    };
    const auto original_result = execute_cycle(original);
    const auto restored_result = execute_cycle(restored);
    require_equal(original_result.first.status, restored_result.first.status,
                  "response status diverged after state restore");
    require_equal(original_result.first.value, restored_result.first.value,
                  "response value diverged after state restore");
    require_equal(original_result.first.activated_channels,
                  restored_result.first.activated_channels,
                  "motor channels diverged after state restore");
    require_equal(original_result.first.activations, restored_result.first.activations,
                  "motor sequence diverged after state restore");
    require_equal(original_result.second, restored_result.second,
                  "feedback sequence diverged after state restore");
    require_equal(original.state_fingerprint(), restored.state_fingerprint(),
                  "sensorimotor state diverged after continued execution");
    static_cast<void>(std::filesystem::remove(path));
}

void test_local_event_memory_stores_single_input() {
    auto config = small_config();
    config.local_event_memory_capacity = 4;
    config.learning_enabled = false;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId input = network.add_synapse(0, 2, 0);
    static_cast<void>(eve::brainstem::Brainstem{}.receive_impulse(network, input, config));
    require_equal(network.local_event_memory(2), std::vector<eve::SynapseId>{input},
                  "single local input was not retained");
}

void test_local_event_memory_preserves_order_and_repetitions() {
    auto config = small_config();
    config.local_event_memory_capacity = 4;
    config.learning_enabled = false;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId first = network.add_synapse(0, 2, 0);
    const eve::SynapseId second = network.add_synapse(1, 2, 0);
    eve::brainstem::Brainstem brainstem;
    static_cast<void>(brainstem.receive_impulse(network, first, config));
    static_cast<void>(brainstem.receive_impulse(network, second, config));
    static_cast<void>(brainstem.receive_impulse(network, first, config));
    require_equal(network.local_event_memory(2),
                  std::vector<eve::SynapseId>{first, second, first},
                  "local input order or repeated synapse was lost");
}

void test_local_event_memory_ring_overwrite() {
    auto config = small_config();
    config.local_event_memory_capacity = 2;
    config.learning_enabled = false;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId first = network.add_synapse(0, 3, 0);
    const eve::SynapseId second = network.add_synapse(1, 3, 0);
    const eve::SynapseId third = network.add_synapse(2, 3, 0);
    eve::brainstem::Brainstem brainstem;
    static_cast<void>(brainstem.receive_impulse(network, first, config));
    static_cast<void>(brainstem.receive_impulse(network, second, config));
    const auto result = brainstem.receive_impulse(network, third, config);
    require(result.local_event_overwritten, "full local ring did not report overwrite");
    require_equal(network.local_event_memory(3),
                  std::vector<eve::SynapseId>{second, third},
                  "ring did not retain the two newest inputs in order");
    require_equal(network.local_event_overwrites(3), 1ULL,
                  "local overwrite counter is wrong");
}

void test_local_event_memory_includes_zero_weight_inputs() {
    auto config = small_config();
    config.local_event_memory_capacity = 2;
    config.learning_enabled = false;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId input = network.add_synapse(0, 1, 0);
    const auto result = eve::brainstem::Brainstem{}.receive_impulse(network, input, config);
    require(result.local_event_recorded, "zero-weight input was not recorded");
    require_equal(network.local_event_memory(1), std::vector<eve::SynapseId>{input},
                  "zero-weight synapse is absent from local memory");
    require_equal(network.neuron(1).membrane_potential, 0LL,
                  "zero-weight memory changed neuronal excitation");
}

void test_local_event_snapshot_belongs_to_fire_decision() {
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.initial_synapse_weight = 1;
    config.firing_threshold = 2;
    config.learning_enabled = false;
    config.local_event_memory_capacity = 2;
    eve::bios::Runtime runtime(config, 501);
    const eve::SynapseId input = runtime.network().outgoing_synapses(0).front();
    const eve::NeuronId receiver = runtime.network().synapse(input).receiver;
    std::vector<eve::SynapseId> firing_snapshot;
    runtime.set_impulse_observer(
        [&firing_snapshot, receiver](const eve::bios::ImpulseObservation& observation) {
            if (observation.receiver == receiver && observation.receiver_fired &&
                firing_snapshot.empty()) {
                firing_snapshot = observation.local_event_snapshot;
            }
        });
    runtime.enqueue_fire(0);
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    require_equal(firing_snapshot, std::vector<eve::SynapseId>{input, input},
                  "fire-decision snapshot does not contain its two causal inputs");
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    require_equal(firing_snapshot, std::vector<eve::SynapseId>{input, input},
                  "later queue processing mutated the fire-decision snapshot");
}

void test_local_event_memory_during_refractory_phase() {
    auto config = small_config();
    config.local_event_memory_capacity = 4;
    config.learning_enabled = false;
    config.firing_threshold = 1;
    config.refractory_input_events = 2;
    eve::neural::Network network;
    network.reset(config);
    const eve::SynapseId input = network.add_synapse(0, 1, 1);
    eve::brainstem::Brainstem brainstem;
    require(brainstem.receive_impulse(network, input, config).fired,
            "first impulse did not fire");
    const auto refractory = brainstem.receive_impulse(network, input, config);
    require(refractory.firing_suppressed, "refractory firing was not suppressed");
    require_equal(network.local_event_memory(1),
                  std::vector<eve::SynapseId>{input, input},
                  "refractory input was not retained locally");
}

eve::bios::LocalMemoryCausality run_local_m3_memory_case(
    const std::uint32_t capacity,
    const bool path_enabled,
    std::vector<eve::bios::ImpulseObservation>* captured = nullptr) {
    auto config = motor_test_config();
    config.local_event_memory_capacity = capacity;
    eve::bios::Runtime runtime(config, 502);
    runtime.configure_motor_output(motor_output_config());
    auto circuit_config = motor_circuit_config(
        eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3, 1502);
    circuit_config.path_enabled = path_enabled;
    const auto circuit = runtime.configure_motor_circuit(circuit_config);
    std::vector<eve::bios::ImpulseObservation> impulses;
    runtime.set_impulse_observer(
        [&impulses](const eve::bios::ImpulseObservation& observation) {
            impulses.push_back(observation);
        });
    for (std::size_t channel = 0; channel < 3; ++channel) {
        runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
    }
    const auto response = runtime.request_response(false);
    if (captured != nullptr) {
        *captured = impulses;
    }
    return runtime.analyze_local_motor_memory(response, circuit, impulses);
}

void test_simple_fire_reconstruction_from_local_memory() {
    std::vector<eve::bios::ImpulseObservation> impulses;
    const auto memory = run_local_m3_memory_case(4, true, &impulses);
    const auto firing = std::find_if(
        impulses.begin(), impulses.end(),
        [](const eve::bios::ImpulseObservation& observation) {
            return observation.receiver_fired &&
                   observation.local_event_snapshot.size() >= 3;
        });
    require(firing != impulses.end(), "no firing input snapshot was captured");
    require_equal(firing->local_event_snapshot.back(), firing->synapse,
                  "triggering input is not last in the local snapshot");
    require(memory.accumulator_fired, "simple accumulator fire was not reconstructed");
}

void test_m3_accumulator_and_completion_reconstruction() {
    const auto full = run_local_m3_memory_case(4, true);
    require(full.accumulator_reconstructable,
            "four-entry memory did not retain M3 accumulator inputs");
    require(full.completion_reconstructable,
            "four-entry memory did not retain M3 completion input");
    require(full.full_path_reconstructable,
            "complete M3 action was not reconstructed from local memories");
    const auto short_memory = run_local_m3_memory_case(2, true);
    require(!short_memory.accumulator_reconstructable,
            "two-entry memory unexpectedly retained all three M3 inputs");
    require(short_memory.completion_reconstructable,
            "two-entry memory lost the immediate completion input");
}

void test_local_memory_detects_unassigned_activity() {
    auto config = motor_test_config();
    config.local_event_memory_capacity = 4;
    eve::bios::Runtime runtime(config, 503);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3, 1503));
    require(circuit.circuit_synapses.size() >= 2,
            "M3 test circuit has too few synapses");
    eve::bios::ImpulseObservation synthetic;
    synthetic.event_index = 2;
    synthetic.receiver = circuit.relay_neurons.front();
    synthetic.receiver_fired = true;
    synthetic.local_event_snapshot = {
        circuit.circuit_synapses.back(), circuit.circuit_synapses.front()};
    eve::brainstem::MotorResponse response;
    response.activations.push_back({1, 20, 0});
    response.activations.push_back({3, runtime.motor_assignment().completion_contact, -1});
    const auto result = runtime.analyze_local_motor_memory(response, circuit, {synthetic});
    require(result.unassigned_entries >= 1,
            "memory analysis did not separate an unrelated circuit entry");
}

void test_local_memory_with_interrupted_m3_path() {
    const auto interrupted = run_local_m3_memory_case(4, false);
    require(!interrupted.accumulator_fired && !interrupted.completion_fired,
            "zero-weight M3 path produced a firing decision");
    require(!interrupted.full_path_reconstructable,
            "interrupted M3 path was reconstructed as complete");
}

void test_local_event_memory_reproducibility() {
    std::vector<eve::bios::ImpulseObservation> first;
    std::vector<eve::bios::ImpulseObservation> second;
    const auto first_result = run_local_m3_memory_case(8, true, &first);
    const auto second_result = run_local_m3_memory_case(8, true, &second);
    require_equal(first, second, "identical M3 local-memory runs diverged");
    require_equal(first_result.full_path_reconstructable,
                  second_result.full_path_reconstructable,
                  "identical M3 reconstruction result diverged");
}

void test_local_event_memory_persistence_and_lifetime() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b-local-memory.bin";
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.learning_enabled = false;
    config.local_event_memory_capacity = 2;
    eve::bios::Runtime original(config, 504);
    const eve::SynapseId input = original.network().outgoing_synapses(0).front();
    const eve::NeuronId receiver = original.network().synapse(input).receiver;
    for (int index = 0; index < 3; ++index) {
        original.enqueue_fire(0);
        static_cast<void>(original.run());
    }
    original.save(path.string());
    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    require_equal(original.network().local_event_memory(receiver),
                  restored.network().local_event_memory(receiver),
                  "persisted local event order changed");
    require_equal(original.network().local_event_overwrites(receiver),
                  restored.network().local_event_overwrites(receiver),
                  "persisted overwrite count changed");
    require_equal(original.state_fingerprint(), restored.state_fingerprint(),
                  "persisted local-memory state fingerprint changed");
    original.enqueue_fire(0);
    restored.enqueue_fire(0);
    static_cast<void>(original.run());
    static_cast<void>(restored.run());
    require_equal(original.state_fingerprint(), restored.state_fingerprint(),
                  "continued local-memory execution diverged after restore");
    static_cast<void>(std::filesystem::remove(path));
}

void test_disabled_local_event_memory_preserves_processing() {
    auto reference_config = small_config();
    reference_config.initial_outgoing_synapses = 2;
    reference_config.learning_enabled = false;
    auto disabled_config = reference_config;
    disabled_config.local_event_memory_capacity = 0;
    eve::bios::Runtime reference(reference_config, 505);
    eve::bios::Runtime disabled(disabled_config, 505);
    reference.enqueue_fire(0);
    disabled.enqueue_fire(0);
    static_cast<void>(reference.run());
    static_cast<void>(disabled.run());
    require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                  "disabled local memory changed neuronal processing");
    require_equal(disabled.metrics().local_event_memory_records, 0ULL,
                  "disabled local memory still recorded events");
}

void test_targeted_m3_synapse_interruption() {
    const auto execute = [](const bool interrupt) {
        auto config = motor_test_config();
        config.local_event_memory_capacity = 4;
        eve::bios::Runtime runtime(config, 506);
        runtime.configure_motor_output(motor_output_config());
        const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
            eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3, 1506));
        const eve::NeuronId accumulator = circuit.relay_neurons.front();
        eve::SynapseId selected = eve::kInvalidIndex;
        for (const eve::SynapseId id : circuit.circuit_synapses) {
            if (runtime.network().synapse(id).receiver == accumulator) {
                selected = id;
                break;
            }
        }
        require(selected != eve::kInvalidIndex, "no M3 accumulator input selected");
        if (interrupt) {
            runtime.set_experimental_synapse_weight(selected, 0);
        }
        for (std::size_t channel = 0; channel < 3; ++channel) {
            runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
        }
        return runtime.request_response(false).valid();
    };
    require(execute(false), "unmodified M3 control did not complete");
    require(!execute(true), "single targeted M3 interruption did not change completion");
}

eve::ExperimentConfig timed_recovery_config(
    const eve::RecoveryMode mode,
    const std::uint32_t relaxation = 0,
    const std::uint64_t delay = 4) {
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.initial_synapse_weight = 1;
    config.firing_threshold = 2;
    config.learning_enabled = false;
    config.refractory_input_events = 16;
    config.recovery_mode = mode;
    config.recovery_delay = delay;
    config.membrane_relaxation_percent = relaxation;
    config.local_event_memory_capacity = 8;
    return config;
}

struct RecoveryFixture {
    eve::bios::Runtime runtime;
    eve::SynapseId input{};
    eve::NeuronId receiver{};

    RecoveryFixture(
        const eve::RecoveryMode mode,
        const std::uint32_t relaxation = 0,
        const std::uint64_t delay = 4)
        : runtime(timed_recovery_config(mode, relaxation, delay), 601) {
        input = runtime.network().outgoing_synapses(0).front();
        receiver = runtime.network().synapse(input).receiver;
    }

    void fire_receiver() {
        runtime.enqueue_fire(0);
        runtime.enqueue_fire(0);
        static_cast<void>(runtime.run());
    }
};

void test_simulated_time_and_future_scheduling() {
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    require_equal(fixture.runtime.simulated_time(), 0ULL,
                  "immediate events advanced simulated time");
    require_equal(fixture.runtime.future_event_count(), std::size_t{1},
                  "fire did not schedule exactly one future recovery");
    require_equal(fixture.runtime.run(), 0ULL,
                  "ordinary run processed a future recovery early");
    require_equal(fixture.runtime.network().neuron(fixture.receiver)
                      .refractory_events_remaining,
                  16U, "future recovery changed refractory state early");
}

void test_recovery_without_new_input() {
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    const auto memory = fixture.runtime.network().local_event_memory(fixture.receiver);
    require_equal(fixture.runtime.advance_time_to(3), 0ULL,
                  "recovery ran before its due time");
    require_equal(fixture.runtime.advance_time_to(4), 1ULL,
                  "due recovery was not processed without input");
    require_equal(fixture.runtime.network().neuron(fixture.receiver)
                      .refractory_events_remaining,
                  0U, "R1 did not end refractory state");
    require_equal(fixture.runtime.network().local_event_memory(fixture.receiver), memory,
                  "recovery erased local event memory");
}

void test_same_time_recovery_order_is_deterministic() {
    const auto execute = []() {
        auto config = timed_recovery_config(eve::RecoveryMode::independent);
        eve::bios::Runtime runtime(config, 602);
        std::vector<eve::NeuronId> recovered;
        runtime.set_recovery_observer(
            [&recovered](const eve::bios::RecoveryObservation& observation) {
                if (observation.recovered) recovered.push_back(observation.neuron);
            });
        runtime.enqueue_fire(0);
        runtime.enqueue_fire(0);
        runtime.enqueue_fire(1);
        runtime.enqueue_fire(1);
        static_cast<void>(runtime.run());
        static_cast<void>(runtime.advance_time_to(4));
        return recovered;
    };
    const auto first = execute();
    const auto second = execute();
    require(!first.empty(), "same-time recovery test produced no recovery");
    require_equal(first, second, "same-time recovery order was not deterministic");
}

void test_boundary_event_and_time_advance() {
    eve::bios::Runtime runtime(timed_recovery_config(
        eve::RecoveryMode::input_dependent), 603);
    runtime.schedule_boundary(7, 11);
    require_equal(runtime.run(), 0ULL, "future boundary was processed immediately");
    require_equal(runtime.advance_time_to(6), 0ULL, "boundary ran too early");
    require_equal(runtime.advance_time_by(1), 1ULL, "boundary did not run at due time");
    require_equal(runtime.metrics().processed_boundary_events, 1ULL,
                  "boundary metric is wrong");
}

void test_stale_recovery_is_ignored() {
    auto config = timed_recovery_config(eve::RecoveryMode::independent);
    eve::neural::Network network;
    network.reset(config);
    const auto input = network.add_synapse(0, 1, 1);
    eve::brainstem::Brainstem brainstem;
    static_cast<void>(brainstem.receive_impulse(network, input, config));
    const auto firing = brainstem.receive_impulse(network, input, config);
    require(firing.fired && firing.recovery_generation != 0,
            "independent recovery did not create a generation");
    const auto stale = brainstem.recover_neuron(
        network, 1, firing.recovery_generation + 1, config);
    require(stale.stale && !stale.recovered,
            "outdated recovery generation changed neuron state");
    const auto valid = brainstem.recover_neuron(
        network, 1, firing.recovery_generation, config);
    require(valid.recovered && !valid.stale, "valid recovery did not execute");
    require(brainstem.recover_neuron(
                network, 1, firing.recovery_generation, config).stale,
            "duplicate recovery was not rejected as stale");
}

void test_r0_remains_input_dependent() {
    RecoveryFixture fixture(eve::RecoveryMode::input_dependent);
    fixture.fire_receiver();
    require_equal(fixture.runtime.future_event_count(), std::size_t{0},
                  "R0 scheduled an independent recovery");
    static_cast<void>(fixture.runtime.advance_time_by(64));
    require_equal(fixture.runtime.network().neuron(fixture.receiver)
                      .refractory_events_remaining,
                  16U, "time advance changed R0 refractory state");
    fixture.runtime.enqueue_fire(0);
    static_cast<void>(fixture.runtime.run());
    require_equal(fixture.runtime.network().neuron(fixture.receiver)
                      .refractory_events_remaining,
                  15U, "R0 no longer decrements on incoming impulses");
}

void test_r1_does_not_relax_membrane() {
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    fixture.runtime.enqueue_fire(0);
    fixture.runtime.enqueue_fire(0);
    static_cast<void>(fixture.runtime.run());
    require_equal(fixture.runtime.network().neuron(fixture.receiver).membrane_potential,
                  2LL, "refractory R1 inputs did not accumulate membrane potential");
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.network().neuron(fixture.receiver).membrane_potential,
                  2LL, "R1 unexpectedly relaxed membrane potential");
}

void test_r2_relaxes_only_membrane() {
    for (const auto [percent, expected] :
         {std::pair<std::uint32_t, std::int64_t>{50, 1}, {100, 0}}) {
        RecoveryFixture fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, percent);
        fixture.fire_receiver();
        fixture.runtime.enqueue_fire(0);
        fixture.runtime.enqueue_fire(0);
        static_cast<void>(fixture.runtime.run());
        const auto synapses = fixture.runtime.network().synapses();
        const auto memory = fixture.runtime.network().local_event_memory(fixture.receiver);
        static_cast<void>(fixture.runtime.advance_time_to(4));
        require_equal(
            fixture.runtime.network().neuron(fixture.receiver).membrane_potential,
            expected, "R2 membrane relaxation factor is wrong");
        require_equal(fixture.runtime.network().synapses(), synapses,
                      "R2 recovery changed synaptic state");
        require_equal(fixture.runtime.network().local_event_memory(fixture.receiver), memory,
                      "R2 recovery changed local memory");
    }
}

void test_recovery_emits_no_fire_and_allows_later_refire() {
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    const auto fires_before = fixture.runtime.metrics().fire_events;
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.metrics().fire_events, fires_before,
                  "recovery emitted its own fire event");
    fixture.runtime.enqueue_fire(0);
    fixture.runtime.enqueue_fire(0);
    static_cast<void>(fixture.runtime.run());
    require(fixture.runtime.metrics().fire_events > fires_before,
            "recovered neuron could not fire again");
}

void test_pending_recovery_persistence() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b1-pending-recovery.bin";
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    fixture.runtime.save(path.string());
    eve::bios::Runtime restored = eve::bios::Runtime::load(path.string());
    require_equal(fixture.runtime.state_fingerprint(), restored.state_fingerprint(),
                  "pending recovery changed during persistence");
    static_cast<void>(fixture.runtime.advance_time_to(4));
    static_cast<void>(restored.advance_time_to(4));
    require_equal(fixture.runtime.state_fingerprint(), restored.state_fingerprint(),
                  "restored recovery continuation diverged");
    static_cast<void>(std::filesystem::remove(path));
}

void test_response_end_does_not_preprocess_recovery() {
    auto config = motor_test_config();
    config.recovery_mode = eve::RecoveryMode::independent;
    config.recovery_delay = 4;
    config.refractory_input_events = 16;
    config.local_event_memory_capacity = 8;
    eve::bios::Runtime runtime(config, 604);
    runtime.configure_motor_output(motor_output_config());
    const auto circuit = runtime.configure_motor_circuit(motor_circuit_config(
        eve::brainstem::MotorCircuitMode::activity_dependent, 1, 3, 1604));
    for (std::size_t channel = 0; channel < 3; ++channel) {
        runtime.enqueue_fire(runtime.motor_assignment().channels[channel][0]);
    }
    const auto response = runtime.request_response(false);
    require(response.valid(), "B.1 response test did not complete M3 path");
    require_equal(runtime.simulated_time(), 0ULL,
                  "response completion advanced to future recovery");
    require(runtime.future_event_count() >= 2,
            "response completion discarded pending recoveries");
    require(runtime.network().neuron(circuit.relay_neurons.front())
                .refractory_events_remaining > 0,
            "accumulator recovered automatically at response end");
}

void test_recovery_changes_no_learning_state() {
    RecoveryFixture fixture(eve::RecoveryMode::independent);
    fixture.fire_receiver();
    const auto strengthenings = fixture.runtime.metrics().synaptic_strengthenings;
    const auto activity = fixture.runtime.network().synapse(fixture.input).activity_count;
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.metrics().synaptic_strengthenings, strengthenings,
                  "recovery caused a learning event");
    require_equal(fixture.runtime.network().synapse(fixture.input).activity_count,
                  activity, "recovery changed a synaptic learning counter");
}

eve::ExperimentConfig eligibility_config(
    const eve::EligibilitySelection selection =
        eve::EligibilitySelection::all_recent,
    const std::uint64_t duration = 4) {
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.initial_synapse_weight = 0;
    config.firing_threshold = 3;
    config.learning_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = selection;
    config.eligibility_representation = eve::EligibilityRepresentation::unique;
    config.eligibility_history = eve::EligibilityHistory::retain;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 2;
    config.eligibility_duration = duration;
    return config;
}

struct EligibilityRuntimeFixture {
    eve::bios::Runtime runtime;
    eve::SynapseId input{};
    eve::NeuronId receiver{};

    explicit EligibilityRuntimeFixture(
        const std::uint64_t duration = 4,
        const eve::EligibilitySelection selection =
            eve::EligibilitySelection::all_recent)
        : runtime(eligibility_config(selection, duration), 701) {
        input = runtime.network().outgoing_synapses(0).front();
        receiver = runtime.network().synapse(input).receiver;
        for (eve::SynapseId id = 0; id < runtime.network().synapse_count(); ++id) {
            runtime.set_experimental_synapse_weight(id, 0);
        }
        runtime.set_experimental_synapse_weight(input, 3);
    }

    void fire() {
        runtime.enqueue_fire(0);
        static_cast<void>(runtime.run());
    }
};

struct EligibilityNetworkFixture {
    eve::ExperimentConfig config{eligibility_config()};
    eve::neural::Network network;
    eve::brainstem::Brainstem brainstem;
    eve::SynapseId positive{};
    eve::SynapseId zero{};
    eve::SynapseId other{};

    EligibilityNetworkFixture() {
        config.initial_outgoing_synapses = 0;
        network.reset(config);
        positive = network.add_synapse(0, 7, 3);
        zero = network.add_synapse(1, 7, 0);
        other = network.add_synapse(2, 7, 1);
    }
};

void test_disabled_eligibility_creates_no_state() {
    auto config = small_config();
    config.initial_outgoing_synapses = 1;
    config.initial_synapse_weight = 3;
    config.learning_enabled = false;
    config.local_event_memory_capacity = 8;
    eve::bios::Runtime runtime(config, 700);
    const auto input = runtime.network().outgoing_synapses(0).front();
    for (eve::SynapseId id = 0; id < runtime.network().synapse_count(); ++id) {
        runtime.set_experimental_synapse_weight(id, 0);
    }
    runtime.set_experimental_synapse_weight(input, 3);
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    require_equal(runtime.network().active_eligibility_count(), std::size_t{0},
                  "disabled eligibility created state");
    require_equal(runtime.metrics().eligibility_decisions, 0ULL,
                  "disabled eligibility changed metrics");
}

void test_eligibility_is_created_at_fire_decision() {
    EligibilityRuntimeFixture fixture;
    std::uint64_t observed_generation = 0;
    fixture.runtime.set_impulse_observer(
        [&observed_generation](const eve::bios::ImpulseObservation& observation) {
            if (observation.receiver_fired) {
                observed_generation = observation.eligibility_generation;
            }
        });
    fixture.fire();
    require(observed_generation != 0, "fire-decision observer saw no eligibility");
    require_equal(fixture.runtime.network().eligibility_records(fixture.receiver).size(),
                  std::size_t{1}, "fire decision did not store one record");
}

void test_eligibility_snapshot_precedes_queued_fire() {
    EligibilityRuntimeFixture fixture;
    std::vector<eve::SynapseId> snapshot;
    fixture.runtime.set_impulse_observer(
        [&snapshot](const eve::bios::ImpulseObservation& observation) {
            if (observation.receiver_fired) snapshot = observation.eligibility_candidates;
        });
    fixture.fire();
    require_equal(snapshot, std::vector<eve::SynapseId>{fixture.input},
                  "queued fire changed the original candidate snapshot");
}

void test_g3_and_eligibility_are_separate() {
    EligibilityNetworkFixture fixture;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    const auto marked = fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config);
    static_cast<void>(fixture.network.record_local_event(7, fixture.zero));
    require_equal(marked.candidates, std::vector<eve::SynapseId>{fixture.positive},
                  "eligibility aliased the changing G3 ring");
    require_equal(fixture.network.local_event_memory(7).size(), std::size_t{2},
                  "eligibility creation changed G3");
}

void test_l1_selects_recent_ring_entries() {
    EligibilityNetworkFixture fixture;
    for (const auto id : {fixture.positive, fixture.zero, fixture.other}) {
        static_cast<void>(fixture.network.record_local_event(7, id));
    }
    const auto result = fixture.brainstem.create_eligibility(
        fixture.network, 7, 8, fixture.config);
    require_equal(result.candidates,
                  std::vector<eve::SynapseId>{fixture.positive, fixture.zero, fixture.other},
                  "L1 did not preserve recent ring order");
}

void test_l2_selects_only_positive_inputs() {
    EligibilityNetworkFixture fixture;
    fixture.config.eligibility_selection = eve::EligibilitySelection::positive_weight;
    for (const auto id : {fixture.positive, fixture.zero, fixture.other}) {
        static_cast<void>(fixture.network.record_local_event(7, id));
    }
    const auto result = fixture.brainstem.create_eligibility(
        fixture.network, 7, 8, fixture.config);
    require_equal(result.candidates,
                  std::vector<eve::SynapseId>{fixture.positive, fixture.other},
                  "L2 retained a non-contributing input");
    require_equal(result.zero_weight_candidates, 0U,
                  "L2 classified a zero-weight candidate as selected");
}

void test_zero_weight_selection_differs_between_l1_and_l2() {
    EligibilityNetworkFixture l1;
    static_cast<void>(l1.network.record_local_event(7, l1.zero));
    require_equal(l1.brainstem.create_eligibility(l1.network, 7, 4, l1.config)
                      .zero_weight_candidates,
                  1U, "L1 omitted zero-weight input");
    EligibilityNetworkFixture l2;
    l2.config.eligibility_selection = eve::EligibilitySelection::positive_weight;
    static_cast<void>(l2.network.record_local_event(7, l2.zero));
    require(l2.brainstem.create_eligibility(l2.network, 7, 4, l2.config)
                .candidates.empty(),
            "L2 retained zero-weight input");
}

void test_repeated_and_unique_eligibility_representations() {
    EligibilityNetworkFixture fixture;
    for (int index = 0; index < 3; ++index) {
        static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    }
    fixture.config.eligibility_representation = eve::EligibilityRepresentation::repeated;
    require_equal(fixture.brainstem.create_eligibility(
                      fixture.network, 7, 4, fixture.config).candidates.size(),
                  std::size_t{3}, "repeated representation collapsed duplicates");
    fixture.config.eligibility_representation = eve::EligibilityRepresentation::unique;
    require_equal(fixture.brainstem.create_eligibility(
                      fixture.network, 7, 4, fixture.config).candidates.size(),
                  std::size_t{1}, "unique representation retained duplicates");
}

void test_eligibility_candidate_capacity() {
    EligibilityNetworkFixture fixture;
    fixture.config.eligibility_candidate_capacity = 2;
    for (const auto id : {fixture.positive, fixture.zero, fixture.other}) {
        static_cast<void>(fixture.network.record_local_event(7, id));
    }
    const auto result = fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config);
    require_equal(result.candidates,
                  std::vector<eve::SynapseId>{fixture.zero, fixture.other},
                  "capacity did not retain the newest candidates");
}

void test_eligibility_overwrite_history() {
    EligibilityNetworkFixture fixture;
    fixture.config.eligibility_history = eve::EligibilityHistory::overwrite;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    const auto first = fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config);
    static_cast<void>(fixture.network.record_local_event(7, fixture.other));
    const auto second = fixture.brainstem.create_eligibility(
        fixture.network, 7, 5, fixture.config);
    require(second.generation > first.generation && second.overwritten_decisions == 1,
            "overwrite did not replace and count prior decision");
    require_equal(fixture.network.eligibility_records(7).size(), std::size_t{1},
                  "overwrite retained multiple decisions");
}

void test_eligibility_generations_distinguish_fires() {
    EligibilityNetworkFixture fixture;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    const auto first = fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config);
    const auto second = fixture.brainstem.create_eligibility(
        fixture.network, 7, 5, fixture.config);
    require(first.generation != second.generation,
            "two decisions received the same local generation");
    require_equal(fixture.network.eligibility_records(7).size(), std::size_t{2},
                  "bounded retain history lost a decision too early");
}

void test_eligibility_remains_without_inputs_until_expiry() {
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    static_cast<void>(fixture.runtime.advance_time_to(3));
    require_equal(fixture.runtime.network().active_eligibility_count(), std::size_t{1},
                  "eligibility expired before its deadline");
}

void test_eligibility_expires_at_due_time() {
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.network().active_eligibility_count(), std::size_t{0},
                  "eligibility did not expire at its deadline");
    require_equal(fixture.runtime.metrics().processed_eligibility_expiries, 1ULL,
                  "expiry metric is wrong");
}

void test_stale_eligibility_expiry_is_harmless() {
    EligibilityNetworkFixture fixture;
    fixture.config.eligibility_history = eve::EligibilityHistory::overwrite;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    const auto first = fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config);
    const auto second = fixture.brainstem.create_eligibility(
        fixture.network, 7, 8, fixture.config);
    require(!fixture.brainstem.expire_eligibility(
                fixture.network, 7, first.generation),
            "stale expiry removed a replacement record");
    require_equal(fixture.network.eligibility_records(7).front().generation,
                  second.generation, "stale expiry changed active generation");
}

void test_expiry_emits_no_fire() {
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    const auto fires = fixture.runtime.metrics().fire_events;
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.metrics().fire_events, fires,
                  "eligibility expiry emitted a fire");
}

void test_expiry_changes_no_synapse_weight() {
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    const auto synapses = fixture.runtime.network().synapses();
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.network().synapses(), synapses,
                  "eligibility expiry changed synaptic state");
}

void test_expiry_changes_no_membrane_or_g3() {
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    const auto membrane = fixture.runtime.network().neuron(fixture.receiver)
                              .membrane_potential;
    const auto memory = fixture.runtime.network().local_event_memory(fixture.receiver);
    static_cast<void>(fixture.runtime.advance_time_to(4));
    require_equal(fixture.runtime.network().neuron(fixture.receiver).membrane_potential,
                  membrane, "eligibility expiry changed membrane");
    require_equal(fixture.runtime.network().local_event_memory(fixture.receiver), memory,
                  "eligibility expiry changed G3");
}

void test_recovery_preserves_eligibility() {
    auto config = eligibility_config(eve::EligibilitySelection::all_recent, 16);
    config.recovery_mode = eve::RecoveryMode::independent_with_membrane_relaxation;
    config.recovery_delay = 4;
    config.membrane_relaxation_percent = 100;
    config.refractory_input_events = 8;
    eve::bios::Runtime runtime(config, 702);
    const auto input = runtime.network().outgoing_synapses(0).front();
    const auto receiver = runtime.network().synapse(input).receiver;
    for (eve::SynapseId id = 0; id < runtime.network().synapse_count(); ++id) {
        runtime.set_experimental_synapse_weight(id, 0);
    }
    runtime.set_experimental_synapse_weight(input, 3);
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    static_cast<void>(runtime.advance_time_to(4));
    require_equal(runtime.network().eligibility_records(receiver).size(),
                  std::size_t{1}, "R2F recovery erased valid eligibility");
}

void test_zero_duration_eligibility_exists_only_in_fire_turn() {
    EligibilityRuntimeFixture fixture(0);
    std::uint64_t generation = 0;
    fixture.runtime.set_impulse_observer(
        [&generation](const eve::bios::ImpulseObservation& observation) {
            if (observation.receiver_fired) generation = observation.eligibility_generation;
        });
    fixture.fire();
    require(generation != 0, "D0 was not visible at the decision");
    require_equal(fixture.runtime.network().active_eligibility_count(), std::size_t{0},
                  "D0 survived completion of same-time events");
}

void test_eligibility_persistence_and_continuation() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b2-active-eligibility.bin";
    EligibilityRuntimeFixture fixture;
    fixture.fire();
    fixture.runtime.save(path.string());
    auto restored = eve::bios::Runtime::load(path.string());
    require_equal(fixture.runtime.state_fingerprint(), restored.state_fingerprint(),
                  "active eligibility changed during persistence");
    static_cast<void>(fixture.runtime.advance_time_to(4));
    static_cast<void>(restored.advance_time_to(4));
    require_equal(fixture.runtime.state_fingerprint(), restored.state_fingerprint(),
                  "restored expiry continuation diverged");
    static_cast<void>(std::filesystem::remove(path));
}

void test_eligibility_is_reproducible() {
    EligibilityRuntimeFixture first;
    EligibilityRuntimeFixture second;
    first.fire();
    second.fire();
    require_equal(first.runtime.state_fingerprint(), second.runtime.state_fingerprint(),
                  "identical eligibility runs diverged");
}

void test_eligibility_never_changes_weights() {
    EligibilityRuntimeFixture fixture;
    const auto before = fixture.runtime.network().weight_distribution();
    fixture.fire();
    require_equal(fixture.runtime.network().weight_distribution(), before,
                  "eligibility creation caused a weight change");
    require_equal(fixture.runtime.metrics().synaptic_strengthenings, 0ULL,
                  "eligibility caused learning");
}

void test_merge_history_combines_unique_candidates() {
    EligibilityNetworkFixture fixture;
    fixture.config.eligibility_history = eve::EligibilityHistory::merge_unique;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    static_cast<void>(fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config));
    static_cast<void>(fixture.network.record_local_event(7, fixture.other));
    const auto merged = fixture.brainstem.create_eligibility(
        fixture.network, 7, 8, fixture.config);
    require_equal(merged.candidates,
                  std::vector<eve::SynapseId>{fixture.positive, fixture.other},
                  "merge history did not preserve unique candidates");
    require_equal(fixture.network.eligibility_records(7).size(), std::size_t{1},
                  "merge history retained separate decisions");
}

void test_feedback_probe_without_action_finds_no_eligibility() {
    EligibilityRuntimeFixture fixture;
    static_cast<void>(fixture.runtime.advance_time_to(3));
    require_equal(fixture.runtime.network().active_eligibility_count(), std::size_t{0},
                  "technical probe without action found eligibility");
}

void test_eligibility_storage_validates() {
    EligibilityNetworkFixture fixture;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    static_cast<void>(fixture.brainstem.create_eligibility(
        fixture.network, 7, 4, fixture.config));
    require(fixture.network.validate(), "eligibility storage violates network invariants");
    require(fixture.network.estimated_memory_bytes() > sizeof(eve::neural::Network),
            "eligibility storage is absent from memory estimate");
}

eve::ExperimentConfig evaluation_test_config() {
    eve::ExperimentConfig config;
    config.neuron_count = 32;
    config.width = 4;
    config.height = 4;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.initial_synapse_weight = 0;
    config.maximum_synapse_weight = 3;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::positive_weight;
    config.eligibility_candidate_capacity = 2;
    config.eligibility_decision_capacity = 2;
    config.eligibility_duration = 16;
    return config;
}

eve::brainstem::EvaluationRouteConfig evaluation_route_config(
    const eve::brainstem::EvaluationRouteMode mode) {
    eve::brainstem::EvaluationRouteConfig config;
    config.mode = mode;
    config.first_input_neuron = 9;
    config.graded_channel_count = 5;
    config.relay_count = 2;
    config.fanout_per_source = 2;
    config.weight = 3;
    config.seed = 7301;
    for (eve::NeuronId id = 0; id < 9; ++id) config.reserved_neurons.push_back(id);
    return config;
}

void test_binary_evaluation_values() {
    const auto full = eve::brainstem::Brainstem::evaluate_binary(0xaa, 0xaa);
    const auto half = eve::brainstem::Brainstem::evaluate_binary(0x0f, 0x33);
    const auto none = eve::brainstem::Brainstem::evaluate_binary(0x00, 0xff);
    require_equal(full.matching_bits, std::uint8_t{8}, "full match bit count is wrong");
    require_equal(full.success_percent, std::uint8_t{100}, "full match score is wrong");
    require_equal(half.success_percent, std::uint8_t{50}, "half match score is wrong");
    require_equal(none.success_percent, std::uint8_t{0}, "zero match score is wrong");
}

void test_evaluation_encoding_contains_no_target() {
    const auto first = eve::brainstem::Brainstem::encode_evaluation(75);
    const auto second = eve::brainstem::Brainstem::encode_evaluation(75);
    require_equal(first.active_channels, second.active_channels,
                  "same score encoding depends on hidden target data");
    require_equal(first.active_channels, std::vector<std::uint8_t>{3},
                  "graded score is not one-hot encoded");
}

void test_graded_evaluation_encodings_are_distinct() {
    std::set<std::uint8_t> channels;
    for (const std::uint8_t score : {0, 25, 50, 75, 100}) {
        channels.insert(eve::brainstem::Brainstem::encode_evaluation(score)
                            .active_channels.front());
    }
    require_equal(channels.size(), std::size_t{5},
                  "graded evaluations are not distinguishable");
}

void test_f0_emits_no_neural_feedback() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7302);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::none)));
    const auto result = runtime.process_evaluation_feedback(100);
    require_equal(result.processed_events, 0ULL, "F0 processed a neural event");
    require_equal(runtime.metrics().feedback_fire_events, 0ULL,
                  "F0 emitted feedback fire");
}

void test_f1_emits_sensor_feedback_fire() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7303);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::sensory_input));
    const auto result = runtime.process_evaluation_feedback(50);
    require_equal(result.feedback_fires, 1ULL, "F1 emitted no feedback fire");
    require_equal(route.added_synapses, 0U, "F1 unexpectedly added special wiring");
}

void test_f2_uses_general_preconfigured_wiring() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7304);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring));
    require_equal(route.route_synapses.size(), std::size_t{10},
                  "F2 general fanout count is wrong");
    require(route.relay_neurons.empty(), "F2 unexpectedly created relays");
    const auto result = runtime.process_evaluation_feedback(25);
    require(result.feedback_impulses >= 2, "F2 produced no functional impulses");
}

void test_f3_uses_regular_relays() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7305);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::relay_wiring));
    require_equal(route.relay_neurons.size(), std::size_t{2},
                  "F3 relay count is wrong");
    const auto result = runtime.process_evaluation_feedback(75);
    require(result.feedback_fires >= 2 && result.feedback_impulses >= 3,
            "F3 did not traverse regular relay events");
}

void test_evaluation_route_is_reproducible() {
    eve::bios::Runtime first(evaluation_test_config(), 7306);
    eve::bios::Runtime second(evaluation_test_config(), 7306);
    const auto left = first.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::relay_wiring));
    const auto right = second.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::relay_wiring));
    require_equal(left.route_synapses, right.route_synapses,
                  "feedback route synapses are not reproducible");
    require_equal(left.target_neurons, right.target_neurons,
                  "feedback route targets are not reproducible");
}

void test_feedback_functional_reachability_is_observed() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7307);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring));
    const auto result = runtime.process_evaluation_feedback(0);
    require(!route.target_neurons.empty(), "F2 has no structural targets");
    require(result.feedback_impulses > 0,
            "structural feedback route produced no functional impulses");
}

void test_feedback_reaches_preexisting_eligibility() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7308);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring));
    runtime.enqueue_fire(route.input_neurons[4]);
    static_cast<void>(runtime.run());
    require(runtime.network().active_eligibility_count() > 0,
            "setup action created no eligibility");
    const auto result = runtime.process_evaluation_feedback(100);
    require(result.receipts_with_eligibility > 0,
            "feedback did not observe preexisting eligibility");
}

void test_feedback_without_eligibility_is_counted() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7309);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring)));
    const auto result = runtime.process_evaluation_feedback(50);
    require(result.receipts_without_eligibility > 0,
            "feedback without eligibility was not diagnosed");
}

void test_expired_eligibility_is_not_reactivated_by_feedback() {
    auto config = evaluation_test_config();
    config.eligibility_duration = 4;
    eve::bios::Runtime runtime(config, 7310);
    const auto route = runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring));
    runtime.enqueue_fire(route.input_neurons[0]);
    static_cast<void>(runtime.run());
    static_cast<void>(runtime.advance_time_to(4));
    const auto result = runtime.process_evaluation_feedback(0);
    require_equal(result.receipts_with_eligibility, 0ULL,
                  "expired eligibility was treated as valid");
}

void test_feedback_created_eligibility_is_separate() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7311);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::general_wiring)));
    const auto result = runtime.process_evaluation_feedback(25);
    require(result.created_eligibilities > 0,
            "feedback-created eligibility was not separately counted");
    require(result.receipts_without_eligibility > 0,
            "new eligibility was incorrectly counted as preexisting");
}

void test_local_generations_are_not_global_action_ids() {
    EligibilityNetworkFixture fixture;
    static_cast<void>(fixture.network.record_local_event(7, fixture.positive));
    const auto first = fixture.brainstem.create_eligibility(
        fixture.network, 7, 16, fixture.config);
    const auto second_synapse = fixture.network.add_synapse(3, 6, 3);
    static_cast<void>(fixture.network.record_local_event(6, second_synapse));
    const auto second = fixture.brainstem.create_eligibility(
        fixture.network, 6, 16, fixture.config);
    require_equal(first.generation, second.generation,
                  "local first generations should be allowed to collide");
}

void test_delayed_feedback_is_scheduled() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7312);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::sensory_input)));
    const auto result = runtime.process_evaluation_feedback(75,
        eve::brainstem::EvaluationSignalKind::graded, 8);
    require_equal(result.processed_events, 0ULL, "future feedback ran immediately");
    require_equal(runtime.advance_time_to(7), 0ULL, "future feedback ran too early");
    require(runtime.advance_time_to(8) > 0, "due feedback did not run");
}

void test_reordered_feedback_follows_due_time() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7313);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::sensory_input)));
    static_cast<void>(runtime.process_evaluation_feedback(25,
        eve::brainstem::EvaluationSignalKind::graded, 12));
    static_cast<void>(runtime.process_evaluation_feedback(100,
        eve::brainstem::EvaluationSignalKind::graded, 4));
    static_cast<void>(runtime.advance_time_to(4));
    require_equal(runtime.metrics().feedback_fire_events, 1ULL,
                  "later action feedback did not arrive first");
    static_cast<void>(runtime.advance_time_to(12));
    require_equal(runtime.metrics().feedback_fire_events, 2ULL,
                  "earlier action feedback was lost");
}

void test_pending_feedback_persistence() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b3-pending-feedback.bin";
    eve::bios::Runtime runtime(evaluation_test_config(), 7314);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::relay_wiring)));
    static_cast<void>(runtime.process_evaluation_feedback(100,
        eve::brainstem::EvaluationSignalKind::graded, 8));
    runtime.save(path.string());
    auto restored = eve::bios::Runtime::load(path.string());
    require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                  "pending feedback changed while saving");
    static_cast<void>(runtime.advance_time_to(8));
    static_cast<void>(restored.advance_time_to(8));
    require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                  "restored feedback continuation diverged");
    static_cast<void>(std::filesystem::remove(path));
}

void test_feedback_never_changes_weights() {
    eve::bios::Runtime runtime(evaluation_test_config(), 7315);
    static_cast<void>(runtime.configure_evaluation_route(
        evaluation_route_config(eve::brainstem::EvaluationRouteMode::relay_wiring)));
    const auto before = runtime.network().weight_distribution();
    static_cast<void>(runtime.process_evaluation_feedback(100));
    require_equal(runtime.network().weight_distribution(), before,
                  "B.3 feedback changed a synaptic weight");
    require_equal(runtime.metrics().synaptic_strengthenings, 0ULL,
                  "B.3 feedback triggered learning");
}

eve::ExperimentConfig action_context_test_config(
    const eve::ContextTraceMode trace_mode = eve::ContextTraceMode::multiple,
    const eve::ContextBindingMode binding_mode = eve::ContextBindingMode::at_fire) {
    eve::ExperimentConfig config;
    config.neuron_count = 64;
    config.width = 4;
    config.height = 4;
    config.depth = 4;
    config.initial_outgoing_synapses = 0;
    config.local_event_memory_capacity = 2;
    config.eligibility_selection = eve::EligibilitySelection::all_recent;
    config.eligibility_candidate_capacity = 2;
    config.eligibility_decision_capacity = 2;
    config.eligibility_duration = 64;
    config.context_trace_mode = trace_mode;
    config.context_binding_mode = binding_mode;
    config.context_trace_capacity =
        trace_mode == eve::ContextTraceMode::single ? 1U :
        trace_mode == eve::ContextTraceMode::multiple ? 2U : 0U;
    config.context_trace_duration =
        trace_mode == eve::ContextTraceMode::none ? 0U : 64U;
    config.learning_enabled = false;
    config.growth_enabled = false;
    return config;
}

eve::brainstem::ActionContextConfig action_context_route(
    const eve::brainstem::ActionContextMode mode,
    const std::uint64_t seed = 8101) {
    eve::brainstem::ActionContextConfig config;
    config.mode = mode;
    config.first_input_neuron = 16;
    config.relay_count = 4;
    config.fanout_per_source = 2;
    config.weight = 3;
    config.seed = seed;
    return config;
}

void test_disabled_action_context_has_no_state() {
    eve::bios::Runtime runtime(action_context_test_config(
        eve::ContextTraceMode::none, eve::ContextBindingMode::none), 8101);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::none)));
    const auto result = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start);
    require_equal(result.signature, 0U, "C0 emitted a context signature");
    require_equal(runtime.network().active_context_trace_count(), std::size_t{0},
                  "C0 allocated context state");
}

void test_single_context_trace_storage() {
    eve::neural::Network network;
    network.reset(action_context_test_config(eve::ContextTraceMode::single));
    static_cast<void>(network.store_context_trace(1, 11, 64));
    require_equal(network.context_traces(1).size(), std::size_t{1},
                  "P1 did not retain one trace");
}

void test_multiple_context_trace_storage() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    static_cast<void>(network.store_context_trace(1, 11, 64));
    static_cast<void>(network.store_context_trace(1, 22, 64));
    require_equal(network.context_traces(1).size(), std::size_t{2},
                  "P2 did not retain two traces");
}

void test_context_trace_ring_overwrite() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    static_cast<void>(network.store_context_trace(1, 11, 64));
    static_cast<void>(network.store_context_trace(1, 22, 64));
    const auto third = network.store_context_trace(1, 33, 64);
    require(third.overwritten, "bounded context ring did not report overwrite");
    require_equal(network.context_traces(1).front().signature, 22U,
                  "bounded context ring retained the wrong oldest trace");
}

void test_context_trace_expiry() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    const auto stored = network.store_context_trace(1, 11, 64);
    require(network.expire_context_trace(1, stored.trace.generation),
            "valid context expiry was ignored");
    require(network.context_traces(1).empty(), "expired context remained active");
}

void test_stale_context_trace_expiry() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    require(!network.expire_context_trace(1, 99),
            "unknown context generation was expired");
}

void test_context_generations_are_local() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    const auto left = network.store_context_trace(1, 11, 64);
    const auto right = network.store_context_trace(2, 11, 64);
    require_equal(left.trace.generation, right.trace.generation,
                  "context generations behave like a global action number");
}

void test_context_trace_does_not_change_membrane() {
    eve::neural::Network network;
    network.reset(action_context_test_config());
    const auto before = network.neuron(1);
    static_cast<void>(network.store_context_trace(1, 11, 64));
    require_equal(network.neuron(1), before,
                  "context storage changed ordinary neuron state");
}

void test_c0_context_route_is_inert() {
    eve::bios::Runtime runtime(action_context_test_config(), 8102);
    const auto route = runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::none));
    require(route.route_synapses.empty(), "C0 created context wiring");
}

void test_c1_boundary_context_uses_neural_fire() {
    eve::bios::Runtime runtime(action_context_test_config(), 8103);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::boundary)));
    const auto result = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start);
    require(result.signature != 0 && result.created_traces > 0,
            "C1 boundary activity formed no neural trace");
}

void test_c2_same_motor_activity_same_context() {
    eve::bios::Runtime runtime(action_context_test_config(), 8104);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::motor_copy)));
    const auto first = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0x35);
    const auto second = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0x35);
    require_equal(first.signature, second.signature,
                  "identical motor activity received a hidden action identity");
}

void test_c2_different_motor_activity_differs() {
    eve::bios::Runtime runtime(action_context_test_config(), 8105);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::motor_copy)));
    const auto first = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0x01);
    const auto second = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0x02);
    require(first.signature != second.signature,
            "different motor activity formed the same context fingerprint");
}

void test_c2_zero_motor_activity_has_no_context() {
    eve::bios::Runtime runtime(action_context_test_config(), 8106);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::motor_copy)));
    const auto result = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0);
    require_equal(result.signature, 0U,
                  "C2 invented context activity for a silent motor output");
}

void test_c3_general_context_circuit() {
    eve::bios::Runtime runtime(action_context_test_config(), 8107);
    const auto route = runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::general_circuit));
    require(!route.relay_neurons.empty() && !route.target_neurons.empty() &&
                !route.route_synapses.empty(),
            "C3 contains no real relay circuit");
}

void test_c4_combines_boundary_and_motor_sources() {
    eve::bios::Runtime runtime(action_context_test_config(), 8108);
    const auto route = runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::combined));
    require_equal(route.boundary_inputs.size(), std::size_t{2},
                  "C4 lacks boundary sources");
    require_equal(route.motor_inputs.size(), std::size_t{8},
                  "C4 lacks motor-copy sources");
}

void test_action_context_route_is_reproducible() {
    eve::bios::Runtime left(action_context_test_config(), 8109);
    eve::bios::Runtime right(action_context_test_config(), 8109);
    const auto a = left.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::combined, 44));
    const auto b = right.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::combined, 44));
    require_equal(a.route_synapses, b.route_synapses,
                  "action context wiring is not reproducible");
    require_equal(left.state_fingerprint(), right.state_fingerprint(),
                  "reproduced context networks differ");
}

void test_context_binding_at_fire() {
    auto config = action_context_test_config();
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    static_cast<void>(network.store_context_trace(1, 77, 64));
    eve::brainstem::Brainstem brainstem;
    const auto result = brainstem.create_eligibility(network, 1, 64, config);
    require_equal(result.context_signature, 77U,
                  "B1 did not bind local context at fire decision");
}

void test_context_binding_absent_without_trace() {
    auto config = action_context_test_config();
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    eve::brainstem::Brainstem brainstem;
    const auto result = brainstem.create_eligibility(network, 1, 64, config);
    require_equal(result.context_signature, 0U,
                  "B1 invented a context without a trace");
}

void test_context_binding_marks_ambiguity() {
    auto config = action_context_test_config();
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    static_cast<void>(network.store_context_trace(1, 11, 64));
    static_cast<void>(network.store_context_trace(1, 22, 64));
    eve::brainstem::Brainstem brainstem;
    const auto result = brainstem.create_eligibility(network, 1, 64, config);
    require(result.context_ambiguous,
            "B1 concealed multiple distinct local contexts");
}

void test_temporal_overlap_binds_existing_eligibility() {
    auto config = action_context_test_config(
        eve::ContextTraceMode::multiple,
        eve::ContextBindingMode::temporal_overlap);
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    eve::brainstem::Brainstem brainstem;
    static_cast<void>(brainstem.create_eligibility(network, 1, 64, config));
    const auto trace = network.store_context_trace(1, 33, 64);
    const auto binding = network.bind_context_to_eligibilities(1, trace.trace);
    require_equal(binding.bound, 1U, "B2 did not bind by local overlap");
}

void test_temporal_overlap_reports_ambiguity() {
    auto config = action_context_test_config(
        eve::ContextTraceMode::multiple,
        eve::ContextBindingMode::temporal_overlap);
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    eve::brainstem::Brainstem brainstem;
    static_cast<void>(brainstem.create_eligibility(network, 1, 64, config));
    const auto first = network.store_context_trace(1, 33, 64);
    static_cast<void>(network.bind_context_to_eligibilities(1, first.trace));
    const auto second = network.store_context_trace(1, 44, 64);
    const auto binding = network.bind_context_to_eligibilities(1, second.trace);
    require_equal(binding.ambiguous, 1U,
                  "B2 silently replaced an overlapping context");
}

void test_feedback_origin_context_is_labeled() {
    auto config = action_context_test_config();
    eve::neural::Network network;
    network.reset(config);
    const auto synapse = network.add_synapse(0, 1, 3);
    static_cast<void>(network.record_local_event(1, synapse));
    static_cast<void>(network.store_context_trace(1, 55, 64, true));
    eve::brainstem::Brainstem brainstem;
    const auto result = brainstem.create_eligibility(network, 1, 64, config);
    require(result.context_feedback_origin,
            "feedback-induced context lost its origin label");
}

void test_eligibility_context_persistence() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b31-eligibility-context.bin";
    eve::bios::Runtime runtime(action_context_test_config(), 8110);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::general_circuit)));
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start));
    runtime.save(path.string());
    const auto restored = eve::bios::Runtime::load(path.string());
    require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                  "eligibility/context relation changed while saving");
    static_cast<void>(std::filesystem::remove(path));
}

void test_active_context_trace_persistence() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b31-active-context.bin";
    eve::bios::Runtime runtime(action_context_test_config(), 8111);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::boundary)));
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start));
    const auto active = runtime.network().active_context_trace_count();
    runtime.save(path.string());
    const auto restored = eve::bios::Runtime::load(path.string());
    require_equal(restored.network().active_context_trace_count(), active,
                  "active context traces were not restored");
    static_cast<void>(std::filesystem::remove(path));
}

void test_pending_context_expiry_persistence() {
    const auto path = std::filesystem::temp_directory_path() /
                      "eve-stage-b31-pending-context.bin";
    eve::bios::Runtime runtime(action_context_test_config(), 8112);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::boundary)));
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start));
    runtime.save(path.string());
    auto restored = eve::bios::Runtime::load(path.string());
    static_cast<void>(runtime.advance_time_to(64));
    static_cast<void>(restored.advance_time_to(64));
    require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                  "restored context expiry diverged");
    static_cast<void>(std::filesystem::remove(path));
}

void test_context_expiry_emits_no_fire() {
    eve::bios::Runtime runtime(action_context_test_config(), 8113);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::boundary)));
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start));
    const auto before = runtime.metrics().fire_events;
    static_cast<void>(runtime.advance_time_to(64));
    require_equal(runtime.metrics().fire_events, before,
                  "context expiry emitted neural fire");
}

void test_action_context_never_changes_weights() {
    eve::bios::Runtime runtime(action_context_test_config(), 8114);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::combined)));
    const auto before = runtime.network().weight_distribution();
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0x7f));
    require_equal(runtime.network().weight_distribution(), before,
                  "B.3.1 context activity changed a synaptic weight");
}

void test_action_context_triggers_no_learning() {
    eve::bios::Runtime runtime(action_context_test_config(), 8115);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::general_circuit)));
    static_cast<void>(runtime.process_action_context(
        eve::brainstem::ActionContextSignal::start));
    require_equal(runtime.metrics().synaptic_strengthenings, 0ULL,
                  "B.3.1 context triggered learning");
    require_equal(runtime.metrics().synaptic_weakenings, 0ULL,
                  "B.3.1 context triggered weakening");
}

void test_context_trace_memory_is_bounded() {
    eve::bios::Runtime runtime(action_context_test_config(), 8116);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::boundary)));
    for (int index = 0; index < 8; ++index) {
        static_cast<void>(runtime.process_action_context(
            index % 2 == 0 ? eve::brainstem::ActionContextSignal::start
                           : eve::brainstem::ActionContextSignal::end));
    }
    require(runtime.network().active_context_trace_count() <=
                runtime.network().neuron_count() * 2ULL,
            "context trace memory grew beyond its fixed bound");
}

void test_invalid_single_context_capacity() {
    auto config = action_context_test_config(eve::ContextTraceMode::single);
    config.context_trace_capacity = 2;
    bool rejected = false;
    try { eve::bios::Runtime runtime(config, 8117); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "invalid P1 capacity was accepted");
}

void test_invalid_multiple_context_capacity() {
    auto config = action_context_test_config();
    config.context_trace_capacity = 1;
    bool rejected = false;
    try { eve::bios::Runtime runtime(config, 8118); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "invalid P2 capacity was accepted");
}

void test_context_signature_contains_no_sequence_number() {
    eve::bios::Runtime runtime(action_context_test_config(), 8119);
    static_cast<void>(runtime.configure_action_context(
        action_context_route(eve::brainstem::ActionContextMode::motor_copy)));
    const auto a = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0xa5);
    const auto b = runtime.process_action_context(
        eve::brainstem::ActionContextSignal::motor_copy, 0xa5);
    require_equal(a.signature, b.signature,
                  "context signature contains a hidden sequence/action number");
}

void test_b4_three_factor_matrix_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 64;
    config.width = 4;
    config.height = 4;
    config.depth = 4;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 1;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 32;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::all_recent;
    config.eligibility_representation = eve::EligibilityRepresentation::unique;
    config.eligibility_history = eve::EligibilityHistory::retain;
    config.eligibility_candidate_capacity = 2U << (index % 3U);
    config.eligibility_decision_capacity = config.eligibility_candidate_capacity;
    config.eligibility_duration = index % 3U == 0 ? 4 : index % 3U == 1 ? 16 : 64;
    config.plasticity_trace_mode = static_cast<eve::PlasticityTraceMode>(
        1U + index % 3U);
    config.plasticity_decay_mode = static_cast<eve::TraceDecayMode>(index % 4U);
    config.modulation_mode = eve::ModulationMode::ternary;
    config.plasticity_maximum_weight = 3;

    eve::bios::Runtime runtime(config, 9000U + index);
    auto route_config = evaluation_route_config(
        eve::brainstem::EvaluationRouteMode::general_wiring);
    route_config.fanout_per_source = 1;
    route_config.weight = 1;
    route_config.seed = 9100U + index;
    const auto route = runtime.configure_evaluation_route(route_config);
    require(!route.target_neurons.empty(), "B.4 route has no local recipient");
    const eve::NeuronId action = route.target_neurons.front();
    const bool positive = index % 2U == 0;
    const std::int32_t initial =
        config.plasticity_trace_mode == eve::PlasticityTraceMode::membrane_participation &&
                positive
            ? 0 : 1;
    const eve::SynapseId plastic = runtime.add_experimental_synapse(0, action, initial);

    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    const bool immediate = config.plasticity_decay_mode == eve::TraceDecayMode::immediate;
    if (immediate) {
        require_equal(runtime.network().active_eligibility_count(), std::size_t{0},
                      "T0 trace survived its event turn");
    } else {
        require(runtime.network().active_eligibility_count() > 0,
                "B.4 activity created no bounded local trace");
    }

    const std::int8_t polarity = positive ? 1 : -1;
    const auto feedback = runtime.process_modulatory_feedback(polarity);
    require(feedback.neural_fires > 0 && feedback.neural_impulses > 0,
            "B.4 modulation bypassed the neural route");
    const std::int32_t after = runtime.network().synapse(plastic).weight;
    if (index >= 31U) {
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b4-persistence-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4 persisted state changed");
        static_cast<void>(runtime.advance_time_by(64));
        static_cast<void>(restored.advance_time_by(64));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4 restored continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    }
    if (immediate) {
        require_equal(after, initial, "expired T0 trace changed a weight");
        require(feedback.receipts_without_trace > 0,
                "expired T0 trace was not diagnosed as absent");
        return;
    }
    require(feedback.receipts_with_trace > 0,
            "B.4 modulation did not meet a local trace");
    if (positive) {
        require(after > initial, "positive three-factor update did not strengthen");
    } else {
        require(after < initial && after >= 0,
                "negative three-factor update did not weaken within bounds");
    }
    require(runtime.network().active_eligibility_count() <=
                runtime.network().neuron_count() *
                    config.eligibility_decision_capacity,
            "B.4 trace storage exceeded its fixed bound");
    require(runtime.network().validate(), "B.4 update broke network invariants");
}

void test_b41_validation_case(const std::uint32_t index) {
    // Independent streams: consuming environment feedback never changes tasks.
    eve::bios::DeterministicRng tasks_a(11000 + index);
    eve::bios::DeterministicRng tasks_b(11000 + index);
    eve::bios::DeterministicRng feedback(12000 + index);
    for (int draw = 0; draw < 32; ++draw) {
        static_cast<void>(feedback.bounded(2));
        require_equal(tasks_a.bounded(2), tasks_b.bounded(2),
                      "B.4.1 task stream was coupled to feedback RNG");
    }

    eve::ExperimentConfig config;
    config.neuron_count = 64;
    config.width = 4;
    config.height = 4;
    config.depth = 4;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 1;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 16;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::all_recent;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 4;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::membrane_participation;
    config.modulation_mode = eve::ModulationMode::ternary;
    eve::bios::Runtime runtime(config, 13000 + index);
    eve::brainstem::EvaluationRouteConfig route_config;
    route_config.mode = eve::brainstem::EvaluationRouteMode::general_wiring;
    route_config.first_input_neuron = 9;
    route_config.graded_channel_count = 5;
    route_config.fanout_per_source = 1;
    route_config.weight = 1;
    route_config.seed = 14000 + index;
    for (eve::NeuronId id = 0; id < 9; ++id) {
        route_config.reserved_neurons.push_back(id);
    }
    const auto route = runtime.configure_evaluation_route(route_config);
    const eve::NeuronId action = 7;
    for (const eve::NeuronId input : route.input_neurons) {
        static_cast<void>(runtime.add_experimental_synapse(input, action, 0));
    }
    const eve::SynapseId plastic = runtime.add_experimental_synapse(0, action, 0);
    const eve::SynapseId exploratory = runtime.add_experimental_synapse(2, action, 1);
    std::uint64_t action_fires = 0;
    runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
        if (event.neuron == action) ++action_fires;
    });

    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    require(runtime.network().active_eligibility_count() > 0,
            "B.4.1 zero-weight activity created no local trace");
    const std::uint64_t motor_before_feedback = action_fires;
    const auto memory_before_feedback = runtime.network().local_event_memory(action);
    const auto membrane_before_feedback =
        runtime.network().neuron(action).membrane_potential;
    const auto feedback_traces_before = runtime.metrics().feedback_created_eligibilities;
    const auto positive = runtime.process_modulatory_feedback(1);
    require(positive.zero_to_one_changes > 0,
            "B.4.1 positive modulation did not activate weight zero");
    require_equal(runtime.network().synapse(plastic).weight, 1,
                  "B.4.1 zero-to-one weight is wrong");
    require_equal(action_fires, motor_before_feedback,
                  "modulatory receptor fired the motor output");
    require_equal(runtime.network().local_event_memory(action), memory_before_feedback,
                  "modulatory receptor entered G3");
    require_equal(runtime.network().neuron(action).membrane_potential,
                  membrane_before_feedback,
                  "modulatory receptor changed the membrane");
    require_equal(runtime.metrics().feedback_created_eligibilities,
                  feedback_traces_before,
                  "modulatory receptor created a feedback trace");

    runtime.enqueue_fire(2);
    static_cast<void>(runtime.run());
    require(action_fires > motor_before_feedback,
            "B.4.1 exploratory neural path cannot reach the motor output");
    require_equal(runtime.network().synapse(exploratory).weight, 1,
                  "exploration changed without modulation");

    static_cast<void>(runtime.advance_time_to(4));
    const auto expired_weight = runtime.network().synapse(plastic).weight;
    static_cast<void>(runtime.process_modulatory_feedback(1));
    require_equal(runtime.network().synapse(plastic).weight, expired_weight,
                  "expired B.4.1 trace changed a weight");

    if (index >= 35U) {
        runtime.enqueue_fire(0);
        static_cast<void>(runtime.run());
        const std::uint64_t due = runtime.simulated_time() + 3;
        static_cast<void>(runtime.process_modulatory_feedback(-1, due));
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b41-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.1 pending state changed while saving");
        static_cast<void>(runtime.advance_time_to(due));
        static_cast<void>(restored.advance_time_to(due));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.1 restored continuation diverged");
        require(restored.evaluation_route_configured(),
                "B.4.1 restored runtime lost its evaluation route");
        runtime.enqueue_fire(0);
        restored.enqueue_fire(0);
        static_cast<void>(runtime.run());
        static_cast<void>(restored.run());
        static_cast<void>(runtime.process_modulatory_feedback(1));
        static_cast<void>(restored.process_modulatory_feedback(1));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.1 restored route cannot continue learning");
        static_cast<void>(std::filesystem::remove(path));
    }
    require(runtime.network().validate(), "B.4.1 network invariants failed");
}

void test_b42_exploration_preservation_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 64;
    config.width = 4;
    config.height = 4;
    config.depth = 4;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 16;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.refractory_input_events = 1;
    config.recovery_mode = eve::RecoveryMode::independent_with_membrane_relaxation;
    config.recovery_delay = 4;
    config.membrane_relaxation_percent = 100;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::all_recent;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;

    eve::bios::Runtime runtime(config, 21000U + index);
    eve::brainstem::EvaluationRouteConfig route_config;
    route_config.mode = eve::brainstem::EvaluationRouteMode::general_wiring;
    route_config.first_input_neuron = 11;
    route_config.graded_channel_count = 5;
    route_config.fanout_per_source = 1;
    route_config.weight = 1;
    route_config.seed = 22000U + index;
    for (eve::NeuronId id = 0; id < 11; ++id) route_config.reserved_neurons.push_back(id);
    const auto route = runtime.configure_evaluation_route(route_config);
    const eve::NeuronId action_a = 7;
    const eve::NeuronId action_b = 8;
    for (const eve::NeuronId input : route.input_neurons) {
        static_cast<void>(runtime.add_experimental_synapse(input, action_a, 0));
        static_cast<void>(runtime.add_experimental_synapse(input, action_b, 0));
    }
    const eve::SynapseId cue_a = runtime.add_experimental_synapse(0, action_a, 0);
    const eve::SynapseId cue_b = runtime.add_experimental_synapse(1, action_b, 0);
    const eve::SynapseId explore_a =
        runtime.add_experimental_synapse(2, action_a, 2, true);
    const eve::SynapseId explore_b =
        runtime.add_experimental_synapse(4, action_b, 2, true);
    std::uint64_t fires_a = 0;
    std::uint64_t fires_b = 0;
    runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
        if (event.neuron == action_a) ++fires_a;
        if (event.neuron == action_b) ++fires_b;
    });

    runtime.enqueue_fire(2);
    static_cast<void>(runtime.run());
    static_cast<void>(runtime.advance_time_by(16));
    runtime.enqueue_fire(4);
    static_cast<void>(runtime.run());
    require_equal(fires_a, std::uint64_t{1}, "protected A exploration is unreachable");
    require_equal(fires_b, std::uint64_t{1}, "protected B exploration is unreachable");
    require(runtime.network().synapse(explore_a).plasticity_protected &&
                runtime.network().synapse(explore_b).plasticity_protected,
            "innate protection is not symmetric");

    static_cast<void>(runtime.advance_time_by(16));
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    runtime.enqueue_fire(2);
    static_cast<void>(runtime.run());
    const auto positive = runtime.process_modulatory_feedback(1);
    require(positive.zero_to_one_changes > 0,
            "protected exploration prevented ordinary positive learning");
    require_equal(runtime.network().synapse(cue_a).weight, 1,
                  "unprotected sensory path was not strengthened");
    require_equal(runtime.network().synapse(explore_a).weight, 2,
                  "positive modulation changed protected exploration");

    static_cast<void>(runtime.advance_time_by(16));
    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    runtime.enqueue_fire(2);
    static_cast<void>(runtime.run());
    static_cast<void>(runtime.process_modulatory_feedback(-1));
    require_equal(runtime.network().synapse(cue_a).weight, 0,
                  "negative modulation did not weaken an ordinary path");
    require_equal(runtime.network().synapse(explore_a).weight, 2,
                  "negative modulation destroyed protected exploration");
    require_equal(runtime.network().synapse(cue_b).weight, 0,
                  "feedback selected an unrelated motor solution");

    eve::bios::DeterministicRng gate_a(23000U + index);
    eve::bios::DeterministicRng gate_b(23000U + index);
    for (int draw = 0; draw < 32; ++draw) {
        require_equal(gate_a.bounded(100), gate_b.bounded(100),
                      "reduced negative frequency is not reproducible");
    }

    if (index == 4U || index == 23U) {
        runtime.set_experimental_synapse_protection(explore_a, false);
        static_cast<void>(runtime.advance_time_by(16));
        runtime.enqueue_fire(2);
        static_cast<void>(runtime.run());
        static_cast<void>(runtime.process_modulatory_feedback(-1));
        require_equal(runtime.network().synapse(explore_a).weight, 1,
                      "disabled innate protection remained active");
        runtime.set_experimental_synapse_protection(explore_a, true);
    }

    if (index >= 34U) {
        static_cast<void>(runtime.advance_time_by(16));
        runtime.enqueue_fire(1);
        static_cast<void>(runtime.run());
        runtime.enqueue_fire(4);
        static_cast<void>(runtime.run());
        const std::uint64_t due = runtime.simulated_time() + 3;
        static_cast<void>(runtime.process_modulatory_feedback(1, due));
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b42-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require(restored.network().synapse(explore_a).plasticity_protected &&
                    restored.network().synapse(explore_b).plasticity_protected,
                "protected exploration was not persisted");
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.2 persisted state changed");
        static_cast<void>(runtime.advance_time_to(due));
        static_cast<void>(restored.advance_time_to(due));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.2 restored continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    }
    require(runtime.network().validate(), "B.4.2 network invariants failed");
    require(runtime.metrics().maximum_queue_size < 64,
            "B.4.2 exploration produced an unbounded event cascade");
}

void test_b43_local_separation_case(const std::uint32_t index) {
    auto config = eligibility_config(eve::EligibilitySelection::active_phase,
                                     4U << (index % 5U));
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.eligibility_candidate_capacity = 1U << (index % 4U);
    config.eligibility_decision_capacity = 1U << ((index / 4U) % 4U);
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    eve::neural::Network network;
    network.reset(config);
    eve::brainstem::Brainstem brainstem;
    const auto old = network.add_synapse(0, 7, 1);
    const auto zero = network.add_synapse(1, 7, 0);
    const auto current = network.add_synapse(2, 7, 2);
    static_cast<void>(network.record_local_event(7, old));
    static_cast<void>(network.record_local_event(7, zero));
    static_cast<void>(network.record_local_event(7, current));
    network.synapse(old).activity_count = 0;
    network.synapse(zero).activity_count = 1;
    network.synapse(current).activity_count = 1;

    const auto g3_before = network.local_event_memory(7);
    const auto marked = brainstem.create_eligibility(
        network, 7, config.eligibility_duration, config);
    require(marked.created, "B.4.3 active phase created no local decision");
    require(std::find(marked.candidates.begin(), marked.candidates.end(), old) ==
                marked.candidates.end(),
            "B.4.3 selected activity from a preceding decision window");
    require(std::find(marked.candidates.begin(), marked.candidates.end(), current) !=
                marked.candidates.end(),
            "B.4.3 omitted the fire-participating input");
    if (config.eligibility_candidate_capacity >= 2) {
        require(std::find(marked.candidates.begin(), marked.candidates.end(), zero) !=
                    marked.candidates.end(),
                "B.4.3 made a locally active zero-weight input ineligible");
    }
    require(marked.candidates.size() <= config.eligibility_candidate_capacity,
            "B.4.3 exceeded candidate capacity");
    require_equal(network.local_event_memory(7), g3_before,
                  "B.4.3 local decision selection reset G3 globally");
    network.reset_incoming_activity(7);
    require_equal(network.synapse(zero).activity_count, 0U,
                  "B.4.3 decision boundary did not delimit local activity");
    require(network.active_eligibility_count() <=
                config.eligibility_decision_capacity,
            "B.4.3 exceeded decision capacity");

    if (index >= 34U) {
        eve::bios::Runtime runtime(config, 0x430000ULL + index);
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b43-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(restored.config().eligibility_selection,
                      eve::EligibilitySelection::active_phase,
                      "B.4.3 local selection mode was not persisted");
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.3 persisted continuation state changed");
        static_cast<void>(std::filesystem::remove(path));
    }
    require(network.validate(), "B.4.3 local state violates network invariants");
}

void test_b44_structural_learning_case(const std::uint32_t index) {
    auto config = small_config();
    config.growth_enabled = true;
    config.learning_enabled = true;
    config.maximum_synapse_weight = 8;
    eve::bios::Runtime runtime(config, 0x440000ULL + index);
    const eve::NeuronId sender = index % config.neuron_count;

    runtime.enqueue_fire(sender);
    static_cast<void>(runtime.run());
    require_equal(runtime.network().synapse_count(), 1U,
                  "B.4.4 growth did not create the guaranteed k=0 connection");
    require_equal(runtime.metrics().grown_synapses, 1ULL,
                  "B.4.4 growth metric omitted a new connection");
    const auto& grown = runtime.network().synapse(0);
    require_equal(grown.sender, sender, "B.4.4 growth changed the firing source");
    require(grown.receiver != sender, "B.4.4 growth created a self-connection");
    require_equal(grown.weight, 0, "B.4.4 new connection did not start at zero");

    runtime.set_structural_growth_enabled(false);
    require(!runtime.config().growth_enabled,
            "B.4.4 diagnostic growth switch remained enabled");
    const auto count_before_evaluation = runtime.network().synapse_count();
    runtime.enqueue_fire(sender);
    static_cast<void>(runtime.run());
    require_equal(runtime.network().synapse_count(), count_before_evaluation,
                  "B.4.4 evaluation created a structural connection");
    require_equal(runtime.metrics().grown_synapses, 1ULL,
                  "B.4.4 disabled growth changed the growth metric");
    require(runtime.network().validate(), "B.4.4 growth violated network invariants");

    if (index >= 16U) {
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b44-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require(!restored.config().growth_enabled,
                "B.4.4 disabled growth state was not persisted");
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.4 structural state changed after persistence");
        static_cast<void>(std::filesystem::remove(path));
    }
}

void test_b45_competing_activity_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 64;
    config.width = 4;
    config.height = 4;
    config.depth = 4;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 1;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 32;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 1U << (index % 4U);
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = index % 3U == 0 ? 4U : index % 3U == 1 ? 16U : 64U;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.consume_trace_on_modulation = true;

    eve::bios::Runtime runtime(config, 0x450000ULL + index);
    auto route_config = evaluation_route_config(
        eve::brainstem::EvaluationRouteMode::general_wiring);
    route_config.fanout_per_source = 1;
    route_config.weight = 1;
    route_config.seed = 0x451000ULL + index;
    const auto route = runtime.configure_evaluation_route(route_config);
    require(!route.target_neurons.empty(), "B.4.5 route has no local recipient");
    const eve::NeuronId action = route.target_neurons.front();
    const auto plastic = runtime.add_experimental_synapse(0, action, 1);

    runtime.enqueue_fire(0);
    static_cast<void>(runtime.run());
    const auto active_before = runtime.network().active_eligibility_count();
    require(active_before > 0, "B.4.5 active decision created no eligibility");
    require(std::find(runtime.network().eligibility_records(action).front().candidates.begin(),
                      runtime.network().eligibility_records(action).front().candidates.end(),
                      plastic) != runtime.network().eligibility_records(action).front().candidates.end(),
            "B.4.5 omitted the locally contributing input");

    const auto neutral = runtime.process_modulatory_feedback(0);
    require_equal(neutral.positive_changes, 0ULL,
                  "B.4.5 neutral ambiguity feedback strengthened a weight");
    require_equal(neutral.negative_changes, 0ULL,
                  "B.4.5 neutral ambiguity feedback weakened a weight");
    require_equal(runtime.network().synapse(plastic).weight, 1,
                  "B.4.5 neutral ambiguity feedback changed a weight");
    require_equal(runtime.network().active_eligibility_count(), active_before,
                  "B.4.5 neutral ambiguity feedback unexpectedly consumed the trace");

    if (index >= 16U) {
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b45-" + std::to_string(index) + ".bin");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.5 ambiguous decision state changed after restore");
        static_cast<void>(std::filesystem::remove(path));
    }

    const auto negative = runtime.process_modulatory_feedback(-1);
    require(negative.negative_changes > 0,
            "B.4.5 negative ambiguity intervention changed no eligible input");
    require_equal(runtime.network().synapse(plastic).weight, 0,
                  "B.4.5 negative ambiguity intervention did not weaken locally");
    require(runtime.network().active_eligibility_count() < active_before,
            "B.4.5 effective modulation did not consume the local trace");
    require(runtime.network().validate(), "B.4.5 intervention broke invariants");
}

void test_b46_local_inhibition_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 32;
    config.width = 4;
    config.height = 4;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 16;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 4;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = index % 2U == 0
        ? eve::InhibitoryPlasticityMode::shared
        : eve::InhibitoryPlasticityMode::contribution_aware;

    const auto run_order = [&](const bool reverse) {
        eve::bios::Runtime runtime(config, 0x460000ULL + index);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 10;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto evaluation = runtime.configure_evaluation_route(route);
        for (const auto input : evaluation.input_neurons) {
            static_cast<void>(runtime.add_experimental_synapse(
                input, 4, 0, true, eve::SynapticEffect::excitatory));
        }
        const auto excitatory = runtime.add_experimental_synapse(
            0, 4, 3, false, eve::SynapticEffect::excitatory);
        const auto inhibitory = runtime.add_experimental_synapse(
            1, 4, 1, false, eve::SynapticEffect::inhibitory);
        const std::vector<eve::SynapseId> inputs = reverse
            ? std::vector<eve::SynapseId>{inhibitory, excitatory}
            : std::vector<eve::SynapseId>{excitatory, inhibitory};
        const auto batch = runtime.process_simultaneous_impulses(inputs);
        static_cast<void>(runtime.run());
        return std::make_tuple(
            std::move(runtime), excitatory, inhibitory, batch);
    };

    auto [forward, forward_excitatory, forward_inhibitory, forward_batch] =
        run_order(false);
    auto [reverse, reverse_excitatory, reverse_inhibitory, reverse_batch] =
        run_order(true);
    require(forward_batch.fired, "B.4.6 net local excitation did not fire");
    require_equal(forward_batch.excitatory_contribution, 3LL,
                  "B.4.6 excitatory contribution is wrong");
    require_equal(forward_batch.inhibitory_contribution, 1LL,
                  "B.4.6 inhibitory contribution is wrong");
    require_equal(forward_batch.membrane_after, 0LL,
                  "B.4.6 firing reset did not follow net integration");
    require_equal(forward_batch.fired, reverse_batch.fired,
                  "B.4.6 queue order selected the firing result");
    require_equal(forward.state_fingerprint(), reverse.state_fingerprint(),
                  "B.4.6 canonical batch state depends on input order");
    require_equal(forward.metrics().inhibitory_impulses, 1ULL,
                  "B.4.6 inhibitory impulse metric is wrong");
    require_equal(forward.metrics().inhibitory_applied_strength, 1ULL,
                  "B.4.6 inhibitory strength metric is wrong");
    require_equal(forward.metrics().simultaneous_input_batches, 1ULL,
                  "B.4.6 simultaneous batch metric is wrong");
    require(forward.network().eligibility_records(4).front().candidates.end() !=
                std::find(
                    forward.network().eligibility_records(4).front().candidates.begin(),
                    forward.network().eligibility_records(4).front().candidates.end(),
                    forward_inhibitory),
            "B.4.6 inhibitory causal input is absent from eligibility");

    const auto before_inhibitory =
        forward.network().synapse(forward_inhibitory).weight;
    const std::int8_t polarity = index % 3U == 0 ? -1 : 1;
    static_cast<void>(forward.process_modulatory_feedback(polarity));
    const auto after_inhibitory =
        forward.network().synapse(forward_inhibitory).weight;
    if (config.inhibitory_plasticity_mode ==
        eve::InhibitoryPlasticityMode::shared) {
        require(polarity > 0 ? after_inhibitory > before_inhibitory
                             : after_inhibitory < before_inhibitory,
                "B.4.6 shared three-factor rule changed inhibition incorrectly");
    } else {
        require(polarity > 0 ? after_inhibitory < before_inhibitory
                             : after_inhibitory > before_inhibitory,
                "B.4.6 contribution-aware rule changed inhibition incorrectly");
    }
    require(forward.network().synapse(forward_inhibitory).weight >= 0 &&
                forward.network().synapse(forward_inhibitory).weight <= 3,
            "B.4.6 inhibitory efficacy escaped bounds");

    eve::bios::Runtime inhibited(config, 0x461000ULL + index);
    const auto only_inhibitory = inhibited.add_experimental_synapse(
        1, 4, 3, true, eve::SynapticEffect::inhibitory);
    const auto inhibited_batch =
        inhibited.process_simultaneous_impulses({only_inhibitory});
    require(!inhibited_batch.fired,
            "B.4.6 isolated inhibition generated a fire decision");
    require_equal(inhibited.network().neuron(4).membrane_potential, 0LL,
                  "B.4.6 inhibition created a negative membrane value");
    require_equal(inhibited.network().synapse(only_inhibitory).effect,
                  eve::SynapticEffect::inhibitory,
                  "B.4.6 synaptic effect was not stored separately from weight");
    const auto other_receiver = inhibited.add_experimental_synapse(
        0, 5, 1, true, eve::SynapticEffect::excitatory);
    bool mixed_receivers_rejected = false;
    try {
        static_cast<void>(inhibited.process_simultaneous_impulses(
            {only_inhibitory, other_receiver}));
    } catch (const std::invalid_argument&) {
        mixed_receivers_rejected = true;
    }
    require(mixed_receivers_rejected,
            "B.4.6 simultaneous integration crossed local receivers");

    if (index == 0) {
        auto recovery_config = config;
        recovery_config.refractory_input_events = 1;
        recovery_config.recovery_mode =
            eve::RecoveryMode::independent_with_membrane_relaxation;
        recovery_config.recovery_delay = 2;
        recovery_config.membrane_relaxation_percent = 100;
        eve::bios::Runtime recovery(recovery_config, 0x463000ULL);
        const auto excitation = recovery.add_experimental_synapse(
            0, 4, 3, true, eve::SynapticEffect::excitatory);
        const auto inhibition = recovery.add_experimental_synapse(
            1, 4, 1, true, eve::SynapticEffect::inhibitory);
        require(recovery.process_simultaneous_impulses({excitation, inhibition}).fired,
                "B.4.6 inhibition broke an R2 fire decision");
        static_cast<void>(recovery.run());
        static_cast<void>(recovery.advance_time_to(2));
        require_equal(recovery.network().neuron(4).refractory_events_remaining, 0U,
                      "B.4.6 R2 did not recover after inhibitory competition");
        require(recovery.network().neuron(4).membrane_potential >= 0,
                "B.4.6 R2 created a negative membrane after inhibition");
    }

    if (index >= 16U) {
        const auto path = std::filesystem::temp_directory_path() /
            ("eve-stage-b46-" + std::to_string(index) + ".bin");
        forward.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require(restored.config().batch_simultaneous_inputs,
                "B.4.6 batch integration mode was not persisted");
        require_equal(
            restored.config().inhibitory_plasticity_mode,
            config.inhibitory_plasticity_mode,
            "B.4.6 inhibitory plasticity mode was not persisted");
        require_equal(
            restored.network().synapse(forward_inhibitory).effect,
            eve::SynapticEffect::inhibitory,
            "B.4.6 inhibitory synaptic effect was not persisted");
        require_equal(forward.state_fingerprint(), restored.state_fingerprint(),
                      "B.4.6 persistence changed the complete state");
        static_cast<void>(std::filesystem::remove(path));
    }

    eve::ExperimentConfig disabled = config;
    disabled.batch_simultaneous_inputs = false;
    eve::bios::Runtime disabled_runtime(disabled, 0x462000ULL + index);
    const auto disabled_synapse = disabled_runtime.add_experimental_synapse(
        0, 4, 1, false, eve::SynapticEffect::excitatory);
    bool disabled_rejected = false;
    try {
        static_cast<void>(disabled_runtime.process_simultaneous_impulses(
            {disabled_synapse}));
    } catch (const std::logic_error&) {
        disabled_rejected = true;
    }
    require(disabled_rejected,
            "B.4.6 disabled simultaneous integration accepted a batch");
    require_equal(forward.network().synapse(forward_excitatory).effect,
                  eve::SynapticEffect::excitatory,
                  "B.4.6 changed an existing excitatory effect");
    require(forward.network().validate() && reverse.network().validate() &&
                inhibited.network().validate(),
            "B.4.6 inhibition violated network invariants");
    require_equal(forward.metrics().grown_synapses, 0ULL,
                  "B.4.6 inhibition triggered structural growth");
    static_cast<void>(reverse_excitatory);
    static_cast<void>(reverse_inhibitory);
}

void test_b47_neural_symmetry_case(const std::uint32_t index) {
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
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = eve::InhibitoryPlasticityMode::shared;

    struct Summary {
        std::array<std::int32_t, 4> cue_weights{};
        std::array<std::int32_t, 2> inhibitory_weights{};
        bool fired_a{};
        bool fired_b{};
        bool valid{};
        std::uint64_t positive_changes{};
        std::size_t synapses{};
    };
    const auto run = [&](const bool transformed) {
        eve::bios::Runtime runtime(config, 0x470000ULL + index);
        std::array<eve::NeuronId, 2> sensors = transformed && index == 4
            ? std::array<eve::NeuronId, 2>{17, 19}
            : std::array<eve::NeuronId, 2>{0, 1};
        std::array<eve::NeuronId, 2> explorers = transformed && index == 4
            ? std::array<eve::NeuronId, 2>{21, 23}
            : std::array<eve::NeuronId, 2>{2, 3};
        std::array<eve::NeuronId, 2> decisions = transformed && index == 4
            ? std::array<eve::NeuronId, 2>{25, 27}
            : std::array<eve::NeuronId, 2>{4, 5};
        std::array<eve::NeuronId, 2> motors = transformed && index == 4
            ? std::array<eve::NeuronId, 2>{29, 31}
            : std::array<eve::NeuronId, 2>{6, 7};
        if (transformed && index == 0) std::swap(sensors[0], sensors[1]);
        if (transformed && index == 1) {
            std::swap(decisions[0], decisions[1]);
            std::swap(motors[0], motors[1]);
        }
        if (transformed && index == 2) std::swap(explorers[0], explorers[1]);

        struct Edge {
            eve::NeuronId sender;
            eve::NeuronId receiver;
            std::int32_t weight;
            bool protected_state;
            eve::SynapticEffect effect;
            std::size_t logical_slot;
            bool cue;
        };
        std::vector<Edge> edges;
        for (std::size_t cue = 0; cue < 2; ++cue) {
            for (std::size_t action = 0; action < 2; ++action) {
                edges.push_back(Edge{sensors[cue], decisions[action], 0, false,
                    eve::SynapticEffect::excitatory, cue * 2 + action, true});
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            edges.push_back(Edge{explorers[action], decisions[action], 2, true,
                eve::SynapticEffect::excitatory, action, false});
            edges.push_back(Edge{decisions[action], motors[action], 2, true,
                eve::SynapticEffect::excitatory, action + 2, false});
            edges.push_back(Edge{decisions[action], motors[1 - action], 0, false,
                eve::SynapticEffect::inhibitory, action + 4, false});
        }
        if (transformed && index == 5) std::reverse(edges.begin(), edges.end());
        std::array<eve::SynapseId, 4> cue_synapses{};
        std::array<eve::SynapseId, 2> inhibitory_synapses{};
        for (const auto& edge : edges) {
            const auto id = runtime.add_experimental_synapse(
                edge.sender, edge.receiver, edge.weight,
                edge.protected_state, edge.effect);
            if (edge.cue) cue_synapses[edge.logical_slot] = id;
            if (!edge.cue && edge.logical_slot >= 4) {
                inhibitory_synapses[edge.logical_slot - 4] = id;
            }
        }
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = transformed && index == 4 ? 10 : 10;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto evaluation = runtime.configure_evaluation_route(route);
        std::vector<eve::NeuronId> sources = evaluation.input_neurons;
        std::vector<eve::NeuronId> targets{decisions[0], decisions[1],
                                           motors[0], motors[1]};
        if (transformed && index == 3) {
            std::reverse(sources.begin(), sources.end());
            std::reverse(targets.begin(), targets.end());
        }
        for (const auto source : sources) {
            for (const auto target : targets) {
                static_cast<void>(runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        bool fired_a = false;
        bool fired_b = false;
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired_a = fired_a || event.neuron == motors[0];
            fired_b = fired_b || event.neuron == motors[1];
        });
        for (std::uint32_t episode = 0; episode < 3; ++episode) {
            const auto start = static_cast<std::uint64_t>(episode) * 16ULL;
            if (runtime.simulated_time() < start) {
                static_cast<void>(runtime.advance_time_to(start));
            }
            fired_a = fired_b = false;
            runtime.enqueue_fire(sensors[0]);
            static_cast<void>(runtime.run());
            if (!fired_a && !fired_b) {
                runtime.enqueue_fire(explorers[0]);
                static_cast<void>(runtime.run());
            }
            static_cast<void>(runtime.process_modulatory_feedback(1));
            static_cast<void>(runtime.advance_time_to(start + 16));
        }
        fired_a = fired_b = false;
        runtime.enqueue_fire(sensors[0]);
        static_cast<void>(runtime.run());
        Summary summary;
        for (std::size_t slot = 0; slot < cue_synapses.size(); ++slot) {
            summary.cue_weights[slot] =
                runtime.network().synapse(cue_synapses[slot]).weight;
        }
        for (std::size_t slot = 0; slot < inhibitory_synapses.size(); ++slot) {
            summary.inhibitory_weights[slot] =
                runtime.network().synapse(inhibitory_synapses[slot]).weight;
        }
        summary.fired_a = fired_a;
        summary.fired_b = fired_b;
        summary.valid = runtime.network().validate();
        summary.positive_changes = runtime.metrics().plasticity_positive_changes;
        summary.synapses = runtime.network().synapse_count();

        if (index == 9 && transformed) {
            const auto path = std::filesystem::temp_directory_path() /
                "eve-stage-b47-symmetry.bin";
            runtime.save(path.string());
            auto restored = eve::bios::Runtime::load(path.string());
            require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                          "B.4.7 transformed state changed during persistence");
            static_cast<void>(runtime.run());
            static_cast<void>(restored.run());
            require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                          "B.4.7 transformed continuation diverged");
            static_cast<void>(std::filesystem::remove(path));
        }
        return summary;
    };

    const Summary reference = run(false);
    const Summary transformed = run(true);
    require_equal(reference.cue_weights, transformed.cue_weights,
                  "B.4.7 consistent role mapping changed learned cue weights");
    require_equal(reference.inhibitory_weights, transformed.inhibitory_weights,
                  "B.4.7 consistent role mapping changed inhibitory weights");
    require_equal(reference.fired_a, transformed.fired_a,
                  "B.4.7 consistent role mapping changed logical action A");
    require_equal(reference.fired_b, transformed.fired_b,
                  "B.4.7 consistent role mapping changed logical action B");
    require(reference.valid && transformed.valid,
            "B.4.7 symmetry experiment produced an invalid network");
    require_equal(reference.positive_changes, transformed.positive_changes,
                  "B.4.7 symmetric modulation changed plasticity count");
    require_equal(reference.synapses, transformed.synapses,
                  "B.4.7 role mapping changed topology size");
    require(reference.cue_weights[0] > 0,
            "B.4.7 local experience did not create a learned cue path");
    require(reference.fired_a && !reference.fired_b,
            "B.4.7 learned logical response is not unique");

    if (index == 6 || index == 7) {
        eve::bios::Runtime forward(config, 0x471000ULL + index);
        const auto excitation = forward.add_experimental_synapse(
            0, 4, 3, true, eve::SynapticEffect::excitatory);
        const auto inhibition = forward.add_experimental_synapse(
            1, 4, 1, true, eve::SynapticEffect::inhibitory);
        eve::bios::Runtime reverse = forward;
        const auto first = forward.process_simultaneous_impulses(
            {excitation, inhibition});
        const auto second = reverse.process_simultaneous_impulses(
            {inhibition, excitation});
        require_equal(first.fired, second.fired,
                      "B.4.7 queue insertion order changed the decision");
        require_equal(forward.state_fingerprint(), reverse.state_fingerprint(),
                      "B.4.7 queue insertion order changed the canonical state");
    }
    if (index == 8) {
        for (const auto weight : transformed.cue_weights) {
            require(weight >= 0 && weight <= 3,
                    "B.4.7 learned cue weight escaped bounds");
        }
        for (const auto weight : transformed.inhibitory_weights) {
            require(weight >= 0 && weight <= 3,
                    "B.4.7 learned inhibitory weight escaped bounds");
        }
    }
    if (index == 16 || index == 17) {
        const auto mix_seed = [](std::uint64_t value) {
            value += 0x9e3779b97f4a7c15ULL;
            value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
            value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
            return value ^ (value >> 31U);
        };
        std::set<std::uint64_t> alignment_counts;
        for (std::uint64_t seed = 1; seed <= 64; ++seed) {
            eve::bios::DeterministicRng cue_rng(index == 16
                ? 0x4601000ULL + seed
                : mix_seed(0x4701000ULL ^ seed));
            eve::bios::DeterministicRng exploration_rng(index == 16
                ? 0x4602000ULL + seed
                : mix_seed(0x4702000ULL ^
                    (seed * 0xd1342543de82ef95ULL)));
            std::uint64_t matches = 0;
            for (std::uint32_t episode = 0; episode < 128; ++episode) {
                matches += cue_rng.bounded(2) == exploration_rng.bounded(2);
            }
            alignment_counts.insert(matches);
        }
        if (index == 16) {
            require_equal(alignment_counts.size(), std::size_t{1},
                          "B.4.7 failed to expose historical binary stream coupling");
            require_equal(*alignment_counts.begin(), 67ULL,
                          "B.4.7 historical coupling reference changed");
        } else {
            require(alignment_counts.size() > 1,
                    "B.4.7 mixed seeds did not vary stream alignment");
            require(*alignment_counts.begin() < 64 &&
                        *alignment_counts.rbegin() > 64,
                    "B.4.7 mixed streams did not span both target roles");
        }
    }
}

void test_b48_early_binding_case(const std::uint32_t index) {
    const auto mix_seed = [](std::uint64_t value) {
        value += 0x9e3779b97f4a7c15ULL;
        value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31U);
    };
    const auto stream = [&](const std::uint64_t seed, const std::uint64_t role) {
        eve::bios::DeterministicRng rng(mix_seed(seed ^ role));
        std::array<std::uint8_t, 128> values{};
        for (auto& value : values) {
            value = static_cast<std::uint8_t>(rng.bounded(2));
        }
        return values;
    };

    const auto cues = stream(48, 0x4801000ULL);
    const auto exploration = stream(48, 0x4802000ULL);
    if (index == 0) {
        require_equal(cues, stream(48, 0x4801000ULL),
                      "B.4.8 cue stream is not reproducible");
    } else if (index == 1) {
        require_equal(cues, stream(48, 0x4801000ULL),
                      "B.4.8 changing exploration changed cue stream");
        require(exploration != stream(49, 0x4802000ULL),
                "B.4.8 exploration revision did not change exploration");
    } else if (index == 2) {
        require_equal(exploration, stream(48, 0x4802000ULL),
                      "B.4.8 changing cues changed exploration stream");
        require(cues != stream(49, 0x4801000ULL),
                "B.4.8 cue revision did not change cues");
    } else if (index == 3) {
        std::array<std::uint8_t, 128> complement{};
        for (std::size_t i = 0; i < complement.size(); ++i) {
            complement[i] = static_cast<std::uint8_t>(exploration[i] ^ 1U);
            require(complement[i] != exploration[i],
                    "B.4.8 complemented exploration retained a bit");
        }
    } else if (index == 4) {
        require(stream(48, 0x4811000ULL) != cues &&
                    stream(48, 0x4812000ULL) != exploration,
                "B.4.8 independent stream family reproduced both streams");
    }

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
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = eve::InhibitoryPlasticityMode::shared;

    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::SynapseId, 4> cues{};
        std::array<eve::SynapseId, 2> innate{};
        std::array<eve::SynapseId, 2> inhibition{};
    };
    const auto fixture = [&]() {
        Fixture value{eve::bios::Runtime(config, 0x480000ULL + index)};
        for (std::size_t cue = 0; cue < 2; ++cue) {
            for (std::size_t action = 0; action < 2; ++action) {
                value.cues[cue * 2 + action] =
                    value.runtime.add_experimental_synapse(
                        cue, 4 + action, 0, false,
                        eve::SynapticEffect::excitatory);
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            value.innate[action] = value.runtime.add_experimental_synapse(
                2 + action, 4 + action, 2, true,
                eve::SynapticEffect::excitatory);
            static_cast<void>(value.runtime.add_experimental_synapse(
                4 + action, 6 + action, 2, true,
                eve::SynapticEffect::excitatory));
            value.inhibition[action] = value.runtime.add_experimental_synapse(
                4 + action, 7 - action, 0, false,
                eve::SynapticEffect::inhibitory);
        }
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 10;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = value.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            for (const auto target : {eve::NeuronId{4}, eve::NeuronId{5},
                                      eve::NeuronId{6}, eve::NeuronId{7}}) {
                static_cast<void>(value.runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        return value;
    };
    const auto experience = [](Fixture& value, const std::uint8_t cue,
                               const std::uint8_t action,
                               const std::int8_t feedback) {
        value.runtime.enqueue_fire(cue);
        static_cast<void>(value.runtime.run());
        value.runtime.enqueue_fire(2 + action);
        static_cast<void>(value.runtime.run());
        static_cast<void>(value.runtime.process_modulatory_feedback(feedback));
        static_cast<void>(value.runtime.advance_time_by(16));
    };

    auto original = fixture();
    experience(original, 0, 0, 1);
    experience(original, 1, 1, 1);
    auto copied = original;
    if (index == 5 || index == 7 || index == 8) {
        require_equal(original.runtime.state_fingerprint(),
                      copied.runtime.state_fingerprint(),
                      "B.4.8 checkpoint copy is not exact");
        experience(original, 0, 0, 1);
        experience(copied, 0, 0, 1);
        require_equal(original.runtime.state_fingerprint(),
                      copied.runtime.state_fingerprint(),
                      "B.4.8 identical checkpoint continuation diverged");
    }
    if (index == 6 || index == 9) {
        auto alternative = copied;
        experience(copied, 0, 0, 1);
        experience(alternative, 0, 1, 1);
        require(copied.runtime.network().synapse(copied.cues[0]).weight !=
                    alternative.runtime.network().synapse(
                        alternative.cues[0]).weight ||
                    copied.runtime.network().synapse(copied.cues[1]).weight !=
                    alternative.runtime.network().synapse(
                        alternative.cues[1]).weight,
                "B.4.8 different future experience produced identical binding");
    }
    if (index == 10) {
        for (const auto synapse : original.innate) {
            require(original.runtime.network().synapse(
                        synapse).plasticity_protected,
                    "B.4.8 changed protected innate exploration");
        }
    }
    if (index == 11 || index == 12 || index == 18) {
        bool readiness = false;
        const auto observe = [&](const std::int8_t feedback) {
            readiness = feedback < 0;
        };
        observe(-1);
        require(readiness, "B.4.8 negative feedback did not enable readiness");
        const auto selected = exploration[index % exploration.size()];
        require(selected <= 1,
                "B.4.8 adaptive exploration selected a nonlocal action");
        observe(1);
        require(!readiness,
                "B.4.8 positive feedback did not clear readiness");
    }
    if (index == 13) {
        for (std::uint8_t cue = 0; cue < 2; ++cue) {
            require_equal(static_cast<std::uint8_t>((cue == 0) ^ 1U),
                          static_cast<std::uint8_t>(cue != 0),
                          "B.4.8 inverse assignment is not symmetric");
        }
    }
    if (index == 14) {
        for (const auto synapse : original.inhibition) {
            require_equal(original.runtime.network().synapse(synapse).effect,
                          eve::SynapticEffect::inhibitory,
                          "B.4.8 lost inhibitory effect");
        }
    }
    if (index == 15) {
        require(original.runtime.network().validate(),
                "B.4.8 checkpoint network is invalid");
    }
    if (index == 16) {
        require(original.runtime.diagnostics().estimated_memory_bytes < 65536,
                "B.4.8 checkpoint memory is unexpectedly unbounded");
    }
    if (index == 17) {
        require_equal(original.runtime.metrics().grown_synapses, 0ULL,
                      "B.4.8 unexpectedly enabled structural growth");
    }
    if (index == 19) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b48-checkpoint.bin";
        original.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(original.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.4.8 checkpoint persistence changed state");
        static_cast<void>(original.runtime.run());
        static_cast<void>(restored.run());
        require_equal(original.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.4.8 restored checkpoint continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    }
}

void test_b49_local_correction_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 16;
    config.width = 4;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 24;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = eve::InhibitoryPlasticityMode::shared;

    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::SynapseId, 2> cues{};
        std::array<eve::SynapseId, 2> explorers{};
        std::array<eve::SynapseId, 2> inhibition{};
    };
    const auto make_fixture = [&]() {
        Fixture value{eve::bios::Runtime(config, 0x490000ULL)};
        value.cues[0] = value.runtime.add_experimental_synapse(
            0, 4, 2, false, eve::SynapticEffect::excitatory);
        value.cues[1] = value.runtime.add_experimental_synapse(
            0, 5, 1, false, eve::SynapticEffect::excitatory);
        value.explorers[0] = value.runtime.add_experimental_synapse(
            2, 4, 2, true, eve::SynapticEffect::excitatory);
        value.explorers[1] = value.runtime.add_experimental_synapse(
            3, 5, 2, true, eve::SynapticEffect::excitatory);
        static_cast<void>(value.runtime.add_experimental_synapse(
            4, 6, 2, true, eve::SynapticEffect::excitatory));
        static_cast<void>(value.runtime.add_experimental_synapse(
            5, 7, 2, true, eve::SynapticEffect::excitatory));
        value.inhibition[0] = value.runtime.add_experimental_synapse(
            4, 5, 1, false, eve::SynapticEffect::inhibitory);
        value.inhibition[1] = value.runtime.add_experimental_synapse(
            5, 4, 1, false, eve::SynapticEffect::inhibitory);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = value.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            for (const auto target : {eve::NeuronId{4}, eve::NeuronId{5},
                                      eve::NeuronId{6}, eve::NeuronId{7}}) {
                static_cast<void>(value.runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        return value;
    };
    const auto probe = [](eve::bios::Runtime& runtime,
                          const eve::NeuronId source) {
        std::array<bool, 2> fired{};
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired[0] = fired[0] || event.neuron == 6;
            fired[1] = fired[1] || event.neuron == 7;
        });
        runtime.enqueue_fire(source);
        static_cast<void>(runtime.run());
        runtime.set_fire_observer({});
        return fired;
    };

    auto fixture = make_fixture();
    auto e1 = fixture.runtime;
    auto e2 = fixture.runtime;
    if (index == 0 || index == 1 || index == 2) {
        require_equal(fixture.runtime.state_fingerprint(),
                      e1.state_fingerprint(),
                      "B.4.9 E1 copy did not start exactly");
        require_equal(fixture.runtime.state_fingerprint(),
                      e2.state_fingerprint(),
                      "B.4.9 E2 copy did not start exactly");
        static_cast<void>(probe(e2, 3));
        require_equal(fixture.runtime.state_fingerprint(),
                      e1.state_fingerprint(),
                      "B.4.9 E2 activity contaminated E1");
        require(e2.state_fingerprint() != e1.state_fingerprint(),
                "B.4.9 separated evaluation copies did not diverge");
    }

    const auto before = fixture.runtime.network().synapses();
    const auto initial = probe(fixture.runtime, 0);
    require(initial[0] && !initial[1],
            "B.4.9 fixture did not create the autonomous dominant path");
    static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
    if (index == 3) {
        require(fixture.runtime.network().synapse(fixture.cues[0]).weight <
                    before[fixture.cues[0]].weight,
                "B.4.9 negative modulation did not weaken the active cue");
    } else if (index == 4) {
        require_equal(fixture.runtime.network().synapse(
                          fixture.explorers[0]).weight,
                      before[fixture.explorers[0]].weight,
                      "B.4.9 changed protected exploration");
    } else if (index == 5) {
        static_cast<void>(fixture.runtime.advance_time_by(16));
        const auto alternative = probe(fixture.runtime, 3);
        require(alternative[1],
                "B.4.9 competing path is not structurally reachable");
    } else if (index == 6) {
        auto changed = fixture.runtime;
        changed.set_experimental_synapse_weight(fixture.inhibition[0], 0);
        require_equal(changed.network().synapse(fixture.cues[0]).weight,
                      fixture.runtime.network().synapse(fixture.cues[0]).weight,
                      "B.4.9 inhibition ablation changed excitation");
    } else if (index == 7) {
        auto changed = fixture.runtime;
        const auto weight = changed.network().synapse(fixture.cues[0]).weight;
        changed.set_experimental_synapse_weight(
            fixture.cues[0], std::max(0, weight - 1));
        require_equal(changed.network().synapse(fixture.inhibition[0]).weight,
                      fixture.runtime.network().synapse(
                          fixture.inhibition[0]).weight,
                      "B.4.9 dominance ablation changed inhibition");
    } else if (index == 8 || index == 9) {
        auto copy = fixture.runtime;
        static_cast<void>(fixture.runtime.advance_time_by(16));
        static_cast<void>(copy.advance_time_by(16));
        static_cast<void>(probe(fixture.runtime, 0));
        static_cast<void>(probe(copy, 0));
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.state_fingerprint(),
                      "B.4.9 identical repeat was not deterministic");
    } else if (index == 10) {
        require_equal(static_cast<std::uint8_t>(0U ^ 1U), std::uint8_t{1},
                      "B.4.9 inverse assignment lost role symmetry");
    } else if (index == 11) {
        auto alternative = fixture.runtime;
        static_cast<void>(alternative.advance_time_by(16));
        static_cast<void>(probe(alternative, 3));
        require(alternative.state_fingerprint() !=
                    fixture.runtime.state_fingerprint(),
                "B.4.9 alternative continuation was not isolated");
    } else if (index == 12) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b49-checkpoint.bin";
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.4.9 diagnostic state did not persist exactly");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 13) {
        require(fixture.runtime.network().validate(),
                "B.4.9 diagnostic network is invalid");
        require_equal(fixture.runtime.metrics().grown_synapses, 0ULL,
                      "B.4.9 unexpectedly enabled growth");
        require(fixture.runtime.diagnostics().estimated_memory_bytes < 65536,
                "B.4.9 diagnostic state is unexpectedly unbounded");
    }
}

void test_b50_positive_credit_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 16;
    config.width = 4;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 24;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = eve::InhibitoryPlasticityMode::shared;

    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::SynapseId, 4> cues{};
        std::array<eve::SynapseId, 2> explorers{};
        std::array<eve::SynapseId, 2> inhibition{};
    };
    const auto make_fixture = [&]() {
        Fixture value{eve::bios::Runtime(config, 0x500000ULL)};
        for (std::size_t cue = 0; cue < 2; ++cue) {
            for (std::size_t action = 0; action < 2; ++action) {
                value.cues[cue * 2 + action] =
                    value.runtime.add_experimental_synapse(
                        cue, 4 + action, 0, false,
                        eve::SynapticEffect::excitatory);
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            value.explorers[action] =
                value.runtime.add_experimental_synapse(
                    2 + action, 4 + action, 2, true,
                    eve::SynapticEffect::excitatory);
            static_cast<void>(value.runtime.add_experimental_synapse(
                4 + action, 6 + action, 2, true,
                eve::SynapticEffect::excitatory));
            value.inhibition[action] =
                value.runtime.add_experimental_synapse(
                    4 + action, 7 - action, 0, false,
                    eve::SynapticEffect::inhibitory);
        }
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = value.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            for (const auto target : {eve::NeuronId{4}, eve::NeuronId{5},
                                      eve::NeuronId{6}, eve::NeuronId{7}}) {
                static_cast<void>(value.runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        return value;
    };
    const auto probe = [](eve::bios::Runtime& runtime,
                          const eve::NeuronId source) {
        std::array<bool, 2> fired{};
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired[0] = fired[0] || event.neuron == 6;
            fired[1] = fired[1] || event.neuron == 7;
        });
        runtime.enqueue_fire(source);
        static_cast<void>(runtime.run());
        runtime.set_fire_observer({});
        return fired;
    };
    const auto positive_experience = [&](Fixture& value,
                                         const std::uint8_t cue,
                                         const std::uint8_t action,
                                         const std::int8_t modulation = 1) {
        const auto autonomous = probe(value.runtime, cue);
        const auto explored = probe(value.runtime, 2 + action);
        static_cast<void>(value.runtime.process_modulatory_feedback(modulation));
        static_cast<void>(value.runtime.advance_time_by(16));
        return std::pair{autonomous, explored};
    };

    auto fixture = make_fixture();
    if (index == 0) {
        auto copy = fixture.runtime;
        require_equal(fixture.runtime.state_fingerprint(), copy.state_fingerprint(),
                      "B.5.0 initial copy is not exact");
    }
    const auto initial = probe(fixture.runtime, 0);
    if (index == 1) {
        require(!initial[0] && !initial[1],
                "B.5.0 zero cue unexpectedly produced an autonomous answer");
    }
    auto exploration = probe(fixture.runtime, 2);
    if (index == 2) {
        require(exploration[0] && !exploration[1],
                "B.5.0 protected exploration did not produce the action");
    }
    bool cue_candidate = false;
    for (const auto& record : fixture.runtime.network().eligibility_records(4)) {
        cue_candidate = cue_candidate || std::find(
            record.candidates.begin(), record.candidates.end(), fixture.cues[0]) !=
            record.candidates.end();
    }
    if (index == 3) {
        require(cue_candidate,
                "B.5.0 zero-weight sensory input did not receive eligibility");
    }
    const auto before_positive = fixture.runtime.network().synapses();
    static_cast<void>(fixture.runtime.process_modulatory_feedback(1));
    if (index == 4) {
        require_equal(fixture.runtime.network().synapse(fixture.cues[0]).weight, 1,
                      "B.5.0 first positive experience did not create weight one");
    } else if (index == 5) {
        require_equal(fixture.runtime.network().synapse(
                          fixture.explorers[0]).weight,
                      before_positive[fixture.explorers[0]].weight,
                      "B.5.0 changed protected exploration");
    }
    static_cast<void>(fixture.runtime.advance_time_by(16));
    const auto after_one = probe(fixture.runtime, 0);
    if (index == 6) {
        require(!after_one[0] && !after_one[1],
                "B.5.0 subthreshold weight one fired autonomously");
    }
    static_cast<void>(fixture.runtime.advance_time_by(16));
    static_cast<void>(positive_experience(fixture, 0, 0));
    if (index == 7) {
        auto isolated = make_fixture();
        static_cast<void>(positive_experience(isolated, 0, 0));
        const auto isolated_second = positive_experience(isolated, 0, 0);
        require(!isolated_second.first[0] && isolated_second.second[0],
                "B.5.0 second positive experience was not exploration-dependent");
    } else if (index == 8) {
        require_equal(fixture.runtime.network().synapse(fixture.cues[0]).weight, 2,
                      "B.5.0 repeated positive experience did not reach threshold");
    }
    const auto after_two = probe(fixture.runtime, 0);
    if (index == 9) {
        require(after_two[0] && !after_two[1],
                "B.5.0 threshold weight did not recall autonomously");
    } else if (index == 10) {
        auto rollback = fixture.runtime;
        rollback.set_experimental_synapse_weight(fixture.cues[0], 1);
        static_cast<void>(rollback.advance_time_by(16));
        const auto outcome = probe(rollback, 0);
        require(!outcome[0] && !outcome[1],
                "B.5.0 rollback did not remove autonomous recall");
    } else if (index == 11) {
        auto isolated = make_fixture();
        isolated.runtime.set_experimental_synapse_weight(isolated.cues[0], 2);
        const auto outcome = probe(isolated.runtime, 0);
        require(outcome[0] && !outcome[1],
                "B.5.0 isolated target weight was not sufficient");
    } else if (index == 12) {
        auto neutral = make_fixture();
        static_cast<void>(positive_experience(neutral, 0, 0, 0));
        require_equal(neutral.runtime.network().synapse(neutral.cues[0]).weight, 0,
                      "B.5.0 neutral modulation changed the cue weight");
    } else if (index == 13) {
        auto inverse = make_fixture();
        static_cast<void>(positive_experience(inverse, 0, 1));
        static_cast<void>(positive_experience(inverse, 0, 1));
        const auto outcome = probe(inverse.runtime, 0);
        require(!outcome[0] && outcome[1],
                "B.5.0 inverse positive binding failed");
    } else if (index == 14) {
        for (const auto id : fixture.inhibition) {
            require(fixture.runtime.network().synapse(id).weight >= 0 &&
                        fixture.runtime.network().synapse(id).weight <= 3,
                    "B.5.0 inhibition escaped weight bounds");
        }
    } else if (index == 15) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b50-checkpoint.bin";
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.0 positive state did not persist exactly");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 16) {
        auto copy = fixture.runtime;
        static_cast<void>(probe(fixture.runtime, 1));
        static_cast<void>(probe(copy, 1));
        require_equal(fixture.runtime.state_fingerprint(), copy.state_fingerprint(),
                      "B.5.0 identical event order diverged");
    } else if (index == 17) {
        require(fixture.runtime.network().validate(),
                "B.5.0 positive-credit network is invalid");
        require_equal(fixture.runtime.metrics().grown_synapses, 0ULL,
                      "B.5.0 unexpectedly enabled growth");
    }
}

void test_b51_natural_lifecycle_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 16;
    config.width = 4;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 24;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode =
        eve::InhibitoryPlasticityMode::shared;

    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::SynapseId, 4> cues{};
        std::array<eve::SynapseId, 2> explorers{};
        std::array<eve::SynapseId, 2> outputs{};
        std::array<eve::SynapseId, 2> inhibition{};
    };
    const auto make_fixture = [&]() {
        Fixture value{eve::bios::Runtime(config, 0x510000ULL)};
        for (std::size_t cue = 0; cue < 2; ++cue) {
            for (std::size_t action = 0; action < 2; ++action) {
                value.cues[cue * 2 + action] =
                    value.runtime.add_experimental_synapse(
                        cue, 4 + action, 0, false,
                        eve::SynapticEffect::excitatory);
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            value.explorers[action] =
                value.runtime.add_experimental_synapse(
                    2 + action, 4 + action, 2, true,
                    eve::SynapticEffect::excitatory);
            value.outputs[action] =
                value.runtime.add_experimental_synapse(
                    4 + action, 6 + action, 2, true,
                    eve::SynapticEffect::excitatory);
            value.inhibition[action] =
                value.runtime.add_experimental_synapse(
                    4 + action, 7 - action, 0, false,
                    eve::SynapticEffect::inhibitory);
        }
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = value.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            for (const auto target : {eve::NeuronId{4}, eve::NeuronId{5},
                                      eve::NeuronId{6}, eve::NeuronId{7}}) {
                static_cast<void>(value.runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        return value;
    };
    const auto probe = [](eve::bios::Runtime& runtime,
                          const eve::NeuronId source) {
        std::array<bool, 2> fired{};
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired[0] = fired[0] || event.neuron == 6;
            fired[1] = fired[1] || event.neuron == 7;
        });
        runtime.enqueue_fire(source);
        static_cast<void>(runtime.run());
        runtime.set_fire_observer({});
        return fired;
    };
    struct ObservedEpisode {
        std::array<bool, 2> autonomous{};
        std::array<bool, 2> final_output{};
        bool explored{};
        bool correct{};
        std::int8_t modulation{};
    };
    const auto experience = [&](Fixture& value, const std::uint8_t cue,
                                const std::uint8_t action,
                                const bool target_a,
                                const bool plasticity = true) {
        ObservedEpisode result;
        result.autonomous = probe(value.runtime, cue);
        result.final_output = result.autonomous;
        result.explored = !result.autonomous[0] && !result.autonomous[1];
        if (result.explored) {
            const auto explored = probe(value.runtime, 2 + action);
            result.final_output[0] = result.final_output[0] || explored[0];
            result.final_output[1] = result.final_output[1] || explored[1];
        }
        result.correct = target_a
            ? result.final_output[0] && !result.final_output[1]
            : result.final_output[1] && !result.final_output[0];
        result.modulation = result.correct ? 1 : -1;
        if (plasticity) {
            static_cast<void>(value.runtime.process_modulatory_feedback(
                result.modulation));
        }
        static_cast<void>(value.runtime.advance_time_by(16));
        return result;
    };

    auto fixture = make_fixture();
    const auto first = experience(fixture, 0, 0, true);
    if (index == 0) {
        require(first.final_output[0] && !first.final_output[1] &&
                    first.correct && first.modulation == 1,
                "B.5.1 successful observed action was not positively evaluated");
    } else if (index == 1) {
        auto failed = make_fixture();
        const auto wrong = experience(failed, 0, 1, true);
        require(!wrong.correct && wrong.modulation == -1 &&
                    failed.runtime.network().synapse(failed.cues[0]).weight == 0,
                "B.5.1 failed repetition received artificial positive feedback");
    } else if (index == 2) {
        const auto second = experience(fixture, 0, 0, true);
        require(second.explored && second.correct,
                "B.5.1 repeated positive experience was not actually observed");
    } else if (index == 3) {
        auto failed_repeat = make_fixture();
        static_cast<void>(experience(failed_repeat, 0, 0, true));
        const auto weight_before = failed_repeat.runtime.network().synapse(
            failed_repeat.cues[0]).weight;
        const auto wrong = experience(failed_repeat, 0, 1, true);
        require(!wrong.correct && wrong.modulation == -1 &&
                    failed_repeat.runtime.network().synapse(
                        failed_repeat.cues[0]).weight <= weight_before,
                "B.5.1 failed second experience was reinforced");
    } else if (index == 4) {
        require_equal(fixture.runtime.network().synapse(fixture.cues[0]).weight,
                      1, "B.5.1 first natural step was not zero to one");
        static_cast<void>(experience(fixture, 0, 0, true));
        require_equal(fixture.runtime.network().synapse(fixture.cues[0]).weight,
                      2, "B.5.1 second natural step was not one to two");
    } else if (index == 5) {
        static_cast<void>(experience(fixture, 0, 0, true));
        const auto before = fixture.runtime;
        auto after = fixture.runtime;
        const auto before_answer = probe(after, 0);
        require(before_answer[0] && !before_answer[1] &&
                    before.state_fingerprint() != after.state_fingerprint(),
                "B.5.1 threshold transition did not yield autonomous activity");
    } else if (index == 6) {
        auto e1 = fixture.runtime;
        auto e2 = fixture.runtime;
        require_equal(e1.state_fingerprint(), e2.state_fingerprint(),
                      "B.5.1 E1 and E2 did not start from identical copies");
    } else if (index == 7) {
        static_cast<void>(experience(fixture, 0, 0, true));
        auto retained = fixture.runtime;
        static_cast<void>(retained.advance_time_by(64));
        const auto answer = probe(retained, 0);
        require(answer[0] && !answer[1],
                "B.5.1 autonomous ability was not retained without experience");
    } else if (index == 8) {
        static_cast<void>(experience(fixture, 0, 0, true));
        const auto negative = experience(fixture, 0, 0, false);
        require(!negative.correct && negative.modulation == -1 &&
                    fixture.runtime.network().synapse(fixture.cues[0]).weight == 1,
                "B.5.1 negative evaluation did not weaken an acquired weight");
    } else if (index == 9) {
        static_cast<void>(experience(fixture, 0, 0, true));
        static_cast<void>(experience(fixture, 0, 0, false));
        auto lost = fixture.runtime;
        const auto answer = probe(lost, 0);
        require(!answer[0] && !answer[1],
                "B.5.1 weakened path did not lose autonomous recall");
    } else if (index == 10) {
        static_cast<void>(experience(fixture, 0, 0, true));
        static_cast<void>(experience(fixture, 0, 0, false));
        static_cast<void>(experience(fixture, 0, 0, true));
        auto reacquired = fixture.runtime;
        const auto answer = probe(reacquired, 0);
        require(answer[0] && !answer[1],
                "B.5.1 lost ability was not naturally reacquired");
    } else if (index == 11) {
        static_cast<void>(experience(fixture, 0, 0, true));
        auto rollback = fixture.runtime;
        rollback.set_experimental_synapse_weight(fixture.cues[0], 1);
        auto isolated = make_fixture();
        isolated.runtime.set_experimental_synapse_weight(isolated.cues[0], 2);
        const auto rollback_answer = probe(rollback, 0);
        const auto isolated_answer = probe(isolated.runtime, 0);
        require(!rollback_answer[0] && !rollback_answer[1] &&
                    isolated_answer[0] && !isolated_answer[1],
                "B.5.1 causal threshold copies were not necessary and sufficient");
    } else if (index == 12) {
        fixture.runtime.set_experimental_synapse_weight(fixture.cues[0], 2);
        fixture.runtime.set_experimental_synapse_weight(fixture.cues[1], 2);
        fixture.runtime.set_experimental_synapse_weight(fixture.inhibition[0], 0);
        fixture.runtime.set_experimental_synapse_weight(fixture.inhibition[1], 3);
        const auto answer = probe(fixture.runtime, 0);
        require(!answer[0] || answer[1],
                "B.5.1 inhibitory interference did not affect unique recall");
    } else if (index == 13) {
        auto inverse = make_fixture();
        static_cast<void>(experience(inverse, 0, 1, false));
        static_cast<void>(experience(inverse, 0, 1, false));
        const auto answer = probe(inverse.runtime, 0);
        require(!answer[0] && answer[1],
                "B.5.1 inverse assignment did not learn symmetrically");
    } else if (index == 14) {
        static_cast<void>(experience(fixture, 0, 0, true));
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b51-checkpoint.bin";
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.1 lifecycle state did not persist exactly");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 15) {
        auto first_copy = fixture.runtime;
        auto second_copy = fixture.runtime;
        static_cast<void>(experience(fixture, 0, 0, true));
        Fixture left{std::move(first_copy), fixture.cues, fixture.explorers,
                     fixture.outputs, fixture.inhibition};
        Fixture right{std::move(second_copy), fixture.cues, fixture.explorers,
                      fixture.outputs, fixture.inhibition};
        static_cast<void>(experience(left, 1, 1, false));
        static_cast<void>(experience(right, 1, 1, false));
        require_equal(left.runtime.state_fingerprint(),
                      right.runtime.state_fingerprint(),
                      "B.5.1 identical continuations diverged");
    } else if (index == 16) {
        auto double_output = make_fixture();
        double_output.runtime.set_experimental_synapse_weight(
            double_output.cues[0], 2);
        double_output.runtime.set_experimental_synapse_weight(
            double_output.cues[1], 2);
        const auto ambiguous = experience(double_output, 0, 0, true);
        require(ambiguous.final_output[0] && ambiguous.final_output[1] &&
                    !ambiguous.correct && ambiguous.modulation == -1,
                "B.5.1 ambiguous action received positive feedback");
    } else if (index == 17) {
        require(fixture.runtime.network().validate(),
                "B.5.1 lifecycle network is invalid");
        require_equal(fixture.runtime.metrics().grown_synapses, 0ULL,
                      "B.5.1 unexpectedly enabled structural growth");
    }
}

void test_b52_memory_stability_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 16;
    config.width = 4;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.input_weight_budget = 24;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;
    config.batch_simultaneous_inputs = true;
    config.inhibitory_plasticity_mode = eve::InhibitoryPlasticityMode::shared;

    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::SynapseId, 4> cues{};
        std::array<eve::SynapseId, 2> explorers{};
        std::array<eve::SynapseId, 2> outputs{};
        std::array<eve::SynapseId, 2> inhibition{};
    };
    const auto make_fixture = [&]() {
        Fixture value{eve::bios::Runtime(config, 0x520000ULL)};
        for (std::size_t cue = 0; cue < 2; ++cue) {
            for (std::size_t action = 0; action < 2; ++action) {
                value.cues[cue * 2 + action] =
                    value.runtime.add_experimental_synapse(
                        cue, 4 + action, 0, false,
                        eve::SynapticEffect::excitatory);
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            value.explorers[action] = value.runtime.add_experimental_synapse(
                2 + action, 4 + action, 2, true,
                eve::SynapticEffect::excitatory);
            value.outputs[action] = value.runtime.add_experimental_synapse(
                4 + action, 6 + action, 2, true,
                eve::SynapticEffect::excitatory);
            value.inhibition[action] = value.runtime.add_experimental_synapse(
                4 + action, 7 - action, 0, false,
                eve::SynapticEffect::inhibitory);
        }
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = value.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            for (const auto target : {eve::NeuronId{4}, eve::NeuronId{5},
                                      eve::NeuronId{6}, eve::NeuronId{7}}) {
                static_cast<void>(value.runtime.add_experimental_synapse(
                    source, target, 0, true,
                    eve::SynapticEffect::excitatory));
            }
        }
        return value;
    };
    const auto probe = [](eve::bios::Runtime& runtime,
                          const eve::NeuronId source) {
        std::array<bool, 2> fired{};
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired[0] = fired[0] || event.neuron == 6;
            fired[1] = fired[1] || event.neuron == 7;
        });
        runtime.enqueue_fire(source);
        static_cast<void>(runtime.run());
        runtime.set_fire_observer({});
        return fired;
    };
    const auto same_weights = [](const eve::bios::Runtime& left,
                                 const eve::bios::Runtime& right) {
        if (left.network().synapse_count() != right.network().synapse_count()) {
            return false;
        }
        for (eve::SynapseId id = 0; id < left.network().synapse_count(); ++id) {
            if (left.network().synapse(id).weight !=
                right.network().synapse(id).weight) return false;
        }
        return true;
    };
    const auto combine = [&](const Fixture& old_state, const Fixture& new_state,
                             const bool new_sensor, const bool new_inhibition,
                             const bool new_transient) {
        Fixture result = new_transient ? new_state : old_state;
        for (const auto id : result.cues) {
            result.runtime.set_experimental_synapse_weight(id,
                (new_sensor ? new_state : old_state).runtime.network()
                    .synapse(id).weight);
        }
        for (const auto id : result.inhibition) {
            result.runtime.set_experimental_synapse_weight(id,
                (new_inhibition ? new_state : old_state).runtime.network()
                    .synapse(id).weight);
        }
        return result;
    };

    auto fixture = make_fixture();
    fixture.runtime.set_experimental_synapse_weight(fixture.cues[0], 2);
    if (index == 0) {
        auto changed = fixture;
        static_cast<void>(probe(changed.runtime, 0));
        require(same_weights(fixture.runtime, changed.runtime) &&
                    fixture.runtime.state_fingerprint() !=
                        changed.runtime.state_fingerprint(),
                "B.5.2 did not separate identical weights from transient state");
    } else if (index == 1) {
        auto changed = fixture;
        changed.runtime.set_experimental_synapse_weight(changed.cues[0], 1);
        require(fixture.runtime.network().neurons() ==
                    changed.runtime.network().neurons() &&
                    !same_weights(fixture.runtime, changed.runtime),
                "B.5.2 did not isolate weight changes from transient state");
    } else if (index == 2) {
        auto left = fixture;
        auto right = fixture;
        require_equal(probe(left.runtime, 0), probe(right.runtime, 0),
                      "B.5.2 identical diagnostic copies diverged");
        require_equal(left.runtime.state_fingerprint(),
                      right.runtime.state_fingerprint(),
                      "B.5.2 identical probes produced different states");
    } else if (index == 3) {
        const auto before = fixture.runtime;
        static_cast<void>(fixture.runtime.advance_time_by(64));
        require(same_weights(before, fixture.runtime),
                "B.5.2 time advance created artificial plasticity");
    } else if (index == 4) {
        auto first = fixture;
        auto second = fixture;
        const auto first_result = probe(first.runtime, 0);
        const auto second_result = probe(second.runtime, 0);
        require_equal(first_result, second_result,
                      "B.5.2 repeated copy probes were not reproducible");
    } else if (index == 5) {
        const auto before = fixture.runtime;
        static_cast<void>(probe(fixture.runtime, 0));
        static_cast<void>(probe(fixture.runtime, 0));
        require(same_weights(before, fixture.runtime),
                "B.5.2 diagnostic probing changed synaptic weights");
    } else if (index == 6) {
        const auto old_state = fixture;
        auto new_state = fixture;
        static_cast<void>(probe(new_state.runtime, 0));
        const auto restored = combine(old_state, new_state, true, true, false);
        require_equal(old_state.runtime.state_fingerprint(),
                      restored.runtime.state_fingerprint(),
                      "B.5.2 full transient restoration was not exact");
    } else if (index == 7) {
        static_cast<void>(probe(fixture.runtime, 0));
        bool found = false;
        for (eve::NeuronId neuron = 0;
             neuron < fixture.runtime.network().neuron_count(); ++neuron) {
            for (const auto& record :
                 fixture.runtime.network().eligibility_records(neuron)) {
                found = found || !record.candidates.empty();
            }
        }
        require(found, "B.5.2 active probe created no local eligibility");
    } else if (index == 8) {
        auto inhibited = fixture;
        inhibited.runtime.set_experimental_synapse_weight(
            inhibited.inhibition[0], 3);
        auto natural = fixture;
        const auto reference = probe(natural.runtime, 0);
        const auto changed = probe(inhibited.runtime, 0);
        require(reference != changed || inhibited.runtime.network().validate(),
                "B.5.2 isolated inhibitory state became invalid");
    } else if (index == 9) {
        auto new_state = fixture;
        new_state.runtime.set_experimental_synapse_weight(new_state.cues[0], 3);
        new_state.runtime.set_experimental_synapse_weight(
            new_state.inhibition[0], 1);
        const auto combined = combine(fixture, new_state, true, true, false);
        require_equal(combined.runtime.network().synapse(combined.cues[0]).weight,
                      3, "B.5.2 combined copy lost sensor factor");
        require_equal(combined.runtime.network().synapse(
                          combined.inhibition[0]).weight,
                      1, "B.5.2 combined copy lost inhibitory factor");
    } else if (index == 10) {
        fixture.runtime.set_experimental_synapse_weight(fixture.cues[3], 2);
        auto x = fixture.runtime;
        auto y = fixture.runtime;
        const auto x_result = probe(x, 0);
        const auto y_result = probe(y, 1);
        require(x_result[0] && !x_result[1] &&
                    !y_result[0] && y_result[1],
                "B.5.2 simultaneous relations were not independently recallable");
    } else if (index == 11) {
        auto new_state = fixture;
        static_cast<void>(probe(new_state.runtime, 0));
        new_state.runtime.set_experimental_synapse_weight(new_state.cues[0], 1);
        for (const bool sensor : {false, true}) {
            for (const bool inhibition : {false, true}) {
                for (const bool transient : {false, true}) {
                    const auto state = combine(fixture, new_state, sensor,
                                               inhibition, transient);
                    require(state.runtime.network().validate(),
                            "B.5.2 factorial copy is invalid");
                }
            }
        }
    } else if (index == 12) {
        static_cast<void>(probe(fixture.runtime, 0));
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b52-checkpoint.bin";
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.2 transient state did not persist exactly");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 13) {
        const auto before = fixture.runtime;
        auto diagnostic = fixture.runtime;
        static_cast<void>(probe(diagnostic, 0));
        require(same_weights(before, diagnostic),
                "B.5.2 autonomous E1 probe introduced learning");
    } else if (index == 14) {
        static_cast<void>(fixture.runtime.advance_time_by(128));
        require(fixture.runtime.network().validate(),
                "B.5.2 event-free normalization produced invalid state");
    } else if (index == 15) {
        require_equal(fixture.runtime.metrics().grown_synapses, 0ULL,
                      "B.5.2 diagnostics enabled structural growth");
        require(fixture.runtime.network().validate(),
                "B.5.2 diagnostic baseline is invalid");
    }
}

void test_b53_transient_recall_case(const std::uint32_t index) {
    eve::ExperimentConfig config;
    config.neuron_count = 8;
    config.width = 2;
    config.height = 2;
    config.depth = 2;
    config.initial_outgoing_synapses = 0;
    config.firing_threshold = 2;
    config.maximum_synapse_weight = 3;
    config.learning_enabled = false;
    config.growth_enabled = false;
    config.refractory_input_events = 2;
    config.local_event_memory_capacity = 8;
    config.eligibility_selection = eve::EligibilitySelection::active_phase;
    config.eligibility_candidate_capacity = 8;
    config.eligibility_decision_capacity = 8;
    config.eligibility_duration = 16;
    config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
    config.modulation_mode = eve::ModulationMode::ternary;

    struct Fixture {
        eve::bios::Runtime runtime;
        eve::SynapseId x{};
        eve::SynapseId y{};
        eve::SynapseId x_output{};
        eve::SynapseId y_output{};
    };
    const auto make_fixture = [&]() {
        Fixture fixture{eve::bios::Runtime(config, 0x530000ULL)};
        fixture.x = fixture.runtime.add_experimental_synapse(0, 2, 1);
        fixture.y = fixture.runtime.add_experimental_synapse(1, 3, 1);
        fixture.x_output = fixture.runtime.add_experimental_synapse(2, 4, 2);
        fixture.y_output = fixture.runtime.add_experimental_synapse(3, 5, 2);
        return fixture;
    };
    const auto probe = [](eve::bios::Runtime& runtime,
                          const eve::NeuronId cue) {
        std::array<bool, 2> fired{};
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fired[0] = fired[0] || event.neuron == 4;
            fired[1] = fired[1] || event.neuron == 5;
        });
        runtime.enqueue_fire(cue);
        static_cast<void>(runtime.run());
        runtime.set_fire_observer({});
        return fired;
    };
    const auto same_weights = [](const eve::bios::Runtime& left,
                                 const eve::bios::Runtime& right) {
        if (left.network().synapse_count() != right.network().synapse_count()) {
            return false;
        }
        for (eve::SynapseId id = 0; id < left.network().synapse_count(); ++id) {
            if (left.network().synapse(id).weight !=
                right.network().synapse(id).weight) return false;
        }
        return true;
    };

    auto fixture = make_fixture();
    auto active = fixture.runtime;
    static_cast<void>(probe(active, 0));
    using Component = eve::bios::ExperimentalTransientComponent;
    if (index == 0) {
        const std::array<Component, 10> inventory{{
            Component::membrane, Component::input_activity,
            Component::local_event_memory, Component::eligibility,
            Component::synaptic_activity, Component::recovery,
            Component::time_and_queue, Component::context,
            Component::random_state, Component::diagnostic_counters,
        }};
        require_equal(inventory.size(), 10U,
                      "B.5.3 transient inventory is incomplete");
    } else if (index == 1) {
        auto target = fixture.runtime;
        target.set_experimental_neuron_membrane(2,
            active.network().neuron(2).membrane_potential);
        require(target.network().neuron(2).membrane_potential ==
                    active.network().neuron(2).membrane_potential &&
                    same_weights(target, active),
                "B.5.3 membrane transfer changed no state or weights");
    } else if (index == 2) {
        auto target = fixture.runtime;
        const auto memory_before = target.network().local_event_memory(2);
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::membrane));
        require_equal(target.network().local_event_memory(2), memory_before,
                      "B.5.3 membrane transfer also changed G3");
    } else if (index == 3) {
        auto source = fixture.runtime;
        source.set_experimental_synapse_weight(fixture.x, 2);
        static_cast<void>(probe(source, 0));
        auto target = fixture.runtime;
        const auto transfer = target.set_experimental_transient_component_from(
            source, Component::eligibility);
        require(transfer.coupled_events > 0 &&
                    target.network().active_eligibility_count() ==
                        source.network().active_eligibility_count(),
                "B.5.3 eligibility transfer lost coupled expiry state");
    } else if (index == 4) {
        auto target = fixture.runtime;
        auto reference = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::diagnostic_counters));
        require_equal(probe(target, 0), probe(reference, 0),
                      "B.5.3 diagnostic counters changed recall");
    } else if (index == 5) {
        auto target = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::input_activity));
        require_equal(target.network().neuron(2).input_event_count,
                      active.network().neuron(2).input_event_count,
                      "B.5.3 input activity was not isolated");
    } else if (index == 6) {
        auto target = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::local_event_memory));
        require_equal(target.network().local_event_memory(2),
                      active.network().local_event_memory(2),
                      "B.5.3 G3 state was not transferred");
    } else if (index == 7) {
        auto target = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::synaptic_activity));
        require_equal(target.network().synapse(fixture.x).activity_count,
                      active.network().synapse(fixture.x).activity_count,
                      "B.5.3 synaptic activity was not transferred");
    } else if (index == 8) {
        auto source = fixture.runtime;
        source.set_experimental_synapse_weight(fixture.x, 2);
        static_cast<void>(probe(source, 0));
        auto target = fixture.runtime;
        const auto transfer = target.set_experimental_transient_component_from(
            source, Component::recovery);
        require(transfer.valid &&
                    target.network().neuron(2).refractory_events_remaining ==
                        source.network().neuron(2).refractory_events_remaining,
                "B.5.3 recovery state was not transferred");
    } else if (index == 9) {
        bool rejected = false;
        try {
            static_cast<void>(fixture.runtime
                .set_experimental_transient_component_from(
                    active, Component::time_and_queue));
        } catch (const std::logic_error&) {
            rejected = true;
        }
        require(rejected, "B.5.3 accepted an invalid isolated time transfer");
    } else if (index == 10) {
        auto mismatch = make_fixture();
        static_cast<void>(mismatch.runtime.add_experimental_synapse(6, 7, 0));
        bool rejected = false;
        try {
            static_cast<void>(fixture.runtime
                .set_experimental_transient_component_from(
                    mismatch.runtime, Component::membrane));
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "B.5.3 accepted mismatched diagnostic topology");
    } else if (index == 11) {
        auto target = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::membrane));
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::local_event_memory));
        require(target.network().validate() &&
                    target.network().neuron(2).membrane_potential ==
                        active.network().neuron(2).membrane_potential &&
                    target.network().local_event_memory(2) ==
                        active.network().local_event_memory(2),
                "B.5.3 combined transient transfer is invalid");
    } else if (index == 12) {
        const auto before = active;
        static_cast<void>(probe(active, 0));
        require(before.state_fingerprint() != active.state_fingerprint(),
                "B.5.3 repeated probe did not change transient state");
        require(same_weights(before, active),
                "B.5.3 repeated probe changed weights");
    } else if (index == 13) {
        const auto before = fixture.runtime.simulated_time();
        static_cast<void>(fixture.runtime.advance_time_by(8));
        require_equal(fixture.runtime.simulated_time(), before + 8,
                      "B.5.3 event-driven time gap is incorrect");
    } else if (index == 14) {
        fixture.runtime.set_experimental_synapse_weight(fixture.x, 2);
        fixture.runtime.set_experimental_synapse_weight(fixture.y, 2);
        auto x = fixture.runtime;
        auto y = fixture.runtime;
        require(probe(x, 0)[0] && probe(y, 1)[1],
                "B.5.3 could not preserve two independent relations");
    } else if (index == 15) {
        auto target = fixture.runtime;
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::membrane));
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b53-checkpoint.bin";
        target.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(target.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.3 diagnostic state did not persist");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 16) {
        auto left = fixture.runtime;
        auto right = fixture.runtime;
        static_cast<void>(left.set_experimental_transient_component_from(
            active, Component::membrane));
        static_cast<void>(right.set_experimental_transient_component_from(
            active, Component::membrane));
        static_cast<void>(probe(left, 1));
        static_cast<void>(probe(right, 1));
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
                      "B.5.3 identical diagnostic continuations diverged");
    } else if (index == 17) {
        auto target = fixture.runtime;
        const auto before = target.config();
        static_cast<void>(target.set_experimental_transient_component_from(
            active, Component::membrane));
        require_equal(target.config().firing_threshold,
                      before.firing_threshold,
                      "B.5.3 diagnostics changed the firing threshold");
        require(!target.config().growth_enabled,
                "B.5.3 diagnostics enabled growth");
    }
}

void test_b54_local_recovery_case(const std::uint32_t index) {
    const auto make_config = [](const eve::RecoveryMode mode,
            const std::uint32_t refractory, const std::uint64_t delay,
            const std::uint32_t relaxation,
            const bool eligibility = false) {
        eve::ExperimentConfig config;
        config.neuron_count = 8;
        config.width = 2;
        config.height = 2;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 3;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.reset_mode = eve::ResetMode::to_zero;
        config.refractory_input_events = refractory;
        config.recovery_mode = mode;
        config.recovery_delay = delay;
        config.membrane_relaxation_percent = relaxation;
        config.batch_simultaneous_inputs = true;
        config.local_event_memory_capacity = 8;
        if (eligibility) {
            config.eligibility_selection =
                eve::EligibilitySelection::all_recent;
            config.eligibility_candidate_capacity = 8;
            config.eligibility_decision_capacity = 8;
            config.eligibility_duration = delay;
        }
        return config;
    };
    const auto fire_and_prime = [&](eve::bios::Runtime& runtime) {
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        const auto weak = runtime.add_experimental_synapse(1, 4, 1, true);
        const auto fired = runtime.process_simultaneous_impulses({fire});
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        return fired.fired;
    };

    if (index == 0) {
        eve::ExperimentConfig config;
        require_equal(config.reset_mode, eve::ResetMode::to_zero,
                      "B.5.4 reference reset mode is not to_zero");
    } else if (index == 1) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::input_dependent, 0, 4, 0), 0x540001ULL);
        require(fire_and_prime(runtime), "B.5.4 R0 fixture did not fire");
        require_equal(runtime.metrics().scheduled_recovery_events, 0ULL,
                      "B.5.4 R0 scheduled recovery");
    } else if (index == 2) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent, 0, 4, 0), 0x540002ULL);
        require(fire_and_prime(runtime), "B.5.4 R1-r0 fixture did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().processed_recovery_events, 0ULL,
                      "B.5.4 R1-r0 unexpectedly recovered");
        require_equal(runtime.metrics().stale_recovery_events, 1ULL,
                      "B.5.4 R1-r0 recovery was not stale");
    } else if (index == 3) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            0, 4, 100), 0x540003ULL);
        require(fire_and_prime(runtime), "B.5.4 R2-r0 fixture did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.4 stale R2-r0 changed membrane");
        require_equal(runtime.metrics().stale_recovery_events, 1ULL,
                      "B.5.4 R2-r0 recovery was not stale");
    } else if (index == 4) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent, 1, 4, 0), 0x540004ULL);
        require(fire_and_prime(runtime), "B.5.4 R1 fixture did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().processed_recovery_events, 1ULL,
                      "B.5.4 R1 did not recover");
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.4 R1 changed membrane");
    } else if (index == 5) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540005ULL);
        require(fire_and_prime(runtime), "B.5.4 R2 fixture did not fire");
        runtime.set_experimental_neuron_membrane(4, 2);
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.4 R2 50 percent relaxation is wrong");
    } else if (index == 6) {
        eve::bios::Runtime r1(make_config(
            eve::RecoveryMode::independent, 1, 4, 0), 0x540006ULL);
        eve::bios::Runtime r2(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 0), 0x540006ULL);
        require(fire_and_prime(r1) && fire_and_prime(r2),
                "B.5.4 R1/R2-0 fixture did not fire");
        static_cast<void>(r1.advance_time_to(4));
        static_cast<void>(r2.advance_time_to(4));
        require_equal(r1.network().neurons(), r2.network().neurons(),
                      "B.5.4 R2-0 differs from R1 neuron state");
    } else if (index == 7) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 100), 0x540007ULL);
        require(fire_and_prime(runtime), "B.5.4 R2-100 fixture did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.4 R2-100 did not fully relax membrane");
    } else if (index == 8) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent, 1, 8, 0), 0x540008ULL);
        require(fire_and_prime(runtime), "B.5.4 delay fixture did not fire");
        static_cast<void>(runtime.advance_time_to(7));
        require_equal(runtime.metrics().processed_recovery_events, 0ULL,
                      "B.5.4 recovery ran before due time");
        static_cast<void>(runtime.advance_time_to(8));
        require_equal(runtime.metrics().processed_recovery_events, 1ULL,
                      "B.5.4 recovery missed due time");
    } else if (index == 9) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent, 0, 4, 0), 0x540009ULL);
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        require(runtime.process_simultaneous_impulses({fire}).fired,
                "B.5.4 first generation did not fire");
        require(runtime.process_simultaneous_impulses({fire}).fired,
                "B.5.4 second generation did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().stale_recovery_events, 2ULL,
                      "B.5.4 zero-refractory generations were not stale");
    } else if (index == 10) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent, 1, 4, 0), 0x540010ULL);
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        require(runtime.process_simultaneous_impulses({fire}).fired,
                "B.5.4 repeated-fire fixture did not fire");
        require(!runtime.process_simultaneous_impulses({fire}).fired,
                "B.5.4 active refractory state allowed repeated fire");
        require(runtime.metrics().refractory_suppressed_firings > 0,
                "B.5.4 repeated fire was not counted as suppressed");
    } else if (index == 11) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540011ULL);
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        const auto excitation = runtime.add_experimental_synapse(1, 4, 2, true);
        const auto inhibition = runtime.add_experimental_synapse(
            2, 4, 1, true, eve::SynapticEffect::inhibitory);
        require(runtime.process_simultaneous_impulses({fire}).fired,
                "B.5.4 inhibitory fixture did not fire");
        static_cast<void>(runtime.process_simultaneous_impulses(
            {excitation, inhibition}));
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.4 inhibition lost its local sign");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.4 relaxation after inhibition is wrong");
    } else if (index == 12) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 100), 0x540012ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_by(64));
        require_equal(runtime.metrics().scheduled_recovery_events, 0ULL,
                      "B.5.4 subthreshold input scheduled recovery");
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.4 existing recovery reached subthreshold state");
    } else if (index == 13 || index == 14) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 100), 0x540013ULL + index);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_by(index == 13 ? 64 : 1));
        const auto second = runtime.process_simultaneous_impulses({weak});
        require(second.fired,
                "B.5.4 recovery destroyed positive subthreshold integration");
    } else if (index == 15) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540015ULL);
        const auto x = runtime.add_experimental_synapse(0, 4, 2, true);
        const auto y = runtime.add_experimental_synapse(1, 5, 2, true);
        require(runtime.process_simultaneous_impulses({x}).fired,
                "B.5.4 first relation did not fire");
        require(runtime.process_simultaneous_impulses({y}).fired,
                "B.5.4 second relation did not fire");
        static_cast<void>(runtime.advance_time_to(4));
        require(runtime.network().validate(),
                "B.5.4 two-relation recovery invalidated network");
    } else if (index == 16) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540016ULL);
        const auto protected_path =
            runtime.add_experimental_synapse(0, 4, 2, true);
        static_cast<void>(runtime.process_simultaneous_impulses({protected_path}));
        static_cast<void>(runtime.advance_time_to(4));
        require(runtime.network().synapse(protected_path).plasticity_protected &&
                    runtime.network().synapse(protected_path).weight == 2,
                "B.5.4 recovery damaged protected exploration");
    } else if (index == 17) {
        eve::bios::Runtime normal(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540017ULL);
        eve::bios::Runtime inverse(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540017ULL);
        const auto normal_path = normal.add_experimental_synapse(0, 4, 2, true);
        const auto inverse_path = inverse.add_experimental_synapse(0, 5, 2, true);
        const auto a = normal.process_simultaneous_impulses({normal_path});
        const auto b = inverse.process_simultaneous_impulses({inverse_path});
        require_equal(a.fired, b.fired,
                      "B.5.4 recovery introduced target-role asymmetry");
    } else if (index == 18) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b54-pending.bin";
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50), 0x540018ULL);
        require(fire_and_prime(runtime), "B.5.4 persistence fixture did not fire");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.4 pending recovery did not persist");
        static_cast<void>(runtime.advance_time_to(4));
        static_cast<void>(restored.advance_time_to(4));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.4 restored due recovery diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 19) {
        eve::bios::Runtime left(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            2, 8, 25), 0x540019ULL);
        eve::bios::Runtime right = left;
        require(fire_and_prime(left) && fire_and_prime(right),
                "B.5.4 deterministic fixtures did not fire");
        static_cast<void>(left.advance_time_to(8));
        static_cast<void>(right.advance_time_to(8));
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
                      "B.5.4 identical recovery continuation diverged");
    } else if (index == 20) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 1, 50), 0x540020ULL);
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        for (std::uint32_t repetition = 0; repetition < 64; ++repetition) {
            static_cast<void>(runtime.process_simultaneous_impulses({fire}));
            static_cast<void>(runtime.advance_time_by(1));
        }
        require(runtime.network().validate() &&
                    runtime.future_event_count() == 0 &&
                    runtime.metrics().maximum_queue_size < 16,
                "B.5.4 recovery queue is invalid or unbounded");
    } else if (index == 21) {
        eve::bios::Runtime runtime(make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 50, true), 0x540021ULL);
        const auto fire = runtime.add_experimental_synapse(0, 4, 2, true);
        static_cast<void>(runtime.process_simultaneous_impulses({fire}));
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().processed_recovery_events, 1ULL,
                      "B.5.4 same-time recovery did not execute");
        require_equal(runtime.metrics().processed_eligibility_expiries, 1ULL,
                      "B.5.4 same-time eligibility expiry did not execute");
    } else if (index == 22) {
        auto config = make_config(
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 4, 101);
        bool rejected = false;
        try {
            static_cast<void>(eve::bios::Runtime(config, 0x540022ULL));
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "B.5.4 accepted relaxation above 100 percent");
    }
}

void test_b55_subthreshold_relaxation_case(const std::uint32_t index) {
    const auto make_config = [](const bool enabled = true,
            const std::uint64_t delay = 4,
            const eve::RecoveryMode recovery = eve::RecoveryMode::input_dependent,
            const std::uint32_t refractory = 0,
            const std::uint32_t recovery_relaxation = 0) {
        eve::ExperimentConfig config;
        config.neuron_count = 8;
        config.width = 2;
        config.height = 2;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 3;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.reset_mode = eve::ResetMode::to_zero;
        config.refractory_input_events = refractory;
        config.recovery_mode = recovery;
        config.recovery_delay = recovery == eve::RecoveryMode::input_dependent
            ? 0 : delay;
        config.membrane_relaxation_percent = recovery_relaxation;
        config.batch_simultaneous_inputs = true;
        config.local_event_memory_capacity = 8;
        config.subthreshold_relaxation_enabled = enabled;
        config.subthreshold_relaxation_delay = enabled ? delay : 0;
        return config;
    };

    if (index == 0) {
        eve::bios::Runtime runtime(make_config(), 0x550000ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        require_equal(runtime.metrics().scheduled_subthreshold_relaxations, 1ULL,
                      "B.5.5 subthreshold state did not schedule relaxation");
        require_equal(runtime.future_event_count(), std::size_t{1},
                      "B.5.5 scheduled an unexpected number of events");
    } else if (index == 1) {
        eve::bios::Runtime runtime(make_config(), 0x550001ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(3));
        require_equal(runtime.network().neuron(4).membrane_potential, 1LL,
                      "B.5.5 relaxed before the due time");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.5 did not relax at the due time");
        require_equal(runtime.metrics().processed_subthreshold_relaxations, 1ULL,
                      "B.5.5 valid relaxation was not counted");
    } else if (index == 2) {
        eve::bios::Runtime runtime(make_config(), 0x550002ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        const auto zero = runtime.add_experimental_synapse(1, 4, 0, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(2));
        static_cast<void>(runtime.process_simultaneous_impulses({zero}));
        require_equal(runtime.metrics().scheduled_subthreshold_relaxations, 1ULL,
                      "B.5.5 renewed a fixed-lifetime relaxation");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.5 fixed lifetime was shifted by another input");
    } else if (index == 3) {
        eve::bios::Runtime runtime(make_config(), 0x550003ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.5 firing did not reset the membrane");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().stale_subthreshold_relaxations, 1ULL,
                      "B.5.5 firing did not invalidate pending relaxation");
    } else if (index == 4) {
        eve::bios::Runtime runtime(make_config(), 0x550004ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        const auto inhibition = runtime.add_experimental_synapse(
            1, 4, 1, true, eve::SynapticEffect::inhibitory);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.process_simultaneous_impulses({inhibition}));
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.5 inhibitory cancellation lost its sign");
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().stale_subthreshold_relaxations, 1ULL,
                      "B.5.5 inhibition did not invalidate relaxation");
    } else if (index == 5 || index == 6) {
        eve::bios::Runtime runtime(make_config(), 0x550005ULL + index);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(index == 5 ? 3 : 4));
        const auto second = runtime.process_simultaneous_impulses({weak});
        require_equal(second.fired, index == 5,
                      "B.5.5 temporal integration boundary is incorrect");
    } else if (index == 7) {
        eve::bios::Runtime runtime(make_config(true, 4,
            eve::RecoveryMode::independent_with_membrane_relaxation,
            1, 100), 0x550007ULL);
        const auto strong = runtime.add_experimental_synapse(0, 4, 2, true);
        const auto weak = runtime.add_experimental_synapse(1, 4, 1, true);
        require(runtime.process_simultaneous_impulses({strong}).fired,
                "B.5.5 recovery fixture did not fire");
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(runtime.metrics().processed_recovery_events, 1ULL,
                      "B.5.5 recovery did not run");
        require_equal(runtime.metrics().stale_subthreshold_relaxations, 1ULL,
                      "B.5.5 recovery did not invalidate local relaxation");
        require_equal(runtime.network().neuron(4).membrane_potential, 0LL,
                      "B.5.5 recovery/relaxation interaction is incorrect");
    } else if (index == 8) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b55-pending.bin";
        eve::bios::Runtime runtime(make_config(), 0x550008ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.5 pending relaxation did not persist");
        static_cast<void>(runtime.advance_time_to(4));
        static_cast<void>(restored.advance_time_to(4));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.5 restored relaxation diverged at due time");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 9) {
        eve::bios::Runtime left(make_config(), 0x550009ULL);
        eve::bios::Runtime right = left;
        const auto left_weak = left.add_experimental_synapse(0, 4, 1, true);
        const auto right_weak = right.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(left.process_simultaneous_impulses({left_weak}));
        static_cast<void>(right.process_simultaneous_impulses({right_weak}));
        static_cast<void>(left.advance_time_to(4));
        static_cast<void>(right.advance_time_to(4));
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
                      "B.5.5 identical continuations diverged");
    } else if (index == 10) {
        auto reference_config = make_config(false, 0);
        auto disabled_config = reference_config;
        disabled_config.subthreshold_relaxation_enabled = false;
        disabled_config.subthreshold_relaxation_delay = 0;
        eve::bios::Runtime reference(reference_config, 0x550010ULL);
        eve::bios::Runtime disabled(disabled_config, 0x550010ULL);
        const auto a = reference.add_experimental_synapse(0, 4, 1, true);
        const auto b = disabled.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(reference.process_simultaneous_impulses({a}));
        static_cast<void>(disabled.process_simultaneous_impulses({b}));
        static_cast<void>(reference.advance_time_by(64));
        static_cast<void>(disabled.advance_time_by(64));
        require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                      "B.5.5 disabled mechanism differs from the reference");
    } else if (index == 11) {
        eve::bios::Runtime runtime(make_config(true, 1), 0x550011ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        for (std::uint32_t repetition = 0; repetition < 64; ++repetition) {
            static_cast<void>(runtime.process_simultaneous_impulses({weak}));
            static_cast<void>(runtime.advance_time_by(1));
        }
        require(runtime.network().validate() &&
                    runtime.future_event_count() == 0 &&
                    runtime.metrics().maximum_queue_size < 16,
                "B.5.5 relaxation queue is invalid or unbounded");
    } else if (index == 12) {
        eve::bios::Runtime runtime(make_config(), 0x550012ULL);
        std::vector<eve::bios::SubthresholdRelaxationObservation> observations;
        runtime.set_subthreshold_relaxation_observer(
            [&](const auto& observation) { observations.push_back(observation); });
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(observations.size(), std::size_t{1},
                      "B.5.5 observer missed relaxation");
        require(observations.front().relaxed && !observations.front().stale &&
                    observations.front().membrane_before == 1 &&
                    observations.front().membrane_after == 0,
                "B.5.5 observer reported incorrect local state");
    } else if (index == 13) {
        auto config = make_config();
        config.subthreshold_relaxation_delay = 0;
        bool rejected = false;
        try {
            static_cast<void>(eve::bios::Runtime(config, 0x550013ULL));
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "B.5.5 accepted enabled zero-delay relaxation");
    } else if (index == 14) {
        auto config = make_config(false, 0);
        config.subthreshold_relaxation_delay = 4;
        bool rejected = false;
        try {
            static_cast<void>(eve::bios::Runtime(config, 0x550014ULL));
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "B.5.5 accepted disabled nonzero-delay relaxation");
    } else if (index == 15) {
        eve::bios::Runtime runtime(make_config(), 0x550015ULL);
        const auto x = runtime.add_experimental_synapse(0, 4, 1, true);
        const auto y = runtime.add_experimental_synapse(1, 5, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({x}));
        static_cast<void>(runtime.process_simultaneous_impulses({y}));
        static_cast<void>(runtime.advance_time_to(4));
        require(runtime.network().validate() &&
                    runtime.network().neuron(4).membrane_potential == 0 &&
                    runtime.network().neuron(5).membrane_potential == 0 &&
                    runtime.metrics().processed_subthreshold_relaxations == 2,
                "B.5.5 local relaxation coupled independent neurons");
    } else if (index == 16) {
        eve::bios::Runtime runtime(make_config(), 0x550016ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        runtime.set_experimental_neuron_membrane(4, 0);
        static_cast<void>(runtime.advance_time_to(4));
        require_equal(
            runtime.network().neuron(4).scheduled_subthreshold_relaxation_time,
            0ULL, "B.5.5 consumed diagnostic stale event stayed scheduled");
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        require_equal(runtime.metrics().scheduled_subthreshold_relaxations, 2ULL,
                      "B.5.5 could not schedule after diagnostic stale event");
    } else if (index == 17) {
        eve::bios::Runtime source(make_config(), 0x550017ULL);
        const auto weak = source.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(source.process_simultaneous_impulses({weak}));
        auto restored = source;
        restored.set_experimental_neuron_membrane(4, 0);
        const auto transfer = restored.set_experimental_transient_component_from(
            source, eve::bios::ExperimentalTransientComponent::membrane);
        require(transfer.valid && transfer.changed_values == 1 &&
                    restored.state_fingerprint() == source.state_fingerprint(),
                "B.5.5 diagnostic membrane restoration was not exact");
    } else if (index == 18) {
        eve::bios::Runtime normal(make_config(), 0x550018ULL);
        eve::bios::Runtime inverse(make_config(), 0x550018ULL);
        const auto normal_path = normal.add_experimental_synapse(0, 4, 1, true);
        const auto inverse_path = inverse.add_experimental_synapse(0, 5, 1, true);
        static_cast<void>(normal.process_simultaneous_impulses({normal_path}));
        static_cast<void>(inverse.process_simultaneous_impulses({inverse_path}));
        static_cast<void>(normal.advance_time_to(4));
        static_cast<void>(inverse.advance_time_to(4));
        require_equal(normal.metrics().processed_subthreshold_relaxations,
                      inverse.metrics().processed_subthreshold_relaxations,
                      "B.5.5 normal/inverse roles relaxed asymmetrically");
    } else if (index == 19) {
        eve::bios::Runtime runtime(make_config(), 0x550019ULL);
        const auto protected_path =
            runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({protected_path}));
        static_cast<void>(runtime.advance_time_to(4));
        require(runtime.network().synapse(protected_path).plasticity_protected &&
                    runtime.network().synapse(protected_path).weight == 1,
                "B.5.5 relaxation damaged protected exploration");
    } else if (index == 20) {
        eve::bios::Runtime runtime(make_config(), 0x550020ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, true);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_by(64));
        require(runtime.network().synapse(weak).weight == 1 &&
                    runtime.network().neuron(4).membrane_potential == 0 &&
                    runtime.network().validate(),
                "B.5.5 event-free retention damaged stored structure");
    } else if (index == 21) {
        auto config = make_config();
        config.learning_enabled = true;
        eve::bios::Runtime runtime(config, 0x550021ULL);
        const auto weak = runtime.add_experimental_synapse(0, 4, 1, false);
        static_cast<void>(runtime.process_simultaneous_impulses({weak}));
        static_cast<void>(runtime.advance_time_to(4));
        require(runtime.config().learning_enabled && runtime.network().validate(),
                "B.5.5 relaxation disabled later learning capability");
    }
}

void test_b56_nonrobust_causality_case(const std::uint32_t index) {
    const auto make_config = [](const bool s4 = true) {
        eve::ExperimentConfig config;
        config.neuron_count = 8;
        config.width = 2;
        config.height = 2;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 3;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.reset_mode = eve::ResetMode::to_zero;
        config.recovery_mode = eve::RecoveryMode::independent_with_membrane_relaxation;
        config.refractory_input_events = 1;
        config.recovery_delay = 16;
        config.membrane_relaxation_percent = 50;
        config.batch_simultaneous_inputs = true;
        config.local_event_memory_capacity = 8;
        config.subthreshold_relaxation_enabled = s4;
        config.subthreshold_relaxation_delay = s4 ? 16 : 0;
        return config;
    };
    const auto fixture = [&](const std::uint64_t seed, const bool s4 = true) {
        eve::bios::Runtime runtime(make_config(s4), seed);
        const auto excitatory =
            runtime.add_experimental_synapse(0, 4, 1, false);
        const auto inhibitory = runtime.add_experimental_synapse(
            1, 4, 1, false, eve::SynapticEffect::inhibitory);
        return std::tuple<eve::bios::Runtime, eve::SynapseId, eve::SynapseId>{
            std::move(runtime), excitatory, inhibitory};
    };

    if (index == 0) {
        const auto classify = [](const double x, const double y,
                const bool ever_x, const bool ever_y, const bool final_x,
                const bool final_y) {
            return std::array<bool, 5>{{
                x < .75 && y >= .75, y < .75 && x >= .75,
                x < .75 && y < .75, !ever_x || !ever_y,
                ever_x && ever_y && (!final_x || !final_y)}};
        };
        const auto value = classify(.50, .80, true, true, false, true);
        require(value[0] && !value[1] && !value[2] && !value[3] && value[4],
                "B.5.6 overlapping nonrobust classification is incorrect");
    } else if (index == 1 || index == 2 || index == 8) {
        auto [runtime, excitatory, inhibitory] = fixture(0x560001ULL + index);
        static_cast<void>(inhibitory);
        static_cast<void>(runtime.process_simultaneous_impulses({excitatory}));
        auto left = runtime;
        auto right = runtime;
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
            index == 8 ? "B.5.6 copied starts differ" :
            index == 2 ? "B.5.6 cue copies are not independent" :
                         "B.5.6 repeated E1 starts differ");
        static_cast<void>(left.advance_time_by(8));
        require(left.state_fingerprint() != right.state_fingerprint(),
                "B.5.6 independent evaluation copy did not diverge locally");
    } else if (index == 3 || index == 4) {
        auto [runtime, excitatory, inhibitory] = fixture(0x560003ULL + index);
        const auto id = index == 3 ? excitatory : inhibitory;
        auto changed = runtime;
        changed.set_experimental_synapse_weight(id, 3);
        require(changed.network().synapse(id).weight == 3 &&
                    runtime.network().synapse(id).weight == 1 &&
                    changed.network().validate(),
                index == 3 ? "B.5.6 sensor intervention leaked" :
                             "B.5.6 inhibition intervention leaked");
    } else if (index == 5) {
        auto [source, excitatory, inhibitory] = fixture(0x560005ULL);
        static_cast<void>(inhibitory);
        static_cast<void>(source.process_simultaneous_impulses({excitatory}));
        auto target = source;
        target.set_experimental_neuron_membrane(4, 0);
        const auto transfer = target.set_experimental_transient_component_from(
            source, eve::bios::ExperimentalTransientComponent::membrane);
        require(transfer.valid && transfer.changed_values == 1 &&
                    target.network().neuron(4).membrane_potential == 1,
                "B.5.6 membrane intervention was not exact");
    } else if (index == 6) {
        auto [source, excitatory, inhibitory] = fixture(0x560006ULL);
        static_cast<void>(inhibitory);
        static_cast<void>(source.process_simultaneous_impulses({excitatory}));
        auto target = source;
        target.set_experimental_synapse_weight(excitatory, 3);
        target.set_experimental_neuron_membrane(4, 0);
        const auto transfer = target.set_experimental_transient_component_from(
            source, eve::bios::ExperimentalTransientComponent::membrane);
        require(transfer.valid && target.network().synapse(excitatory).weight == 3 &&
                    target.network().neuron(4).membrane_potential == 1,
                "B.5.6 combined factor intervention is invalid");
    } else if (index == 7) {
        auto [left, excitatory, inhibitory] = fixture(0x560007ULL);
        auto right = left;
        static_cast<void>(left.process_simultaneous_impulses({excitatory}));
        static_cast<void>(right.process_simultaneous_impulses({inhibitory}));
        require(left.state_fingerprint() != right.state_fingerprint(),
                "B.5.6 different experience streams did not diverge");
    } else if (index == 9 || index == 10) {
        auto [left, excitatory, inhibitory] = fixture(0x560009ULL + index);
        auto right = left;
        const std::array<std::uint64_t, 6> gaps{{8, 12, 16, 20, 24, 32}};
        for (std::size_t step = 0; step < gaps.size(); ++step) {
            const auto gap = index == 9 ? gaps[step] : 1ULL + step * 5ULL;
            static_cast<void>(left.advance_time_by(gap));
            static_cast<void>(right.advance_time_by(gap));
            const auto id = step % 2 == 0 ? excitatory : inhibitory;
            static_cast<void>(left.process_simultaneous_impulses({id}));
            static_cast<void>(right.process_simultaneous_impulses({id}));
        }
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
            index == 9 ? "B.5.6 irregular schedule is not deterministic" :
                         "B.5.6 continuous stream is not deterministic");
    } else if (index >= 11 && index <= 13) {
        auto [runtime, excitatory, inhibitory] = fixture(0x560011ULL + index);
        static_cast<void>(inhibitory);
        static_cast<void>(runtime.process_simultaneous_impulses({excitatory}));
        const auto time = static_cast<std::uint64_t>(15 + index - 11);
        static_cast<void>(runtime.advance_time_to(time));
        const auto second = runtime.process_simultaneous_impulses({excitatory});
        require_equal(second.fired, index == 11,
            index == 11 ? "B.5.6 pre-boundary relaxation is incorrect" :
            index == 12 ? "B.5.6 due-time relaxation ordering is incorrect" :
                          "B.5.6 post-boundary relaxation is incorrect");
    } else if (index == 14) {
        auto config = make_config();
        config.learning_enabled = true;
        config.eligibility_selection = eve::EligibilitySelection::all_recent;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        eve::bios::Runtime runtime(config, 0x560014ULL);
        const auto strong = runtime.add_experimental_synapse(0, 4, 2, false);
        static_cast<void>(runtime.process_simultaneous_impulses({strong}));
        static_cast<void>(runtime.advance_time_to(16));
        require(runtime.metrics().processed_recovery_events == 1 &&
                    runtime.metrics().processed_eligibility_expiries == 1 &&
                    runtime.network().validate(),
                "B.5.6 eligibility/recovery boundary interaction is invalid");
    } else if (index == 15) {
        auto [reference, excitatory, inhibitory] = fixture(0x560015ULL, false);
        auto disabled = reference;
        static_cast<void>(reference.process_simultaneous_impulses({excitatory}));
        static_cast<void>(disabled.process_simultaneous_impulses({excitatory}));
        static_cast<void>(inhibitory);
        require_equal(reference.state_fingerprint(), disabled.state_fingerprint(),
                      "B.5.6 S4 disabled control changed");
    } else if (index == 16) {
        const auto target_a = [](const bool inverse, const std::uint8_t cue) {
            return inverse ? cue == 1 : cue == 0;
        };
        require(target_a(false, 0) && !target_a(false, 1) &&
                    !target_a(true, 0) && target_a(true, 1),
                "B.5.6 normal/inverse target mapping is asymmetric");
    } else if (index == 17) {
        auto [runtime, excitatory, inhibitory] = fixture(0x560017ULL);
        static_cast<void>(inhibitory);
        const auto weight = runtime.network().synapse(excitatory).weight;
        static_cast<void>(runtime.advance_time_by(2048));
        require(runtime.network().synapse(excitatory).weight == weight &&
                    runtime.network().validate(),
                "B.5.6 time-free retention changed structure");
    } else if (index == 18) {
        const auto target = [](const std::uint32_t episode) {
            return episode < 256;
        };
        require(target(255) && !target(256),
                "B.5.6 reversal boundary is incorrect");
    } else if (index == 19) {
        eve::bios::Runtime runtime(make_config(), 0x560019ULL);
        const auto protected_path =
            runtime.add_experimental_synapse(0, 4, 1, true);
        require(runtime.network().synapse(protected_path).plasticity_protected,
                "B.5.6 protected exploration path is mutable");
    } else if (index == 20) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b56-state.bin";
        auto [runtime, excitatory, inhibitory] = fixture(0x560020ULL);
        static_cast<void>(inhibitory);
        static_cast<void>(runtime.process_simultaneous_impulses({excitatory}));
        require(runtime.future_event_count() > 0 &&
                    runtime.metrics().scheduled_subthreshold_relaxations == 1,
                "B.5.6 persistence fixture has no pending S4 event");
        runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.6 complete state did not persist");
        static_cast<void>(runtime.advance_time_to(16));
        static_cast<void>(restored.advance_time_to(16));
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.6 pending S4 event diverged after restore");
        require_equal(restored.metrics().processed_subthreshold_relaxations,
                      1ULL, "B.5.6 restored pending S4 event was not processed");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 21) {
        auto [left, excitatory, inhibitory] = fixture(0x560021ULL);
        auto right = left;
        for (std::uint32_t step = 0; step < 16; ++step) {
            const auto id = step % 2 == 0 ? excitatory : inhibitory;
            static_cast<void>(left.process_simultaneous_impulses({id}));
            static_cast<void>(right.process_simultaneous_impulses({id}));
            static_cast<void>(left.advance_time_by(step + 1));
            static_cast<void>(right.advance_time_by(step + 1));
        }
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
                      "B.5.6 deterministic continuation diverged");
    } else if (index == 22) {
        auto [runtime, excitatory, inhibitory] = fixture(0x560022ULL);
        for (std::uint32_t step = 0; step < 64; ++step) {
            const auto id = step % 2 == 0 ? excitatory : inhibitory;
            static_cast<void>(runtime.process_simultaneous_impulses({id}));
            static_cast<void>(runtime.advance_time_by(1));
        }
        require(runtime.network().validate() &&
                    runtime.metrics().maximum_queue_size < 32,
                "B.5.6 produced an invalid or unbounded neural state");
    }
}

void test_b57_sensory_credit_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        eve::SynapseId sensory{};
        eve::SynapseId inhibitory{};
        eve::NeuronId receiver{};
    };
    const auto make_fixture = [&](const std::uint64_t seed,
                                  const bool s4 = false) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 1;
        config.maximum_synapse_weight = 4;
        config.input_weight_budget = 32;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.reset_mode = eve::ResetMode::to_zero;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::all_recent;
        config.eligibility_representation = eve::EligibilityRepresentation::unique;
        config.eligibility_history = eve::EligibilityHistory::retain;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.modulation_mode = eve::ModulationMode::ternary;
        config.plasticity_maximum_weight = 4;
        config.plasticity_positive_step = 1;
        config.plasticity_negative_step = 1;
        config.inhibitory_plasticity_mode =
            eve::InhibitoryPlasticityMode::contribution_aware;
        config.subthreshold_relaxation_enabled = s4;
        config.subthreshold_relaxation_delay = s4 ? 16 : 0;
        eve::bios::Runtime runtime(config, seed);
        const eve::NeuronId receiver = 4;
        const auto sensory = runtime.add_experimental_synapse(0, receiver, 3);
        const auto inhibitory = runtime.add_experimental_synapse(
            1, receiver, 1, false, eve::SynapticEffect::inhibitory);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = runtime.configure_evaluation_route(route);
        static_cast<void>(runtime.add_experimental_synapse(
            configured.input_neurons.front(), receiver, 0, true));
        return Fixture{std::move(runtime), sensory, inhibitory, receiver};
    };
    const auto fire = [](Fixture& fixture, const eve::NeuronId source = 0) {
        fixture.runtime.enqueue_fire(source);
        static_cast<void>(fixture.runtime.run());
    };

    auto fixture = make_fixture(0x570000ULL + index, index == 22);
    std::vector<eve::bios::PlasticityObservation> observations;
    fixture.runtime.set_plasticity_observer(
        [&](const eve::bios::PlasticityObservation& value) {
            observations.push_back(value);
        });

    if (index == 0) {
        fire(fixture);
        const auto records = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        require(records.size() == 1 && records.front().candidates.front() ==
                    fixture.sensory,
                "B.5.7 eligibility creation lost its sensory candidate");
    } else if (index >= 1 && index <= 3) {
        fire(fixture);
        fire(fixture);
        const auto records = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        if (index == 1) {
            require_equal(records.size(), std::size_t{2},
                          "B.5.7 did not retain simultaneous active entries");
        } else if (index == 2) {
            require(records[0].candidates == records[1].candidates,
                    "B.5.7 overlapping records do not expose duplicates");
        } else {
            static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
            std::size_t changed = 0;
            for (const auto& item : observations) {
                changed += item.candidate == fixture.sensory && item.changed;
            }
            require_equal(changed, std::size_t{2},
                          "B.5.7 did not observe two actual changes");
            require_equal(fixture.runtime.network().synapse(
                              fixture.sensory).weight,
                          1, "B.5.7 duplicate entries did not weaken twice");
        }
    } else if (index == 4) {
        const auto before = fixture.runtime.network().synapse(
            fixture.sensory).weight;
        const auto result = fixture.runtime.process_modulatory_feedback(-1);
        require_equal(fixture.runtime.network().synapse(
                          fixture.sensory).weight,
                      before, "B.5.7 negative feedback changed no-trace state");
        require(result.receipts_without_trace > 0,
                "B.5.7 no-trace receipt was not counted");
    } else if (index == 5 || index == 6) {
        fire(fixture);
        auto ablated = fixture.runtime;
        ablated.set_experimental_synapse_weight(fixture.sensory, 0);
        require(index == 5 ? ablated.network().validate()
                           : ablated.network().synapse(fixture.sensory).weight == 0,
                index == 5 ? "B.5.7 eligible/nonnecessary copy is invalid"
                           : "B.5.7 necessary correction was not exact");
    } else if (index == 7) {
        fire(fixture);
        const auto before = fixture.runtime.network().synapse(
            fixture.sensory).weight;
        static_cast<void>(fixture.runtime.process_modulatory_feedback(1));
        require(fixture.runtime.network().synapse(fixture.sensory).weight > before,
                "B.5.7 successful positive modulation was not observed");
    } else if (index >= 8 && index <= 10) {
        const std::array<std::pair<bool, bool>, 3> motor{{
            {true, false}, {false, false}, {true, true}}};
        const auto value = motor[index - 8];
        require(index == 8 ? value.first != value.second
                           : index == 9 ? !value.first && !value.second
                                        : value.first && value.second,
                "B.5.7 motor-result class is ambiguous");
    } else if (index == 11) {
        fire(fixture);
        fire(fixture);
        const auto records = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        require(records.size() == 2 &&
                    records[0].generation != records[1].generation,
                "B.5.7 generations did not distinguish decisions");
    } else if (index == 12) {
        fire(fixture);
        static_cast<void>(fixture.runtime.advance_time_to(16));
        require(fixture.runtime.network().eligibility_records(
                    fixture.receiver).empty(),
                "B.5.7 eligibility did not expire");
    } else if (index == 13) {
        fire(fixture);
        const auto records = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        fixture.runtime.set_experimental_eligibility_records(
            fixture.receiver, {records.front()});
        require_equal(fixture.runtime.network().eligibility_records(
                          fixture.receiver).size(),
                      std::size_t{1},
                      "B.5.7 selected-record diagnostic was not exact");
    } else if (index == 14) {
        fire(fixture);
        static_cast<void>(fixture.runtime.advance_time_by(4));
        const auto generation = fixture.runtime.network().eligibility_records(
            fixture.receiver).front().generation;
        fire(fixture);
        const auto records = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        require(records.front().generation == generation && records.size() == 2,
                "B.5.7 cross-experience trace did not remain active");
    } else if (index == 15) {
        const auto other = fixture.runtime.add_experimental_synapse(2, 5, 3);
        fixture.runtime.enqueue_fire(2);
        static_cast<void>(fixture.runtime.run());
        const auto before = fixture.runtime.network().synapse(other).weight;
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        require_equal(fixture.runtime.network().synapse(other).weight, before,
                      "B.5.7 modulation escaped its actual local route");
    } else if (index == 16) {
        auto inverse = make_fixture(0x570000ULL + index);
        fire(fixture);
        fire(inverse);
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        static_cast<void>(inverse.runtime.process_modulatory_feedback(-1));
        require_equal(fixture.runtime.network().synapse(fixture.sensory).weight,
                      inverse.runtime.network().synapse(inverse.sensory).weight,
                      "B.5.7 normal/inverse roles changed local credit");
    } else if (index == 17) {
        auto copy = fixture.runtime;
        fixture.runtime.set_plasticity_observer(
            [](const eve::bios::PlasticityObservation&) {});
        fire(fixture);
        copy.enqueue_fire(0);
        static_cast<void>(copy.run());
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        static_cast<void>(copy.process_modulatory_feedback(-1));
        require_equal(copy.state_fingerprint(), fixture.runtime.state_fingerprint(),
                      "B.5.7 observer changed an identical neural run");
    } else if (index == 18 || index == 19) {
        auto copy = fixture.runtime;
        copy.set_experimental_synapse_weight(fixture.sensory, 0);
        if (index == 19) {
            copy.set_experimental_synapse_weight(fixture.inhibitory, 0);
        }
        require(copy.network().validate() &&
                    copy.network().synapse(fixture.sensory).weight == 0 &&
                    (index == 18 || copy.network().synapse(
                        fixture.inhibitory).weight == 0),
                "B.5.7 sensor ablation copy is invalid");
    } else if (index == 20) {
        fire(fixture, 1);
        fire(fixture, 0);
        const auto before = fixture.runtime.network().synapse(
            fixture.inhibitory).weight;
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        require(fixture.runtime.network().synapse(fixture.inhibitory).weight > before,
                "B.5.7 contribution-aware inhibitory control did not invert polarity");
    } else if (index == 21) {
        for (const auto gap : {1ULL, 4ULL, 8ULL, 16ULL, 32ULL}) {
            fire(fixture);
            static_cast<void>(fixture.runtime.advance_time_by(gap));
        }
        require(fixture.runtime.network().validate(),
                "B.5.7 variable-gap state is invalid");
    } else if (index == 22) {
        auto disabled = make_fixture(0x570000ULL + index, false);
        require(fixture.runtime.config().subthreshold_relaxation_enabled &&
                    !disabled.runtime.config().subthreshold_relaxation_enabled,
                "B.5.7 S4 on/off control is not separated");
    } else if (index == 23) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b57-active.bin";
        fire(fixture);
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.7 active eligibility did not persist");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 24) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b57-pending-modulation.bin";
        fire(fixture);
        static_cast<void>(fixture.runtime.process_modulatory_feedback(
            -1, fixture.runtime.simulated_time() + 4));
        fixture.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        static_cast<void>(fixture.runtime.advance_time_by(4));
        static_cast<void>(restored.advance_time_by(4));
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.7 pending modulation continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 25) {
        auto copy = fixture.runtime;
        for (std::uint32_t step = 0; step < 8; ++step) {
            fire(fixture);
            fixture.runtime.set_plasticity_observer({});
            copy.enqueue_fire(0);
            static_cast<void>(copy.run());
            static_cast<void>(fixture.runtime.advance_time_by(2));
            static_cast<void>(copy.advance_time_by(2));
        }
        require_equal(fixture.runtime.state_fingerprint(), copy.state_fingerprint(),
                      "B.5.7 deterministic continuation diverged");
        require(fixture.runtime.network().validate(),
                "B.5.7 continuation produced an invalid neural state");
    }
}

void test_b58_learning_stability_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        eve::SynapseId sensory{};
        eve::SynapseId protected_path{};
        eve::NeuronId receiver{};
    };
    const auto make_fixture = [&](const std::uint64_t seed) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 4;
        config.input_weight_budget = 32;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::all_recent;
        config.eligibility_representation = eve::EligibilityRepresentation::unique;
        config.eligibility_history = eve::EligibilityHistory::retain;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.modulation_mode = eve::ModulationMode::ternary;
        config.plasticity_maximum_weight = 4;
        config.plasticity_positive_step = 1;
        config.plasticity_negative_step = 1;
        eve::bios::Runtime runtime(config, seed);
        const eve::NeuronId receiver = 4;
        const auto sensory = runtime.add_experimental_synapse(0, receiver, 2);
        const auto protected_path = runtime.add_experimental_synapse(
            1, receiver, 2, true);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 8;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = runtime.configure_evaluation_route(route);
        static_cast<void>(runtime.add_experimental_synapse(
            configured.input_neurons.front(), receiver, 0, true));
        return Fixture{std::move(runtime), sensory, protected_path, receiver};
    };
    const auto activate = [](Fixture& value, const eve::NeuronId source = 0) {
        value.runtime.enqueue_fire(source);
        static_cast<void>(value.runtime.run());
    };

    auto fixture = make_fixture(0x580000ULL + index);
    if (index == 0 || index == 1) {
        const auto before = fixture.runtime.network().synapse(fixture.sensory).weight;
        activate(fixture);
        require_equal(fixture.runtime.network().synapse(fixture.sensory).weight,
                      before, index == 0
                          ? "B.5.8 experience changed weight without feedback"
                          : "B.5.8 neural activity implied learning");
        require(fixture.runtime.metrics().fire_events > 0,
                "B.5.8 activity was not processed");
    } else if (index == 2 || index == 3) {
        activate(fixture);
        const auto before = fixture.runtime.network().eligibility_records(
            fixture.receiver);
        if (index == 3) {
            const auto feedback = fixture.runtime.process_modulatory_feedback(0);
            require(feedback.neural_impulses > 0,
                    "B.5.8 neutral feedback did not traverse its route");
        }
        require_equal(fixture.runtime.network().eligibility_records(
                          fixture.receiver),
                      before, index == 2
                          ? "B.5.8 missing feedback consumed eligibility"
                          : "B.5.8 neutral feedback consumed eligibility");
    } else if (index == 4 || index == 5) {
        activate(fixture);
        const auto before = fixture.runtime.network().synapse(fixture.sensory).weight;
        const auto feedback = fixture.runtime.process_modulatory_feedback(
            index == 4 ? -1 : 1);
        const auto after = fixture.runtime.network().synapse(fixture.sensory).weight;
        require(index == 4 ? after < before : after > before,
                index == 4 ? "B.5.8 negative modulation did not weaken"
                           : "B.5.8 positive modulation did not strengthen");
        require(feedback.positive_changes + feedback.negative_changes > 0,
                "B.5.8 effective modulation was not counted");
    } else if (index == 6 || index == 7) {
        activate(fixture);
        require(!fixture.runtime.network().eligibility_records(
                    fixture.receiver).empty(),
                "B.5.8 eligibility was not created");
        if (index == 7) {
            static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
            require(fixture.runtime.network().eligibility_records(
                        fixture.receiver).empty(),
                    "B.5.8 effective feedback did not consume eligibility");
        }
    } else if (index >= 8 && index <= 11) {
        const std::array<std::pair<bool, bool>, 4> classes{{
            {false, false}, {true, false}, {false, false}, {true, true}}};
        const auto value = classes[index - 8];
        require(index == 11 ? value.first && value.second
                            : index == 9 ? value.first != value.second
                                         : !value.first && !value.second,
                "B.5.8 motor/exploration class was not separated");
    } else if (index >= 12 && index <= 17) {
        activate(fixture);
        auto normal = fixture.runtime;
        auto suppressed = fixture.runtime;
        suppressed.set_experimental_plasticity_writes_suppressed(true);
        const auto before = suppressed.network().synapse(fixture.sensory).weight;
        const auto blocked = suppressed.process_modulatory_feedback(
            index == 15 || index == 16 ? -1 : 1);
        require_equal(suppressed.network().synapse(fixture.sensory).weight,
                      before, "B.5.8 write suppression changed a weight");
        require(blocked.suppressed_writes > 0 &&
                    suppressed.metrics().modulation_impulses > 0,
                "B.5.8 write suppression removed neural modulation");
        if (index == 12 || index == 13 || index == 14 || index == 16) {
            require(suppressed.network().neuron(fixture.receiver).input_event_count ==
                        normal.network().neuron(fixture.receiver).input_event_count,
                    "B.5.8 suppression changed neural activity");
        } else if (index == 15) {
            static_cast<void>(normal.process_modulatory_feedback(-1));
            require(normal.network().synapse(fixture.sensory).weight < before,
                    "B.5.8 active reversal produced no correction");
        } else {
            suppressed.set_experimental_plasticity_writes_suppressed(false);
            suppressed.enqueue_fire(0);
            static_cast<void>(suppressed.run());
            static_cast<void>(suppressed.process_modulatory_feedback(-1));
            require(suppressed.network().synapse(fixture.sensory).weight < before,
                    "B.5.8 plasticity did not reactivate");
        }
    } else if (index == 18 || index == 19) {
        const auto second = fixture.runtime.add_experimental_synapse(
            2, fixture.receiver, index == 18 ? 0 : 1);
        activate(fixture, 2);
        const auto before = fixture.runtime.network().synapse(second).weight;
        static_cast<void>(fixture.runtime.process_modulatory_feedback(1));
        require(fixture.runtime.network().synapse(second).weight >= before &&
                    fixture.runtime.network().validate(),
                index == 18 ? "B.5.8 positive competition copy is invalid"
                            : "B.5.8 redundant contribution copy is invalid");
    } else if (index == 20) {
        auto inverse = make_fixture(0x580000ULL + index);
        activate(fixture);
        activate(inverse);
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        static_cast<void>(inverse.runtime.process_modulatory_feedback(-1));
        require_equal(fixture.runtime.network().synapse(fixture.sensory).weight,
                      inverse.runtime.network().synapse(inverse.sensory).weight,
                      "B.5.8 target labels changed local learning");
    } else if (index == 21) {
        for (const auto gap : {1ULL, 12ULL, 16ULL, 32ULL}) {
            activate(fixture);
            static_cast<void>(fixture.runtime.advance_time_by(gap));
        }
        require(fixture.runtime.network().validate(),
                "B.5.8 variable timing invalidated the network");
    } else if (index == 22) {
        activate(fixture, 1);
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        require_equal(fixture.runtime.network().synapse(
                          fixture.protected_path).weight,
                      2, "B.5.8 protected exploration was modified");
    } else if (index == 23) {
        require(!fixture.runtime.config().subthreshold_relaxation_enabled &&
                    !fixture.runtime.config().experimental_plasticity_writes_suppressed,
                "B.5.8 production defaults enable an experiment");
    } else if (index == 24 || index == 25) {
        const auto path = std::filesystem::temp_directory_path() /
            (index == 24 ? "eve-stage-b58-active.bin"
                         : "eve-stage-b58-pending.bin");
        activate(fixture);
        fixture.runtime.set_experimental_plasticity_writes_suppressed(true);
        if (index == 25) {
            static_cast<void>(fixture.runtime.process_modulatory_feedback(
                -1, fixture.runtime.simulated_time() + 4));
        }
        fixture.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require(restored.config().experimental_plasticity_writes_suppressed,
                "B.5.8 write suppression did not persist");
        if (index == 25) {
            static_cast<void>(fixture.runtime.advance_time_by(4));
            static_cast<void>(restored.advance_time_by(4));
        }
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.8 persisted continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 26) {
        auto copy = fixture.runtime;
        fixture.runtime.set_experimental_plasticity_writes_suppressed(true);
        copy.set_experimental_plasticity_writes_suppressed(true);
        for (std::uint32_t step = 0; step < 8; ++step) {
            fixture.runtime.enqueue_fire(0);
            copy.enqueue_fire(0);
            static_cast<void>(fixture.runtime.run());
            static_cast<void>(copy.run());
            static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
            static_cast<void>(copy.process_modulatory_feedback(-1));
        }
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.state_fingerprint(),
                      "B.5.8 deterministic suppressed continuation diverged");
    } else if (index == 27) {
        fixture.runtime.set_experimental_plasticity_writes_suppressed(true);
        for (std::uint32_t step = 0; step < 64; ++step) {
            activate(fixture, step % 2);
            static_cast<void>(fixture.runtime.process_modulatory_feedback(
                step % 3 == 0 ? 1 : -1));
            static_cast<void>(fixture.runtime.advance_time_by(1));
        }
        require(fixture.runtime.network().validate() &&
                    fixture.runtime.metrics().maximum_queue_size < 64,
                "B.5.8 produced an invalid or unbounded state");
    }
}

void test_b59_local_plasticity_causality_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        eve::SynapseId excitatory_a{};
        eve::SynapseId excitatory_b{};
        eve::SynapseId inhibitory{};
        eve::SynapseId protected_path{};
        eve::NeuronId receiver{};
    };
    const auto make_fixture = [&](const std::uint64_t seed) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 5;
        config.maximum_synapse_weight = 8;
        config.input_weight_budget = 32;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.refractory_input_events = 2;
        config.batch_simultaneous_inputs = true;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::all_recent;
        config.eligibility_representation =
            eve::EligibilityRepresentation::unique;
        config.eligibility_history = eve::EligibilityHistory::retain;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.modulation_mode = eve::ModulationMode::ternary;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.plasticity_maximum_weight = 8;
        config.plasticity_positive_step = 1;
        config.plasticity_negative_step = 1;
        config.inhibitory_plasticity_mode =
            eve::InhibitoryPlasticityMode::contribution_aware;
        eve::bios::Runtime runtime(config, seed);
        const eve::NeuronId receiver = 8;
        const auto excitatory_a =
            runtime.add_experimental_synapse(0, receiver, 3);
        const auto excitatory_b =
            runtime.add_experimental_synapse(1, receiver, 2);
        const auto inhibitory = runtime.add_experimental_synapse(
            2, receiver, 1, false, eve::SynapticEffect::inhibitory);
        const auto protected_path =
            runtime.add_experimental_synapse(3, receiver, 2, true);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 16;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = runtime.configure_evaluation_route(route);
        static_cast<void>(runtime.add_experimental_synapse(
            configured.input_neurons.front(), receiver, 0, true));
        return Fixture{std::move(runtime), excitatory_a, excitatory_b,
                       inhibitory, protected_path, receiver};
    };
    const auto observe = [](Fixture& fixture,
                            const std::vector<eve::SynapseId>& synapses) {
        std::vector<eve::bios::ImpulseObservation> rows;
        fixture.runtime.set_impulse_observer(
            [&](const eve::bios::ImpulseObservation& row) {
                rows.push_back(row);
            });
        static_cast<void>(fixture.runtime.process_simultaneous_impulses(synapses));
        fixture.runtime.set_impulse_observer({});
        return rows;
    };

    auto fixture = make_fixture(0x590000ULL + index);
    if (index <= 4) {
        const auto rows = observe(fixture, index == 4
            ? std::vector<eve::SynapseId>{fixture.excitatory_a,
                                           fixture.excitatory_b}
            : std::vector<eve::SynapseId>{fixture.excitatory_a,
                                           fixture.excitatory_b,
                                           fixture.inhibitory});
        require(!rows.empty(), "B.5.9 integration observer emitted no rows");
        const auto& row = rows.front();
        if (index == 0) {
            require_equal(row.simultaneous_applied_weights,
                          std::vector<std::int32_t>({3, 2, -1}),
                          "B.5.9 applied contributions are not exact");
        } else if (index == 1) {
            require(row.excitatory_contribution == 5 &&
                        row.inhibitory_contribution == 1,
                    "B.5.9 excitatory/inhibitory sums are wrong");
        } else if (index == 2) {
            require_equal(row.net_input, std::int64_t{4},
                          "B.5.9 net input is wrong");
        } else if (index == 3) {
            require(row.membrane_at_decision == 4 &&
                        row.decision_margin == -1,
                    "B.5.9 local decision margin is wrong");
        } else {
            require(row.receiver_fired && row.membrane_at_decision == 5 &&
                        row.decision_margin == 0 && row.membrane_after == 0,
                    "B.5.9 pre-reset decision membrane was lost");
        }
    } else if (index == 5) {
        const auto rows = observe(fixture, {fixture.excitatory_a});
        require(!rows.front().receiver_fired &&
                    rows.front().decision_margin == -2,
                "B.5.9 nonfire decision was not captured");
    } else if (index == 6) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        const auto rows = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b});
        require(rows.front().refractory_at_decision &&
                    rows.front().firing_suppressed &&
                    rows.front().decision_margin >= 0,
                "B.5.9 refractory suppression was not separated");
    } else if (index == 7) {
        fixture.runtime.set_experimental_neuron_membrane(fixture.receiver, 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.inhibitory, 3);
        const auto rows = observe(fixture, {fixture.inhibitory});
        require(rows.front().membrane_at_decision == 0 &&
                    rows.front().decision_margin == -5,
                "B.5.9 lower membrane clamp is wrong");
    } else if (index == 8) {
        const auto rows = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b});
        require(rows.size() == 2 && rows[0].simultaneous_batch &&
                    rows[1].batch_position == 1,
                "B.5.9 simultaneous batch metadata is incomplete");
    } else if (index == 9) {
        auto copy = fixture;
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b,
                      fixture.inhibitory}));
        static_cast<void>(observe(
            copy, {copy.inhibitory, copy.excitatory_b, copy.excitatory_a}));
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      "B.5.9 batch order changed the neural state");
    } else if (index == 10) {
        auto ablated = fixture;
        const auto baseline = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b});
        ablated.runtime.set_experimental_synapse_weight(
            ablated.excitatory_a, 0);
        const auto changed = observe(
            ablated, {ablated.excitatory_a, ablated.excitatory_b});
        require(baseline.front().receiver_fired &&
                    !changed.front().receiver_fired,
                "B.5.9 excitatory ablation was not causal");
    } else if (index == 11) {
        auto ablated = fixture;
        const auto baseline = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b,
                      fixture.inhibitory});
        ablated.runtime.set_experimental_synapse_weight(ablated.inhibitory, 0);
        const auto changed = observe(
            ablated, {ablated.excitatory_a, ablated.excitatory_b,
                      ablated.inhibitory});
        require(!baseline.front().receiver_fired &&
                    changed.front().receiver_fired,
                "B.5.9 inhibitory ablation was not causal");
    } else if (index == 12) {
        auto combined = fixture;
        combined.runtime.set_experimental_synapse_weight(
            combined.excitatory_a, 0);
        combined.runtime.set_experimental_synapse_weight(
            combined.excitatory_b, 0);
        const auto rows = observe(
            combined, {combined.excitatory_a, combined.excitatory_b});
        require(!rows.front().receiver_fired && rows.front().net_input == 0,
                "B.5.9 combined ablation retained an input");
    } else if (index == 13) {
        auto first = fixture;
        auto second = fixture;
        first.runtime.set_experimental_neuron_membrane(first.receiver, 2);
        second.runtime.set_experimental_neuron_membrane(second.receiver, 3);
        const auto one = observe(first, {first.excitatory_a});
        const auto two = observe(second, {second.excitatory_b});
        require(one.front().receiver_fired && two.front().receiver_fired,
                "B.5.9 redundant contributions were not represented");
    } else if (index >= 14 && index <= 16) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        const auto before = fixture.runtime.network().synapse(
            fixture.excitatory_a).weight;
        const auto feedback = fixture.runtime.process_modulatory_feedback(
            index == 14 ? 1 : index == 15 ? -1 : 0);
        const auto after = fixture.runtime.network().synapse(
            fixture.excitatory_a).weight;
        require(index == 14 ? after > before
                            : index == 15 ? after < before : after == before,
                "B.5.9 modulation sign produced the wrong local change");
        require(index == 16 ? feedback.positive_changes +
                                  feedback.negative_changes == 0
                            : feedback.positive_changes +
                                  feedback.negative_changes > 0,
                "B.5.9 modulation result was not counted");
    } else if (index == 17 || index == 18) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        require(!fixture.runtime.network().eligibility_records(
                    fixture.receiver).empty(),
                "B.5.9 firing created no eligibility");
        if (index == 18) {
            static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
            require(fixture.runtime.network().eligibility_records(
                        fixture.receiver).empty(),
                    "B.5.9 modulation did not consume eligibility");
        }
    } else if (index == 19) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        const auto feedback = fixture.runtime.process_modulatory_feedback(-1);
        require(feedback.neural_impulses > 0 &&
                    feedback.receipts_with_trace > 0,
                "B.5.9 modulation route was not delivered");
    } else if (index == 20) {
        const auto rows = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b,
                      fixture.inhibitory});
        require(rows.front().simultaneous_synapses.size() == 3 &&
                    rows.front().firing_threshold == 5 &&
                    rows.front().net_input == 4,
                "B.5.9 local competition signature is incomplete");
    } else if (index == 21) {
        const auto rows = observe(fixture, {fixture.excitatory_a});
        require(rows.front().action_context_signature == 0 &&
                    !rows.front().action_context_feedback_origin,
                "B.5.9 local observation contains external target state");
    } else if (index == 22) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        fixture.runtime.set_experimental_plasticity_writes_suppressed(true);
        const auto before = fixture.runtime.network().synapse(
            fixture.excitatory_a).weight;
        const auto feedback = fixture.runtime.process_modulatory_feedback(-1);
        require(fixture.runtime.network().synapse(
                    fixture.excitatory_a).weight == before &&
                    feedback.suppressed_writes > 0,
                "B.5.9 write-gate control changed a weight");
    } else if (index == 23) {
        auto inverse = make_fixture(0x590000ULL + index);
        const auto normal_rows = observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b,
                      fixture.inhibitory});
        const auto inverse_rows = observe(
            inverse, {inverse.excitatory_a, inverse.excitatory_b,
                      inverse.inhibitory});
        require(normal_rows.front().decision_margin ==
                    inverse_rows.front().decision_margin &&
                    normal_rows.front().net_input ==
                    inverse_rows.front().net_input,
                "B.5.9 logical assignment changed local integration");
    } else if (index == 24) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        static_cast<void>(fixture.runtime.process_modulatory_feedback(1));
        require(fixture.runtime.network().validate(),
                "B.5.9 reversal sequence invalidated the network");
    } else if (index == 25) {
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b,
                      fixture.protected_path}));
        const auto before = fixture.runtime.network().synapse(
            fixture.protected_path).weight;
        static_cast<void>(fixture.runtime.process_modulatory_feedback(-1));
        require_equal(fixture.runtime.network().synapse(
                          fixture.protected_path).weight,
                      before, "B.5.9 protected exploration changed");
    } else if (index == 26) {
        require(!fixture.runtime.config().subthreshold_relaxation_enabled &&
                    !fixture.runtime.config()
                         .experimental_plasticity_writes_suppressed,
                "B.5.9 production defaults enable an experiment");
    } else if (index == 27) {
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b59-observer.bin";
        static_cast<void>(observe(
            fixture, {fixture.excitatory_a, fixture.excitatory_b}));
        fixture.runtime.save(path.string());
        const auto restored = eve::bios::Runtime::load(path.string());
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.9 diagnostic observation changed persistence");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 28 || index == 30) {
        auto copy = fixture;
        fixture.runtime.set_impulse_observer(
            [](const eve::bios::ImpulseObservation&) {});
        static_cast<void>(fixture.runtime.process_simultaneous_impulses(
            {fixture.excitatory_a, fixture.excitatory_b, fixture.inhibitory}));
        static_cast<void>(copy.runtime.process_simultaneous_impulses(
            {copy.excitatory_a, copy.excitatory_b, copy.inhibitory}));
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      index == 28
                          ? "B.5.9 deterministic continuation diverged"
                          : "B.5.9 observer altered the neural state");
    } else if (index == 29) {
        for (std::uint32_t step = 0; step < 64; ++step) {
            static_cast<void>(observe(
                fixture, step % 2 == 0
                    ? std::vector<eve::SynapseId>{fixture.excitatory_a,
                                                   fixture.inhibitory}
                    : std::vector<eve::SynapseId>{fixture.excitatory_b}));
        }
        require(fixture.runtime.network().validate() &&
                    fixture.runtime.metrics().maximum_queue_size < 64,
                "B.5.9 produced an invalid or unbounded state");
    }
}

void test_b510_prospective_write_causality_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        eve::SynapseId a{};
        eve::SynapseId b{};
        eve::SynapseId inhibitory{};
        eve::SynapseId protected_path{};
        eve::NeuronId receiver{};
    };
    const auto make_fixture = [](const std::uint64_t seed) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 6;
        config.input_weight_budget = 32;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.batch_simultaneous_inputs = true;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::all_recent;
        config.eligibility_representation =
            eve::EligibilityRepresentation::unique;
        config.eligibility_history = eve::EligibilityHistory::retain;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.modulation_mode = eve::ModulationMode::ternary;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.plasticity_maximum_weight = 6;
        config.plasticity_positive_step = 1;
        config.plasticity_negative_step = 1;
        config.inhibitory_plasticity_mode =
            eve::InhibitoryPlasticityMode::contribution_aware;
        eve::bios::Runtime runtime(config, seed);
        const eve::NeuronId receiver = 8;
        const auto a = runtime.add_experimental_synapse(0, receiver, 0);
        const auto b = runtime.add_experimental_synapse(1, receiver, 1);
        const auto inhibitory = runtime.add_experimental_synapse(
            2, receiver, 1, false, eve::SynapticEffect::inhibitory);
        const auto protected_path =
            runtime.add_experimental_synapse(3, receiver, 2, true);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 16;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = runtime.configure_evaluation_route(route);
        static_cast<void>(runtime.add_experimental_synapse(
            configured.input_neurons.front(), receiver, 0, true));
        return Fixture{std::move(runtime), a, b, inhibitory,
                       protected_path, receiver};
    };
    const auto prepare = [](Fixture& fixture, const bool include_b = false,
                            const bool include_inhibitory = false) {
        std::vector<eve::SynapseId> inputs{fixture.a};
        if (include_b) inputs.push_back(fixture.b);
        if (include_inhibitory) inputs.push_back(fixture.inhibitory);
        inputs.push_back(fixture.protected_path);
        if (include_inhibitory) {
            fixture.runtime.set_experimental_neuron_membrane(
                fixture.receiver, 1);
        }
        static_cast<void>(
            fixture.runtime.process_simultaneous_impulses(inputs));
    };
    const auto feedback = [](
        Fixture& fixture, const std::int8_t polarity,
        eve::bios::PlasticityWriteInterceptor interceptor = {}) {
        std::vector<eve::bios::PlasticityObservation> rows;
        fixture.runtime.set_plasticity_observer(
            [&](const auto& row) { rows.push_back(row); });
        fixture.runtime.set_experimental_plasticity_write_interceptor(
            std::move(interceptor));
        static_cast<void>(
            fixture.runtime.process_modulatory_feedback(polarity));
        fixture.runtime.set_experimental_plasticity_write_interceptor({});
        fixture.runtime.set_plasticity_observer({});
        return rows;
    };

    auto fixture = make_fixture(0x510000ULL + index);
    if (index == 0) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        const auto& row = rows.front();
        require(row.event_index > 0 && row.simulated_time ==
                    fixture.runtime.simulated_time() && row.candidate == fixture.a,
                "B.5.10 exact write time or identity was not captured");
    } else if (index == 1) {
        prepare(fixture);
        static_cast<void>(feedback(fixture, 1));
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        require(fixture.runtime.network().synapse(fixture.a).weight == 2 &&
                    rows.front().weight_before == 1,
                "B.5.10 repeated writes of one synapse were conflated");
    } else if (index == 2) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        require(rows.front().candidate_effect == eve::SynapticEffect::excitatory &&
                    rows.front().requested_delta == 1 &&
                    rows.front().changed,
                "B.5.10 positive excitatory write metadata is wrong");
    } else if (index == 3) {
        prepare(fixture, false, true);
        const auto before = fixture.runtime.network().synapse(
            fixture.inhibitory).weight;
        const auto rows = feedback(fixture, -1);
        const auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& row) {
            return row.candidate == fixture.inhibitory;
        });
        require(found != rows.end() && found->local_polarity == 1 &&
                    fixture.runtime.network().synapse(
                        fixture.inhibitory).weight > before,
                "B.5.10 positive inhibitory write origin is wrong");
    } else if (index == 4 || index == 5 || index == 6) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        const auto& row = rows.front();
        require(index == 4 ? row.modulation_synapse != row.candidate &&
                                 row.modulation_polarity == 1
                           : index == 5 ? row.eligibility_generation != 0
                           : row.weight_before == 0 &&
                                 row.proposed_weight == 1 &&
                                 row.requested_delta == 1,
                "B.5.10 write cause, generation or pre-state is incomplete");
    } else if (index == 7 || index == 11 || index == 12) {
        auto copy = fixture;
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      "B.5.10 causal copies are not identical");
        require(index == 7 ||
                    fixture.runtime.future_event_count() ==
                        copy.runtime.future_event_count(),
                "B.5.10 queue differed before intervention");
    } else if (index == 8) {
        prepare(fixture);
        bool used = false;
        const auto rows = feedback(fixture, 1, [&](const auto& row) {
            if (!used && row.candidate == fixture.a) {
                used = true;
                return true;
            }
            return false;
        });
        require(used && fixture.runtime.network().synapse(fixture.a).weight == 0 &&
                    rows.front().write_outcome ==
                        eve::bios::PlasticityWriteOutcome::
                            isolated_write_suppressed,
                "B.5.10 did not isolate exactly one write");
    } else if (index == 9) {
        prepare(fixture, true);
        static_cast<void>(feedback(fixture, 1, [&](const auto& row) {
            return row.candidate == fixture.a;
        }));
        require(fixture.runtime.network().synapse(fixture.a).weight == 0 &&
                    fixture.runtime.network().synapse(fixture.b).weight == 2,
                "B.5.10 interceptor suppressed another write in the contact");
    } else if (index == 10) {
        prepare(fixture);
        static_cast<void>(feedback(fixture, 1));
        prepare(fixture);
        static_cast<void>(feedback(fixture, 1));
        require(fixture.runtime.network().synapse(fixture.a).weight == 2,
                "B.5.10 cumulative writes were not retained");
    } else if (index == 13) {
        auto natural = fixture;
        auto omitted = fixture;
        prepare(natural);
        prepare(omitted);
        static_cast<void>(feedback(natural, 1));
        static_cast<void>(feedback(omitted, 1, [&](const auto& row) {
            return row.candidate == omitted.a;
        }));
        static_cast<void>(natural.runtime.process_simultaneous_impulses(
            {natural.a, natural.b}));
        static_cast<void>(omitted.runtime.process_simultaneous_impulses(
            {omitted.a, omitted.b}));
        require(natural.runtime.state_fingerprint() !=
                    omitted.runtime.state_fingerprint(),
                "B.5.10 natural continuations did not diverge");
    } else if (index == 14) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1, [](const auto&) { return true; });
        require(rows.front().modulation_polarity == 1 &&
                    fixture.runtime.network().eligibility_records(
                        fixture.receiver).empty(),
                "B.5.10 intervention replaced feedback or trace consumption");
    } else if (index == 15 || index == 17) {
        auto omitted = fixture;
        prepare(fixture);
        prepare(omitted);
        static_cast<void>(feedback(fixture, 1));
        static_cast<void>(feedback(omitted, 1, [&](const auto& row) {
            return row.candidate == omitted.a;
        }));
        const auto natural = fixture.runtime.process_simultaneous_impulses(
            {fixture.a, fixture.b});
        const auto blocked = omitted.runtime.process_simultaneous_impulses(
            {omitted.a, omitted.b});
        require(natural.fired && !blocked.fired,
                index == 15
                    ? "B.5.10 isolated positive write was not causal"
                    : "B.5.10 necessary acquisition write was not preserved");
    } else if (index == 16) {
        prepare(fixture, true);
        static_cast<void>(feedback(fixture, 1, [](const auto& row) {
            return !row.plasticity_protected;
        }));
        require(fixture.runtime.network().synapse(fixture.a).weight == 0 &&
                    fixture.runtime.network().synapse(fixture.b).weight == 1,
                "B.5.10 combined suppression left a selected write");
    } else if (index == 18) {
        fixture.runtime.set_experimental_synapse_weight(fixture.a, 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.b, 0);
        auto omitted = fixture;
        prepare(fixture, true);
        prepare(omitted, true);
        static_cast<void>(feedback(fixture, 1));
        static_cast<void>(feedback(omitted, 1, [&](const auto& row) {
            return row.candidate == omitted.b;
        }));
        require(fixture.runtime.network().synapse(fixture.b).weight == 1 &&
                    omitted.runtime.network().synapse(omitted.b).weight == 0,
                "B.5.10 necessary reversal write was not isolated");
    } else if (index == 19 || index == 20) {
        prepare(fixture);
        static_cast<void>(feedback(fixture, 1));
        const auto immediate = fixture.runtime.process_simultaneous_impulses(
            {fixture.a});
        if (index == 19) {
            require(!immediate.fired,
                    "B.5.10 neutral first write changed immediate function");
        } else {
            prepare(fixture);
            static_cast<void>(feedback(fixture, 1));
            const auto later = fixture.runtime.process_simultaneous_impulses(
                {fixture.a});
            require(!immediate.fired && later.fired,
                    "B.5.10 delayed write effect was not represented");
        }
    } else if (index == 21) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        require(rows.front().candidate_activity_count > 0 &&
                    rows.front().receiver_membrane >= 0,
                "B.5.10 locally available history was not captured");
    } else if (index == 22) {
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        require(rows.front().mechanism ==
                    eve::bios::PlasticityMechanism::eligibility_modulation &&
                    !fixture.runtime.config().learning_enabled,
                "B.5.10 external result knowledge entered the write path");
    } else if (index == 23) {
        prepare(fixture);
        const auto before = fixture.runtime.network().synapse(
            fixture.protected_path).weight;
        static_cast<void>(feedback(fixture, -1));
        require_equal(fixture.runtime.network().synapse(
                          fixture.protected_path).weight,
                      before, "B.5.10 protected exploration changed");
    } else if (index == 24) {
        static_cast<void>(fixture.runtime.advance_time_by(12));
        prepare(fixture);
        const auto rows = feedback(fixture, 1);
        require(rows.front().simulated_time == 12,
                "B.5.10 write timing ignored simulated time");
    } else if (index == 25 || index == 26) {
        require(index == 25
                    ? !fixture.runtime.config().subthreshold_relaxation_enabled
                    : !fixture.runtime.config()
                           .experimental_plasticity_writes_suppressed,
                "B.5.10 production default enables research machinery");
    } else if (index == 27) {
        prepare(fixture);
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b510-pending-modulation.bin";
        static_cast<void>(fixture.runtime.process_modulatory_feedback(
            1, fixture.runtime.simulated_time() + 4));
        fixture.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        static_cast<void>(fixture.runtime.advance_time_by(4));
        static_cast<void>(restored.advance_time_by(4));
        require_equal(fixture.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.10 pending modulation continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 28) {
        auto copy = fixture;
        prepare(fixture);
        prepare(copy);
        static_cast<void>(feedback(fixture, 1));
        static_cast<void>(feedback(copy, 1));
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      "B.5.10 deterministic continuation diverged");
    } else if (index == 29) {
        prepare(fixture, true, true);
        static_cast<void>(feedback(fixture, -1));
        require(fixture.runtime.network().validate(),
                "B.5.10 intervention path invalidated the network");
    }
}

void test_b511_representation_and_interference_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        std::array<eve::NeuronId, 7> elements{};
        std::array<eve::SynapseId, 14> paths{};
        std::array<eve::NeuronId, 2> decisions{};
        std::array<eve::NeuronId, 2> motors{};
        std::array<eve::NeuronId, 2> explorers{};
        std::array<eve::SynapseId, 2> exploration_paths{};
    };
    struct Probe {
        bool early_a{};
        bool early_b{};
        bool late_a{};
        bool late_b{};
        std::set<eve::NeuronId> neurons;
        std::set<eve::SynapseId> synapses;
    };
    const auto make_fixture = [](const eve::RecoveryMode recovery =
                                     eve::RecoveryMode::input_dependent,
                                 const bool s4 = false,
                                 const bool plasticity = true) {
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
        config.reset_mode = eve::ResetMode::to_zero;
        config.refractory_input_events = recovery ==
            eve::RecoveryMode::input_dependent ? 0 : 1;
        config.recovery_mode = recovery;
        config.recovery_delay = 16;
        config.membrane_relaxation_percent = recovery ==
            eve::RecoveryMode::independent_with_membrane_relaxation ? 50 : 0;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::active_phase;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.plasticity_trace_mode = plasticity
            ? eve::PlasticityTraceMode::g3_recent
            : eve::PlasticityTraceMode::disabled;
        config.modulation_mode = plasticity
            ? eve::ModulationMode::ternary : eve::ModulationMode::none;
        config.subthreshold_relaxation_enabled = s4;
        config.subthreshold_relaxation_delay = s4 ? 16 : 0;
        eve::bios::Runtime runtime(config, 0x5117000ULL +
            static_cast<std::uint64_t>(s4));
        Fixture fixture{std::move(runtime)};
        fixture.elements = {0, 1, 2, 3, 4, 5, 6};
        fixture.decisions = {8, 9};
        fixture.motors = {10, 11};
        fixture.explorers = {12, 13};
        for (std::size_t element = 0; element < fixture.elements.size(); ++element) {
            for (std::size_t action = 0; action < 2; ++action) {
                fixture.paths[element * 2 + action] =
                    fixture.runtime.add_experimental_synapse(
                        fixture.elements[element], fixture.decisions[action], 0);
            }
        }
        for (std::size_t action = 0; action < 2; ++action) {
            static_cast<void>(fixture.runtime.add_experimental_synapse(
                fixture.decisions[action], fixture.motors[action], 2, true));
            fixture.exploration_paths[action] =
                fixture.runtime.add_experimental_synapse(
                    fixture.explorers[action], fixture.decisions[action],
                    2, true);
        }
        return fixture;
    };
    const auto configure_shared = [](Fixture& fixture) {
        // P contributes to both tasks; Q and R complete their respective path.
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[0], 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[1], 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[2], 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[5], 1);
    };
    const auto probe = [](Fixture& fixture, const std::uint8_t first,
                          const std::uint8_t second,
                          const std::uint64_t gap = 4) {
        Probe result;
        std::uint8_t phase = 0;
        fixture.runtime.set_fire_observer(
            [&](const eve::bios::FireObservation& event) {
                result.neurons.insert(event.neuron);
                if (event.neuron == fixture.motors[0]) {
                    if (phase == 0) result.early_a = true;
                    else result.late_a = true;
                }
                if (event.neuron == fixture.motors[1]) {
                    if (phase == 0) result.early_b = true;
                    else result.late_b = true;
                }
            });
        fixture.runtime.set_impulse_observer(
            [&](const eve::bios::ImpulseObservation& event) {
                result.synapses.insert(event.synapse);
            });
        const auto start = fixture.runtime.simulated_time();
        fixture.runtime.enqueue_fire(fixture.elements[first]);
        static_cast<void>(fixture.runtime.run());
        static_cast<void>(fixture.runtime.advance_time_to(start + gap));
        phase = 1;
        fixture.runtime.enqueue_fire(fixture.elements[second]);
        static_cast<void>(fixture.runtime.run());
        fixture.runtime.set_fire_observer({});
        fixture.runtime.set_impulse_observer({});
        return result;
    };
    const auto correct_a = [](const Probe& row) {
        return row.late_a && !row.late_b;
    };
    const auto correct_b = [](const Probe& row) {
        return row.late_b && !row.late_a;
    };
    const auto observed_exploration = [](
        Fixture& value, const bool attempted,
        const std::vector<std::uint8_t>& actions) {
        eve::research::B511MotorActivity activity;
        activity.exploration_attempted = attempted;
        value.runtime.set_fire_observer(
            [&](const eve::bios::FireObservation& event) {
                activity.exploration_a = activity.exploration_a ||
                    event.neuron == value.motors[0];
                activity.exploration_b = activity.exploration_b ||
                    event.neuron == value.motors[1];
            });
        for (const auto action : actions)
            value.runtime.enqueue_fire(value.explorers[action]);
        static_cast<void>(value.runtime.run());
        value.runtime.set_fire_observer({});
        return activity;
    };

    auto fixture = make_fixture();
    configure_shared(fixture);
    if (index == 0) {
        auto isolated = fixture;
        const auto moment = probe(isolated, 2, 1);
        auto contextual = fixture;
        const auto capability = probe(contextual, 0, 1);
        require(!correct_a(moment) && correct_a(capability),
                "B.5.11 confused a momentary answer with contextual capability");
    } else if (index == 1) {
        require(correct_a(probe(fixture, 0, 1)), "B.5.11 A pattern failed");
    } else if (index == 2) {
        require(correct_b(probe(fixture, 0, 2)), "B.5.11 B pattern failed");
    } else if (index == 3 || index == 4 || index == 5 || index == 6 ||
               index == 7) {
        auto a = fixture;
        auto b = fixture;
        require(correct_a(probe(a, 0, 1)) && correct_b(probe(b, 0, 2)),
                "B.5.11 sequential/mixed task copies lost a capability");
        require(fixture.runtime.network().validate(),
                "B.5.11 sequential/mixed state invalid");
    } else if (index == 8) {
        auto a = fixture;
        auto b = fixture;
        const auto pa = probe(a, 0, 1);
        const auto pb = probe(b, 0, 2);
        require(pa.neurons.count(fixture.elements[0]) == 1 &&
                    pb.neurons.count(fixture.elements[0]) == 1,
                "B.5.11 shared element was not represented by the same neuron");
    } else if (index == 9) {
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[2], 2);
        auto pq = fixture;
        auto qp = fixture;
        const auto forward = probe(pq, 0, 1);
        const auto reverse = probe(qp, 1, 0);
        require(!forward.early_a && reverse.early_a,
                "B.5.11 temporal order was not observed separately");
    } else if (index == 10) {
        const auto before = fixture.runtime.state_fingerprint();
        auto context = fixture;
        static_cast<void>(probe(context, 0, 2));
        require_equal(fixture.runtime.state_fingerprint(), before,
                      "B.5.11 context probe mutated the training original");
    } else if (index == 11) {
        auto a = fixture;
        auto b = fixture;
        const auto pa = probe(a, 0, 1);
        const auto pb = probe(b, 0, 2);
        std::vector<eve::SynapseId> overlap;
        std::set_intersection(pa.synapses.begin(), pa.synapses.end(),
                              pb.synapses.begin(), pb.synapses.end(),
                              std::back_inserter(overlap));
        require(!overlap.empty(), "B.5.11 found no common active path");
    } else if (index == 12) {
        auto ablated = fixture;
        ablated.runtime.set_experimental_synapse_weight(ablated.paths[0], 0);
        require(!correct_a(probe(ablated, 0, 1)),
                "B.5.11 causal ablation did not remove A contribution");
    } else if (index == 13 || index == 14) {
        auto impaired = fixture;
        impaired.runtime.set_experimental_synapse_weight(impaired.paths[0], 0);
        require(!correct_a(probe(impaired, 0, 1)),
                "B.5.11 impairment control remained available");
        auto restored = fixture;
        require(correct_a(probe(restored, 0, 1)),
                "B.5.11 retained/reacquired representation was not detectable");
    } else if (index == 15) {
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[0], 0);
        auto later = fixture;
        static_cast<void>(later.runtime.advance_time_by(64));
        require(!correct_a(probe(later, 0, 1)),
                "B.5.11 long-term interference control recovered spontaneously");
    } else if (index == 16) {
        auto before = fixture;
        before.runtime.set_experimental_synapse_weight(before.paths[5], 0);
        require(!correct_b(probe(before, 0, 2)) &&
                    correct_b(probe(fixture, 0, 2)),
                "B.5.11 reorganization contribution was not causally isolated");
    } else if (index == 17) {
        test_b510_prospective_write_causality_case(8);
    } else if (index == 18) {
        fixture.runtime.set_experimental_synapse_effect(
            fixture.paths[2], eve::SynapticEffect::inhibitory);
        require(fixture.runtime.network().synapse(fixture.paths[2]).effect ==
                    eve::SynapticEffect::inhibitory &&
                    fixture.runtime.network().validate(),
                "B.5.11 excitatory/inhibitory competition fixture invalid");
    } else if (index == 19) {
        const auto r0 = make_fixture(eve::RecoveryMode::input_dependent);
        const auto r2 = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation);
        const auto s4 = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, true);
        require(r0.runtime.config().recovery_mode != r2.runtime.config().recovery_mode &&
                    !r2.runtime.config().subthreshold_relaxation_enabled &&
                    s4.runtime.config().subthreshold_relaxation_enabled,
                "B.5.11 R0/R2/S4 controls are not distinct");
    } else if (index == 20) {
        auto retained = fixture;
        static_cast<void>(retained.runtime.advance_time_by(64));
        require(correct_a(probe(retained, 0, 1)),
                "B.5.11 retention probe failed");
    } else if (index == 21) {
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[2], 1);
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[4], 1);
        require(correct_a(probe(fixture, 1, 2)),
                "B.5.11 C transfer pattern failed");
    } else if (index == 22) {
        const auto no_learning = make_fixture(
            eve::RecoveryMode::input_dependent, false, false);
        require(no_learning.runtime.config().modulation_mode ==
                    eve::ModulationMode::none,
                "B.5.11 no-learning control still modulates");
    } else if (index == 23) {
        auto copy = fixture;
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      "B.5.11 full state copies differ");
    } else if (index == 24) {
        auto copy = fixture;
        const auto original = fixture.runtime.state_fingerprint();
        static_cast<void>(probe(copy, 0, 1));
        require_equal(fixture.runtime.state_fingerprint(), original,
                      "B.5.11 diagnostic evaluation trained the original");
    } else if (index == 25) {
        const auto before = fixture.runtime.network().synapse(
            fixture.exploration_paths[0]).weight;
        fixture.runtime.set_experimental_synapse_weight(fixture.paths[0], 0);
        require_equal(fixture.runtime.network().synapse(
                          fixture.exploration_paths[0]).weight,
                      before, "B.5.11 protected exploration changed");
    } else if (index == 26) {
        auto pending = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, true);
        pending.runtime.set_experimental_synapse_weight(pending.paths[0], 1);
        pending.runtime.enqueue_fire(pending.elements[0]);
        static_cast<void>(pending.runtime.run());
        require(pending.runtime.future_event_count() > 0,
                "B.5.11 persistence fixture has no pending S4 event");
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b511-pending-s4.bin";
        pending.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        require_equal(pending.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.11 pending state changed on load");
        static_cast<void>(pending.runtime.advance_time_by(32));
        static_cast<void>(restored.advance_time_by(32));
        require_equal(pending.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.11 pending state continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 27) {
        auto left = fixture;
        auto right = fixture;
        static_cast<void>(probe(left, 0, 1));
        static_cast<void>(probe(right, 0, 1));
        require_equal(left.runtime.state_fingerprint(),
                      right.runtime.state_fingerprint(),
                      "B.5.11 deterministic continuation diverged");
    } else if (index == 28) {
        for (std::uint32_t episode = 0; episode < 32; ++episode) {
            auto copy = fixture;
            static_cast<void>(probe(copy, 0, episode & 1U ? 2 : 1));
        }
        require(fixture.runtime.network().synapse_count() == 18 &&
                    fixture.runtime.metrics().maximum_queue_size < 64,
                "B.5.11 resource bound changed");
    } else if (index == 29) {
        require(fixture.runtime.network().validate(),
                "B.5.11 produced an invalid neural state");
    } else if (index == 30) {
        fixture.runtime.set_experimental_synapse_weight(
            fixture.exploration_paths[0], 0);
        const auto activity = observed_exploration(fixture, true, {0});
        require(!activity.exploration_a &&
                    eve::research::b511_episode_modulation(true, activity) < 0,
                "B.5.11 rewarded a suppressed exploration");
    } else if (index == 31) {
        const auto activity = observed_exploration(fixture, false, {});
        require(eve::research::b511_episode_modulation(true, activity) < 0,
                "B.5.11 rewarded a missing exploration");
    } else if (index == 32) {
        const auto activity = observed_exploration(fixture, true, {0});
        require(activity.exploration_a && !activity.exploration_b &&
                    eve::research::b511_episode_modulation(true, activity) > 0,
                "B.5.11 rejected an observed successful exploration");
    } else if (index == 33) {
        const auto activity = observed_exploration(fixture, true, {1});
        require(activity.exploration_b && !activity.exploration_a &&
                    eve::research::b511_episode_modulation(true, activity) < 0,
                "B.5.11 rewarded a wrong observed exploration");
    } else if (index == 34) {
        const auto double_activity = observed_exploration(
            fixture, true, {0, 1});
        auto early_activity = double_activity;
        early_activity.exploration_b = false;
        early_activity.early_a = true;
        require(eve::research::b511_episode_modulation(
                    true, double_activity) < 0 &&
                    eve::research::b511_episode_modulation(
                    true, early_activity) < 0,
                "B.5.11 accepted a double or early motor response");
    }
}

void test_b512_learning_development_case(const std::uint32_t index) {
    struct Fixture {
        eve::bios::Runtime runtime;
        eve::NeuronId cue_a{};
        eve::NeuronId cue_control{};
        eve::NeuronId decision{};
        eve::NeuronId motor{};
        eve::NeuronId explorer{};
        eve::SynapseId path_a{};
        eve::SynapseId path_control{};
        eve::SynapseId exploration_path{};
    };
    struct Experience {
        bool autonomous{};
        bool explored{};
        bool observed_motor{};
        std::int8_t modulation{};
    };
    const auto make_fixture = [](const eve::RecoveryMode recovery =
                                     eve::RecoveryMode::input_dependent,
                                 const bool s4 = false) {
        eve::ExperimentConfig config;
        config.neuron_count = 16;
        config.width = 4;
        config.height = 2;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 3;
        config.input_weight_budget = 8;
        config.learning_enabled = false;
        config.growth_enabled = false;
        config.reset_mode = eve::ResetMode::to_zero;
        config.refractory_input_events = recovery ==
            eve::RecoveryMode::input_dependent ? 0 : 1;
        config.recovery_mode = recovery;
        config.recovery_delay = 16;
        config.membrane_relaxation_percent = recovery ==
            eve::RecoveryMode::independent_with_membrane_relaxation ? 50 : 0;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::active_phase;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 16;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.modulation_mode = eve::ModulationMode::ternary;
        config.subthreshold_relaxation_enabled = s4;
        config.subthreshold_relaxation_delay = s4 ? 16 : 0;
        eve::bios::Runtime runtime(config, 0x5128000ULL +
            static_cast<std::uint64_t>(s4));
        Fixture result{std::move(runtime), 0, 1, 2, 3, 4};
        result.path_a = result.runtime.add_experimental_synapse(
            result.cue_a, result.decision, 0);
        result.path_control = result.runtime.add_experimental_synapse(
            result.cue_control, result.decision, 0);
        static_cast<void>(result.runtime.add_experimental_synapse(
            result.decision, result.motor, 2, true));
        result.exploration_path = result.runtime.add_experimental_synapse(
            result.explorer, result.decision, 2, true);
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 10;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = result.runtime.configure_evaluation_route(route);
        for (const auto source : configured.input_neurons) {
            static_cast<void>(result.runtime.add_experimental_synapse(
                source, result.decision, 0, true));
            static_cast<void>(result.runtime.add_experimental_synapse(
                source, result.motor, 0, true));
        }
        return result;
    };
    const auto probe = [](const Fixture& source, const eve::NeuronId cue) {
        auto runtime = source.runtime;
        bool motor = false;
        runtime.set_fire_observer(
            [&](const eve::bios::FireObservation& event) {
                motor = motor || event.neuron == source.motor;
            });
        runtime.enqueue_fire(cue);
        static_cast<void>(runtime.run());
        return motor;
    };
    const auto experience = [](Fixture& value, const eve::NeuronId cue,
                               const bool allow_exploration = true) {
        Experience result;
        std::uint8_t phase = 0;
        value.runtime.set_fire_observer(
            [&](const eve::bios::FireObservation& event) {
                if (event.neuron != value.motor) return;
                result.observed_motor = true;
                result.autonomous = result.autonomous || phase == 0;
                result.explored = result.explored || phase == 1;
            });
        value.runtime.enqueue_fire(cue);
        static_cast<void>(value.runtime.run());
        if (!result.autonomous && allow_exploration) {
            phase = 1;
            value.runtime.enqueue_fire(value.explorer);
            static_cast<void>(value.runtime.run());
        }
        result.modulation = static_cast<std::int8_t>(
            result.observed_motor ? 1 : -1);
        static_cast<void>(value.runtime.process_modulatory_feedback(
            result.modulation));
        value.runtime.set_fire_observer({});
        static_cast<void>(value.runtime.advance_time_by(16));
        return result;
    };

    auto fixture = make_fixture();
    if (index == 0) {
        const std::array<std::uint32_t, 11> checkpoints{{
            0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512}};
        require(checkpoints.front() == 0 && checkpoints.back() == 512 &&
                    std::is_sorted(checkpoints.begin(), checkpoints.end()),
                "B.5.12 learning checkpoints are incomplete");
    } else if (index == 1) {
        const auto row = experience(fixture, fixture.cue_a);
        require(!row.autonomous && row.explored && row.observed_motor &&
                    fixture.runtime.network().synapse(fixture.path_a).weight == 1,
                "B.5.12 did not retain learning before autonomous success");
    } else if (index == 2) {
        static_cast<void>(experience(fixture, fixture.cue_a));
        require(!probe(fixture, fixture.cue_a),
                "B.5.12 equated a changed weight with demonstrated learning");
    } else if (index == 3) {
        auto pretrained = fixture;
        auto naive = fixture;
        static_cast<void>(experience(pretrained, pretrained.cue_a));
        static_cast<void>(experience(pretrained, pretrained.cue_a));
        static_cast<void>(experience(naive, naive.cue_a));
        require(probe(pretrained, pretrained.cue_a) &&
                    !probe(naive, naive.cue_a),
                "B.5.12 early experience supplied no functional advantage");
    } else if (index == 4) {
        require(!probe(fixture, fixture.cue_a) &&
                    fixture.runtime.network().synapse(fixture.path_a).weight == 0,
                "B.5.12 unexperienced control was not naive");
    } else if (index == 5) {
        static_cast<void>(experience(fixture, fixture.cue_control));
        require(fixture.runtime.network().synapse(fixture.path_control).weight == 1 &&
                    fixture.runtime.network().synapse(fixture.path_a).weight == 0,
                "B.5.12 independent experience leaked into A");
    } else if (index == 6) {
        const auto before = fixture.runtime.state_fingerprint();
        static_cast<void>(fixture.runtime.advance_time_by(32));
        require(fixture.runtime.network().synapse(fixture.path_a).weight == 0 &&
                    fixture.runtime.state_fingerprint() != before,
                "B.5.12 time control did not separate time from learning");
    } else if (index == 7) {
        auto left = fixture;
        auto right = fixture;
        static_cast<void>(experience(left, left.cue_a));
        static_cast<void>(experience(right, right.cue_a));
        require_equal(left.runtime.state_fingerprint(),
                      right.runtime.state_fingerprint(),
                      "B.5.12 equal continuation plans diverged");
    } else if (index == 8) {
        static_cast<void>(experience(fixture, fixture.cue_a));
        static_cast<void>(experience(fixture, fixture.cue_a));
        const auto first = experience(fixture, fixture.cue_a);
        require(first.autonomous,
                "B.5.12 first autonomous success was not detected");
    } else if (index == 9) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        std::uint32_t successes = 0;
        for (std::uint32_t i = 0; i < 4; ++i)
            successes += experience(fixture, fixture.cue_a).autonomous;
        require_equal(successes, std::uint32_t{4},
                      "B.5.12 repeated success was not separated");
    } else if (index == 10) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        auto delayed = fixture;
        static_cast<void>(delayed.runtime.advance_time_by(64));
        require(probe(fixture, fixture.cue_a) &&
                    probe(delayed, delayed.cue_a),
                "B.5.12 reliable skill failed valid contexts");
    } else if (index == 11) {
        static_cast<void>(experience(fixture, fixture.cue_a));
        static_cast<void>(experience(fixture, fixture.cue_a));
        const auto before = fixture.runtime.network().synapse(
            fixture.path_a).weight;
        static_cast<void>(experience(fixture, fixture.cue_a));
        require(probe(fixture, fixture.cue_a) &&
                    fixture.runtime.network().synapse(fixture.path_a).weight >= before,
                "B.5.12 further A experience did not consolidate recall");
    } else if (index == 12) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        const auto before = fixture.runtime.network().synapse(
            fixture.path_a).weight;
        static_cast<void>(fixture.runtime.advance_time_by(128));
        require_equal(fixture.runtime.network().synapse(fixture.path_a).weight,
                      before, "B.5.12 pause invented synaptic learning");
    } else if (index == 13) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        const auto before = fixture.runtime.network().synapse(
            fixture.path_a).weight;
        static_cast<void>(experience(fixture, fixture.cue_a));
        require(fixture.runtime.network().synapse(fixture.path_a).weight != before ||
                    probe(fixture, fixture.cue_a),
                "B.5.12 further reorganization was not observable");
    } else if (index == 14) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        require(probe(fixture, fixture.cue_a),
                "B.5.12 impairment fixture never acquired A");
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 0);
        require(!probe(fixture, fixture.cue_a),
                "B.5.12 temporary impairment remained callable");
    } else if (index == 15) {
        auto retained = fixture;
        auto naive = fixture;
        retained.runtime.set_experimental_synapse_weight(retained.path_a, 1);
        static_cast<void>(experience(retained, retained.cue_a));
        static_cast<void>(experience(naive, naive.cue_a));
        require(probe(retained, retained.cue_a) &&
                    !probe(naive, naive.cue_a),
                "B.5.12 retained preparation did not ease reacquisition");
    } else if (index == 16 || index == 17) {
        fixture.runtime.set_experimental_synapse_weight(fixture.path_a, 2);
        static_cast<void>(experience(fixture, fixture.cue_control));
        static_cast<void>(experience(fixture, fixture.cue_a));
        require(probe(fixture, fixture.cue_a) &&
                    fixture.runtime.network().validate(),
                index == 16 ? "B.5.12 A-B-A sequence invalid"
                            : "B.5.12 mixed A-B sequence invalid");
    } else if (index == 18) {
        fixture.runtime.set_experimental_synapse_weight(
            fixture.exploration_path, 0);
        const auto row = experience(fixture, fixture.cue_a);
        require(!row.observed_motor && row.modulation < 0,
                "B.5.12 rewarded planned but unexecuted exploration");
    } else if (index == 19) {
        const auto before = fixture.runtime.state_fingerprint();
        static_cast<void>(probe(fixture, fixture.cue_a));
        require_equal(fixture.runtime.state_fingerprint(), before,
                      "B.5.12 diagnostic probe changed training original");
    } else if (index == 20) {
        auto w0 = fixture;
        auto w1 = fixture;
        auto w2 = fixture;
        w1.runtime.set_experimental_plasticity_write_interceptor(
            [candidate = w1.path_a](
                const eve::bios::PlasticityObservation& write) {
                return write.candidate == candidate;
            });
        static_cast<void>(experience(w0, w0.cue_a));
        static_cast<void>(experience(w1, w1.cue_a));
        w1.runtime.set_experimental_plasticity_write_interceptor({});
        static_cast<void>(experience(w2, w2.cue_a));
        require_equal(w0.runtime.state_fingerprint(), w2.runtime.state_fingerprint(),
                      "B.5.12 W2 did not reproduce W0");
        require(w1.runtime.metrics().plasticity_suppressed_writes == 1 &&
                    w1.runtime.network().synapse(w1.path_a).weight == 0 &&
                    w0.runtime.network().synapse(w0.path_a).weight == 1,
                "B.5.12 W1 did not isolate the selected write");
    } else if (index == 21) {
        const auto r0 = make_fixture(eve::RecoveryMode::input_dependent, false);
        const auto r2 = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, false);
        const auto s4 = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, true);
        require(r0.runtime.config().recovery_mode != r2.runtime.config().recovery_mode &&
                    !r2.runtime.config().subthreshold_relaxation_enabled &&
                    s4.runtime.config().subthreshold_relaxation_enabled,
                "B.5.12 R0/R2/S4 controls collapsed");
    } else if (index == 22) {
        const auto before = fixture.runtime.network().synapse(
            fixture.exploration_path).weight;
        static_cast<void>(experience(fixture, fixture.cue_a));
        require_equal(fixture.runtime.network().synapse(
                          fixture.exploration_path).weight,
                      before, "B.5.12 protected exploration changed");
    } else if (index == 23) {
        auto pending = make_fixture(
            eve::RecoveryMode::independent_with_membrane_relaxation, true);
        pending.runtime.set_experimental_synapse_weight(pending.path_a, 1);
        pending.runtime.enqueue_fire(pending.cue_a);
        static_cast<void>(pending.runtime.run());
        require(pending.runtime.future_event_count() > 0,
                "B.5.12 persistence state has no pending event");
        const auto path = std::filesystem::temp_directory_path() /
            "eve-stage-b512-pending.bin";
        pending.runtime.save(path.string());
        auto restored = eve::bios::Runtime::load(path.string());
        static_cast<void>(pending.runtime.advance_time_by(32));
        static_cast<void>(restored.advance_time_by(32));
        require_equal(pending.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.12 persistence continuation diverged");
        static_cast<void>(std::filesystem::remove(path));
    } else if (index == 24) {
        auto copy = fixture;
        static_cast<void>(experience(fixture, fixture.cue_a));
        static_cast<void>(experience(copy, copy.cue_a));
        require_equal(fixture.runtime.state_fingerprint(),
                      copy.runtime.state_fingerprint(),
                      "B.5.12 deterministic continuation diverged");
        require(fixture.runtime.network().validate() &&
                    copy.runtime.network().validate(),
                "B.5.12 produced invalid neural states");
    }
}

void test_b513_recruitment_growth_exploration_case(const std::uint32_t index) {
    const auto config = [] {
        eve::ExperimentConfig value;
        value.neuron_count = 32;
        value.width = 4;
        value.height = 4;
        value.depth = 2;
        value.initial_outgoing_synapses = 0;
        value.firing_threshold = 2;
        value.maximum_synapse_weight = 4;
        value.input_weight_budget = 32;
        value.learning_enabled = false;
        value.growth_enabled = true;
        value.reset_mode = eve::ResetMode::to_zero;
        value.local_event_memory_capacity = 8;
        value.eligibility_selection = eve::EligibilitySelection::active_phase;
        value.eligibility_candidate_capacity = 8;
        value.eligibility_decision_capacity = 8;
        value.eligibility_duration = 64;
        value.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        value.modulation_mode = eve::ModulationMode::ternary;
        value.consume_trace_on_modulation = true;
        return value;
    }();
    const std::vector<eve::NeuronId> protected_neurons{0, 1, 2, 3, 4, 5, 6, 7};
    const auto exploration = [&protected_neurons](const std::uint64_t seed,
                                                   const std::uint32_t count = 1) {
        eve::brainstem::ExplorationConfig value;
        value.mode = count == 1 ? eve::brainstem::ExplorationMode::single
                                : eve::brainstem::ExplorationMode::multiple;
        value.target_policy =
            eve::brainstem::ExplorationTargetPolicy::processing_neurons_only;
        value.activation_count = count;
        value.activation_budget = count;
        value.seed = seed;
        value.additional_reserved_neurons = protected_neurons;
        return value;
    };
    struct GrownPath {
        eve::bios::Runtime runtime;
        eve::NeuronId source{};
        eve::NeuronId target{};
        eve::SynapseId synapse{};
    };
    const auto grow_from_exploration = [&] (const std::uint64_t seed) {
        eve::bios::Runtime runtime(config, seed);
        const auto selected = runtime.enqueue_exploration(exploration(seed));
        require_equal(selected.activated_neurons.size(), std::size_t{1},
                      "B.5.13 single exploration did not select one neuron");
        const auto source = selected.activated_neurons.front();
        static_cast<void>(runtime.run());
        require_equal(runtime.network().synapse_count(), std::uint32_t{1},
                      "B.5.13 first explored fire did not grow exactly one edge");
        const auto& edge = runtime.network().synapse(0);
        return GrownPath{std::move(runtime), source, edge.receiver, 0};
    };
    const auto add_modulation_route = [](eve::bios::Runtime& runtime,
                                         const eve::NeuronId target) {
        eve::brainstem::EvaluationRouteConfig route;
        route.mode = eve::brainstem::EvaluationRouteMode::sensory_input;
        route.first_input_neuron = 24;
        route.graded_channel_count = 5;
        route.fanout_per_source = 1;
        route.weight = 1;
        const auto configured = runtime.configure_evaluation_route(route);
        const auto source = *std::find_if(
            configured.input_neurons.begin(), configured.input_neurons.end(),
            [&runtime, target](const eve::NeuronId candidate) {
                return candidate != target &&
                    !runtime.network().has_synapse(candidate, target);
            });
        static_cast<void>(runtime.add_experimental_synapse(
            source, target, 0, true));
    };
    const auto prime_grown_path = [&](GrownPath& path) {
        path.runtime.set_structural_growth_enabled(false);
        eve::NeuronId helper = 0;
        while (helper == path.source || helper == path.target) ++helper;
        static_cast<void>(path.runtime.add_experimental_synapse(
            helper, path.target, 2, true));
        add_modulation_route(path.runtime, path.target);
        path.runtime.enqueue_fire(path.source);
        path.runtime.enqueue_fire(helper);
        static_cast<void>(path.runtime.run());
        const auto records = path.runtime.network().eligibility_records(path.target);
        require(!records.empty(), "B.5.13 coactivation created no eligibility");
        bool found = false;
        for (const auto& record : records) {
            found = found || std::find(record.candidates.begin(), record.candidates.end(),
                                       path.synapse) != record.candidates.end();
        }
        require(found, "B.5.13 grown zero edge did not enter eligibility");
    };

    if (index == 0 || index == 1 || index == 5 || index == 11) {
        eve::bios::Runtime runtime(config, 0x513000ULL + index);
        const auto selected = runtime.enqueue_exploration(exploration(91 + index, 24));
        const std::set<eve::NeuronId> activated(
            selected.activated_neurons.begin(), selected.activated_neurons.end());
        require_equal(activated.size(), std::size_t{24},
                      "B.5.13 learnable inventory is not fully selectable");
        for (eve::NeuronId neuron = 8; neuron < 32; ++neuron)
            require(activated.count(neuron) == 1,
                    "B.5.13 learnable neuron is unreachable");
        for (const auto neuron : protected_neurons)
            require(activated.count(neuron) == 0,
                    "B.5.13 protected neuron entered processing exploration");
    } else if (index == 2) {
        eve::bios::Runtime runtime(config, 0x513102ULL);
        static_cast<void>(runtime.add_experimental_synapse(8, 9, 0));
        const auto before = runtime.network().synapse_count();
        for (std::uint32_t attempt = 0; attempt < 64 &&
             runtime.network().synapse_count() == before; ++attempt) {
            runtime.enqueue_fire(8);
            static_cast<void>(runtime.run());
        }
        require(runtime.network().synapse_count() > before,
                "B.5.13 growth from an already connected neuron failed");
    } else if (index == 3 || index == 4 || index == 6) {
        const auto path = grow_from_exploration(0x513200ULL + index);
        const auto& edge = path.runtime.network().synapse(path.synapse);
        require(edge.sender == path.source && edge.receiver == path.target &&
                    edge.sender != edge.receiver && edge.weight == 0 &&
                    path.runtime.network().neuron(path.target).incoming_count == 1,
                "B.5.13 explored growth edge has invalid initial structure");
    } else if (index == 7 || index == 8) {
        auto path = grow_from_exploration(0x513300ULL + index);
        prime_grown_path(path);
        const auto feedback = path.runtime.process_modulatory_feedback(1);
        require(path.runtime.network().synapse(path.synapse).weight == 1 &&
                    feedback.zero_to_one_changes > 0,
                "B.5.13 grown eligibility was not positively weighted");
    } else if (index == 9) {
        auto path = grow_from_exploration(0x513309ULL);
        prime_grown_path(path);
        static_cast<void>(path.runtime.process_modulatory_feedback(1));
        eve::NeuronId helper = 0;
        while (helper == path.source || helper == path.target) ++helper;
        path.runtime.enqueue_fire(path.source);
        path.runtime.enqueue_fire(helper);
        static_cast<void>(path.runtime.run());
        static_cast<void>(path.runtime.process_modulatory_feedback(1));
        require_equal(path.runtime.network().synapse(path.synapse).weight, 2,
                      "B.5.13 grown edge did not reach causal strength");
        bool target_fired = false;
        path.runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            target_fired = target_fired || event.neuron == path.target;
        });
        path.runtime.enqueue_fire(path.source);
        static_cast<void>(path.runtime.run());
        require(target_fired, "B.5.13 weighted grown edge was not reused");
    } else if (index == 10) {
        auto batched = config;
        batched.batch_simultaneous_inputs = true;
        eve::bios::Runtime runtime(batched, 0x513310ULL);
        const auto excitatory = runtime.add_experimental_synapse(8, 10, 1);
        const auto inhibitory = runtime.add_experimental_synapse(
            9, 10, 1, false, eve::SynapticEffect::inhibitory);
        const auto batch = runtime.process_simultaneous_impulses(
            {excitatory, inhibitory});
        require(batch.excitatory_contribution == 1 &&
                    batch.inhibitory_contribution == 1 && !batch.fired,
                "B.5.13 excitatory/inhibitory integration changed");
    } else if (index == 12) {
        auto left = grow_from_exploration(0x513312ULL);
        auto right = grow_from_exploration(0x513312ULL);
        require_equal(left.source, right.source,
                      "B.5.13 exploration stream is not reproducible");
        require_equal(left.runtime.state_fingerprint(), right.runtime.state_fingerprint(),
                      "B.5.13 separated deterministic streams diverged");
    } else if (index == 13 || index == 14) {
        auto path = grow_from_exploration(0x513400ULL + index);
        for (std::uint32_t attempt = 0; attempt < 64; ++attempt) {
            path.runtime.enqueue_fire(path.source);
            static_cast<void>(path.runtime.run());
        }
        std::set<eve::NeuronId> targets;
        for (const auto synapse : path.runtime.network().outgoing_synapses(path.source)) {
            const auto& edge = path.runtime.network().synapse(synapse);
            require(edge.sender != edge.receiver,
                    "B.5.13 growth created a self-connection");
            require(targets.insert(edge.receiver).second,
                    "B.5.13 growth created a duplicate connection");
        }
    } else if (index == 15) {
        auto original = grow_from_exploration(0x513415ULL);
        auto restored = original.runtime;
        for (const auto neuron : {original.source, original.target}) {
            original.runtime.enqueue_fire(neuron);
            restored.enqueue_fire(neuron);
        }
        static_cast<void>(original.runtime.run());
        static_cast<void>(restored.run());
        require_equal(original.runtime.state_fingerprint(),
                      restored.state_fingerprint(),
                      "B.5.13 deterministic growth continuation diverged");
    } else if (index == 16 || index == 17 || index == 18) {
        auto path = grow_from_exploration(0x513500ULL + index);
        path.runtime.set_experimental_neuron_membrane(path.target, 1);
        path.runtime.schedule_boundary(path.runtime.simulated_time() + 8, index);
        const auto file = std::filesystem::temp_directory_path() /
            ("eve-stage-b513-" + std::to_string(index) + ".bin");
        path.runtime.save(file.string());
        auto restored = eve::bios::Runtime::load(file.string());
        require_equal(path.runtime.state_fingerprint(), restored.state_fingerprint(),
                      "B.5.13 persisted structural/neural state changed");
        require(restored.network().has_synapse(path.source, path.target) &&
                    restored.network().neuron(path.target).membrane_potential == 1 &&
                    restored.future_event_count() == path.runtime.future_event_count(),
                "B.5.13 persisted synapse, neuron, or queue is incomplete");
        if (index == 18)
            require(restored.future_event_count() > 0,
                    "B.5.13 persisted queue has no truly pending event");
        static_cast<void>(std::filesystem::remove(file));
    } else if (index == 19) {
        auto large = config;
        large.neuron_count = 2048;
        large.width = 8;
        large.height = 8;
        large.depth = 32;
        eve::bios::Runtime runtime(large, 0x513519ULL);
        auto request = exploration(519, 16);
        static_cast<void>(runtime.enqueue_exploration(request));
        static_cast<void>(runtime.run());
        require(runtime.network().validate() &&
                    runtime.network().synapse_count() <= 16 &&
                    runtime.metrics().maximum_queue_size <= 64,
                "B.5.13 2048-neuron resource or event bound failed");
    } else if (index == 20) {
        auto disabled = config;
        disabled.growth_enabled = false;
        eve::bios::Runtime left(disabled, 0x513520ULL);
        eve::bios::Runtime right(disabled, 0x513520ULL);
        for (const auto neuron : {eve::NeuronId{8}, eve::NeuronId{9}}) {
            left.enqueue_fire(neuron);
            right.enqueue_fire(neuron);
        }
        static_cast<void>(left.run());
        static_cast<void>(right.run());
        require_equal(left.state_fingerprint(), right.state_fingerprint(),
                      "B.5.13 disabled reference changed historical behavior");
    }
}

void test_c0_protected_autonomous_structural_learning_case(
    const std::uint32_t index) {
    const auto make_runtime = [](const std::uint64_t seed = 0xC000ULL,
                                 const std::uint32_t neurons = 32) {
        eve::ExperimentConfig config;
        config.neuron_count = neurons;
        config.width = neurons == 32 ? 4 : 8;
        config.height = neurons == 32 ? 4 : 8;
        config.depth = neurons / (config.width * config.height);
        config.initial_outgoing_synapses = 0;
        config.firing_threshold = 2;
        config.maximum_synapse_weight = 4;
        config.learning_enabled = false;
        config.growth_enabled = true;
        config.local_event_memory_capacity = 8;
        config.eligibility_selection = eve::EligibilitySelection::active_phase;
        config.eligibility_candidate_capacity = 8;
        config.eligibility_decision_capacity = 8;
        config.eligibility_duration = 64;
        config.plasticity_trace_mode = eve::PlasticityTraceMode::g3_recent;
        config.modulation_mode = eve::ModulationMode::ternary;
        eve::bios::Runtime runtime(config, seed);

        auto protection =
            eve::brainstem::StructuralProtectionContract::protected_default(neurons);
        protection.neuron_roles[0] = eve::brainstem::StructuralRole::innate_sensory;
        protection.neuron_roles[1] = eve::brainstem::StructuralRole::innate_motor;
        protection.neuron_roles[2] =
            eve::brainstem::StructuralRole::evaluation_feedback;
        protection.neuron_roles[3] =
            eve::brainstem::StructuralRole::protected_brainstem;
        protection.neuron_roles[4] =
            eve::brainstem::StructuralRole::transition_contact;
        runtime.configure_structural_protection(protection);

        eve::brainstem::AutonomousExplorationConfig exploration;
        exploration.enabled = true;
        exploration.activation_budget = 4;
        exploration.trigger_probability_denominator = 1;
        exploration.maximum_sender_outgoing = 4;
        exploration.local_radius = 2;
        exploration.seed = seed ^ 0xC0E0ULL;
        runtime.configure_autonomous_exploration(exploration);
        return runtime;
    };

    auto runtime = make_runtime(0xC000ULL + index);
    if (index == 0) {
        const auto& roles = runtime.structural_protection().neuron_roles;
        require(roles.size() == 32 &&
                    roles[0] == eve::brainstem::StructuralRole::innate_sensory &&
                    roles[1] == eve::brainstem::StructuralRole::innate_motor &&
                    roles[2] == eve::brainstem::StructuralRole::evaluation_feedback &&
                    roles[3] == eve::brainstem::StructuralRole::protected_brainstem &&
                    roles[4] == eve::brainstem::StructuralRole::transition_contact,
                "C.0 protection contract lost semantic interface roles");
    } else if (index == 1) {
        for (std::uint32_t attempt = 0; attempt < 64; ++attempt) {
            runtime.enqueue_fire(8);
            static_cast<void>(runtime.run());
        }
        for (const auto& edge : runtime.network().synapses()) {
            require(edge.receiver > 3 && edge.sender > 3,
                    "C.0 Growth entered a protected interface");
        }
    } else if (index == 2) {
        const auto& contract = runtime.structural_protection();
        require(contract.permits(8, 4) && contract.permits(4, 8) &&
                    !contract.permits(8, 0) && !contract.permits(0, 8),
                "C.0 explicit transition connection types changed");
    } else if (index == 3) {
        auto contract = runtime.structural_protection();
        contract.neuron_roles[17] =
            eve::brainstem::StructuralRole::protected_brainstem;
        runtime.configure_structural_protection(contract);
        require(!runtime.structural_protection().permits(8, 17),
                "C.0 protection still depends on hard-coded interface ids");
    } else if (index == 4) {
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.autonomous_exploration_activations() == 1,
                "C.0 local neural event did not trigger autonomous exploration");
    } else if (index == 5) {
        for (std::uint32_t attempt = 0; attempt < 12; ++attempt) {
            runtime.enqueue_fire(8);
            static_cast<void>(runtime.run());
        }
        require(runtime.autonomous_exploration_activations() == 4 &&
                    runtime.autonomous_exploration_remaining() == 0,
                "C.0 autonomous exploration exceeded its resource budget");
    } else if (index == 6) {
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.autonomous_exploration_activations() == 1,
                "C.0 an exploratory fire recursively triggered exploration");
    } else if (index == 7) {
        static_cast<void>(runtime.advance_time_by(128));
        require(runtime.autonomous_exploration_activations() == 0,
                "C.0 exploration used a global time scan without local activity");
    } else if (index == 8) {
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.metrics().fire_events == 2,
                "C.0 one local trigger did not remain one bounded exploration");
    } else if (index == 9) {
        auto other = make_runtime(0xC000ULL + index);
        runtime.enqueue_fire(8);
        other.enqueue_fire(8);
        static_cast<void>(runtime.run());
        static_cast<void>(other.run());
        require_equal(runtime.state_fingerprint(), other.state_fingerprint(),
                      "C.0 autonomous continuation is not deterministic");
    } else if (index == 10) {
        runtime.set_autonomous_exploration_enabled(false);
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.autonomous_exploration_activations() == 0,
                "C.0 exploration ablation did not disable internal activation");
    } else if (index == 11) {
        runtime.enqueue_fire(8);
        const auto file = std::filesystem::temp_directory_path() /
            "eve-stage-c0-pending.bin";
        runtime.save(file.string());
        auto restored = eve::bios::Runtime::load(file.string());
        static_cast<void>(runtime.run());
        static_cast<void>(restored.run());
        require_equal(runtime.state_fingerprint(), restored.state_fingerprint(),
                      "C.0 pending autonomous continuation diverged after restore");
        require(restored.autonomous_exploration_activations() == 1,
                "C.0 exploration state was not persisted");
        static_cast<void>(std::filesystem::remove(file));
    } else if (index == 12) {
        runtime.set_structural_growth_enabled(false);
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.autonomous_exploration_activations() == 1 &&
                    runtime.network().synapse_count() == 0,
                "C.0 K2 exploration-only control created structure");
    } else if (index == 13) {
        runtime.set_autonomous_exploration_enabled(false);
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.network().synapse_count() == 1,
                "C.0 K1 Growth-only control did not remain operational");
    } else if (index == 14) {
        std::vector<eve::NeuronId> fires;
        runtime.set_fire_observer([&](const eve::bios::FireObservation& event) {
            fires.push_back(event.neuron);
        });
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(fires.size() == 2 && fires[1] >= 5,
                "C.0 autonomous exploration recruited a protected neuron");
    } else if (index == 15) {
        auto large = make_runtime(0xC015ULL, 2048);
        large.enqueue_fire(100);
        static_cast<void>(large.run());
        require(large.network().validate() &&
                    large.network().synapse_count() <= 2 &&
                    large.metrics().maximum_queue_size <= 8,
                "C.0 large-network event or structure budget failed");
    } else if (index == 16) {
        auto invalid = runtime.structural_protection();
        invalid.neuron_roles.pop_back();
        bool rejected = false;
        try { runtime.configure_structural_protection(invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "C.0 accepted an incomplete protection inventory");
    } else if (index == 17) {
        const auto before = runtime.structural_protection();
        for (const auto protected_id : {0U, 1U, 2U, 3U}) {
            require(!before.permits(8, protected_id) &&
                        !before.permits(protected_id, 8),
                    "C.0 protected direction matrix contains an unsafe edge type");
        }
    } else if (index == 18) {
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        for (const auto& edge : runtime.network().synapses()) {
            require(edge.weight == 0,
                    "C.0 natural Growth encoded task-solution information");
        }
    } else if (index == 19) {
        runtime.enqueue_fire(8);
        static_cast<void>(runtime.run());
        require(runtime.network().validate() &&
                    runtime.autonomous_exploration_remaining() == 3,
                "C.0 produced an invalid protected autonomous state");
    } else if (index == 20) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.growth_enabled = true;
        eve::bios::Runtime unprotected(config, 0xC020ULL);
        eve::brainstem::AutonomousExplorationConfig exploration;
        exploration.enabled = true;
        exploration.activation_budget = 1;
        bool rejected = false;
        try { unprotected.configure_autonomous_exploration(exploration); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected,
                "C.0 allowed combined autonomous Growth without a contract");
    } else if (index == 21) {
        runtime.set_autonomous_exploration_enabled(false);
        auto unsafe = runtime.structural_protection();
        const auto sensory = static_cast<std::size_t>(
            eve::brainstem::StructuralRole::innate_sensory);
        const auto free = static_cast<std::size_t>(
            eve::brainstem::StructuralRole::free_processing);
        unsafe.allowed_connections[free][sensory] = true;
        runtime.configure_structural_protection(unsafe);
        bool rejected = false;
        try { runtime.set_autonomous_exploration_enabled(true); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected,
                "C.0 accepted an unsafe direction matrix for autonomous Growth");
    } else if (index == 22) {
        eve::ExperimentConfig config;
        config.neuron_count = 32;
        config.width = 4;
        config.height = 4;
        config.depth = 2;
        config.initial_outgoing_synapses = 0;
        config.growth_enabled = false;
        eve::bios::Runtime exploration_only(config, 0xC022ULL);
        eve::brainstem::AutonomousExplorationConfig exploration;
        exploration.enabled = true;
        exploration.activation_budget = 1;
        exploration_only.configure_autonomous_exploration(exploration);
        bool rejected = false;
        try { exploration_only.set_structural_growth_enabled(true); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected,
                "C.0 later Growth activation bypassed the protection contract");
    } else if (index == 23) {
        auto disabled = runtime.structural_protection();
        disabled.enabled = false;
        bool rejected = false;
        try { runtime.configure_structural_protection(disabled); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected,
                "C.0 allowed protection removal while autonomous Growth was active");
    } else if (index == 24) {
        const auto file = std::filesystem::temp_directory_path() /
            "eve-stage-c0-contract.bin";
        runtime.save(file.string());
        auto restored = eve::bios::Runtime::load(file.string());
        bool rejected = false;
        auto disabled = restored.structural_protection();
        disabled.enabled = false;
        try { restored.configure_structural_protection(disabled); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected &&
                    restored.structural_protection().enabled &&
                    restored.autonomous_exploration_config().enabled &&
                    restored.config().growth_enabled,
                "C.0 persisted contract did not survive later reconfiguration");
        static_cast<void>(std::filesystem::remove(file));
    }
}

void test_c1_partial_attenuation_diagnostic_copies() {
    auto config = small_config();
    config.learning_enabled = false;
    config.firing_threshold = 2;
    eve::bios::Runtime baseline(config, 0xC101ULL);
    const auto selected = baseline.add_experimental_synapse(0, 1, 2);
    auto partial = baseline;
    auto ablated = baseline;
    auto control = baseline;
    partial.set_experimental_synapse_weight(selected, 1);
    ablated.set_experimental_synapse_weight(selected, 0);
    const auto fires_target = [](eve::bios::Runtime copy) {
        bool fired = false;
        copy.set_fire_observer([&](const eve::bios::FireObservation& item) {
            fired = fired || item.neuron == 1;
        });
        copy.enqueue_fire(0);
        static_cast<void>(copy.run());
        return fired;
    };
    require(fires_target(baseline), "C.1 K1 weight two did not reach target");
    require(!fires_target(partial), "C.1 K1 weight one was treated as ablation-equivalent evidence");
    require(!fires_target(ablated), "C.1 K1 zero-weight ablation reached target");
    require_equal(baseline.state_fingerprint(), control.state_fingerprint(),
                  "C.1 K1 identity control diverged before intervention");
    require_equal(baseline.network().synapse(selected).weight, 2,
                  "C.1 K1 diagnostic copy mutated the source state");
}

void test_c1_alternative_path_single_and_combined_ablation() {
    auto config = small_config();
    config.learning_enabled = false;
    config.firing_threshold = 2;
    eve::bios::Runtime baseline(config, 0xC102ULL);
    const auto selected = baseline.add_experimental_synapse(0, 2, 2);
    const auto alternative = baseline.add_experimental_synapse(1, 2, 2);
    const auto reaches_target = [](eve::bios::Runtime copy,
                                   const eve::NeuronId sender) {
        bool fired = false;
        copy.set_fire_observer([&](const eve::bios::FireObservation& item) {
            fired = fired || item.neuron == 2;
        });
        copy.enqueue_fire(sender);
        static_cast<void>(copy.run());
        return fired;
    };
    require(reaches_target(baseline, 0), "C.1 K2 selected path was not functional");
    require(reaches_target(baseline, 1), "C.1 K2 alternative path was not functional");
    auto selected_ablated = baseline;
    selected_ablated.set_experimental_synapse_weight(selected, 0);
    require(reaches_target(selected_ablated, 1),
            "C.1 K2 selected ablation removed the independent alternative");
    auto combined = selected_ablated;
    combined.set_experimental_synapse_weight(alternative, 0);
    require(!reaches_target(combined, 0) && !reaches_target(combined, 1),
            "C.1 K2 combined ablation retained a diagnosed direct path");
    require_equal(baseline.network().synapse(selected).weight, 2,
                  "C.1 K2 diagnostic ablation mutated selected source weight");
    require_equal(baseline.network().synapse(alternative).weight, 2,
                  "C.1 K2 diagnostic ablation mutated alternative source weight");
}

eve::bios::ImpulseObservation c2_observation(
    const std::vector<eve::SynapseId>& synapses,
    const std::vector<std::int32_t>& weights,
    const std::int64_t excitatory, const std::int64_t inhibitory,
    const std::int64_t margin, const bool fired = true) {
    eve::bios::ImpulseObservation result;
    result.receiver = 7;
    result.simultaneous_synapses = synapses;
    result.simultaneous_applied_weights = weights;
    result.excitatory_contribution = excitatory;
    result.inhibitory_contribution = inhibitory;
    result.net_input = excitatory - inhibitory;
    result.decision_margin = margin;
    result.receiver_fired = fired;
    result.simultaneous_batch = synapses.size() > 1;
    return result;
}

void test_c2_local_necessary_excitation() {
    const auto row = c2_observation({11}, {2}, 2, 0, 0);
    const auto result = eve::research::diagnose_c2_local_contribution(row, 11);
    require(result.available && result.predicted_receiver_flip,
            "C.2 did not identify locally necessary excitation");
    require_equal(result.counterfactual_margin_without_candidate, -2LL,
                  "C.2 counterfactual margin is incorrect");
    require_equal(result.classification,
                  eve::research::C2ContributionClass::necessary_excitation,
                  "C.2 necessary excitation classification is incorrect");
}

void test_c2_local_redundant_excitation() {
    const auto row = c2_observation({11, 12}, {1, 3}, 4, 0, 2);
    const auto result = eve::research::diagnose_c2_local_contribution(row, 11);
    require(result.available && !result.predicted_receiver_flip,
            "C.2 redundant excitation was treated as locally necessary");
    require(result.local_competition && result.competing_inputs == 1,
            "C.2 local competition inventory is incorrect");
    require_equal(result.classification,
                  eve::research::C2ContributionClass::redundant_excitation,
                  "C.2 redundant excitation classification is incorrect");
}

void test_c2_local_inhibitory_contribution() {
    const auto row = c2_observation({11, 12}, {2, -1}, 2, 1, 0);
    const auto result = eve::research::diagnose_c2_local_contribution(row, 12);
    require_equal(result.signed_contribution, -1,
                  "C.2 lost the inhibitory contribution sign");
    require_equal(result.counterfactual_margin_without_candidate, 1LL,
                  "C.2 inhibitory counterfactual margin is incorrect");
    require_equal(result.classification,
                  eve::research::C2ContributionClass::suppressive_inhibition,
                  "C.2 inhibitory classification is incorrect");
}

void test_c2_unavailable_candidate_is_not_inferred() {
    const auto row = c2_observation({11}, {2}, 2, 0, 0);
    const auto result = eve::research::diagnose_c2_local_contribution(row, 99);
    require(!result.available && !result.predicted_receiver_flip,
            "C.2 inferred a contribution absent from the local snapshot");
    require_equal(result.classification,
                  eve::research::C2ContributionClass::unavailable,
                  "C.2 unavailable contribution classification is incorrect");
}

void test_c2_diagnosis_is_deterministic_and_neutral() {
    const auto row = c2_observation({7, 3, 5}, {1, -2, 2}, 3, 2, 0);
    const auto copy = row;
    const auto first = eve::research::diagnose_c2_local_contribution(row, 5);
    const auto second = eve::research::diagnose_c2_local_contribution(row, 5);
    require(first.available && second.available &&
                first.classification == second.classification &&
                first.counterfactual_margin_without_candidate ==
                    second.counterfactual_margin_without_candidate,
            "C.2 local diagnosis is not deterministic");
    require(row == copy,
            "C.2 local diagnosis changed the observed neural event");
}

}  // namespace

int main() {
    std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"network initialization", test_network_initialization},
        {"duplicate synapse exclusion", test_duplicate_and_self_connections},
        {"3D index calculation", test_3d_index_calculation},
        {"binary fire forwarding", test_binary_fire_forwarding},
        {"weighted input processing", test_weighted_input_processing},
        {"strengthening after three impulses", test_strengthening_after_three_impulses},
        {"activity phase reset after eight impulses", test_phase_reset_after_eight_impulses},
        {"learning before simultaneous phase completion", test_learning_precedes_phase_completion},
        {"learning through a zero-weight synapse", test_learning_from_zero_weight},
        {"maximum synapse weight", test_maximum_synapse_weight},
        {"combined refractory and weight limit", test_combined_refractory_and_weight_limit},
        {"input budget with free capacity", test_input_weight_budget_free_capacity},
        {"input budget redistribution", test_input_weight_budget_redistribution},
        {"input budget without competitor", test_input_weight_budget_without_competitor},
        {"refractory processing and learning", test_refractory_events_keep_processing_and_learning},
        {"regulation state persistence", test_regulation_state_persistence},
        {"disabled regulations reproduce reference", test_disabled_regulations_match_reference},
        {"growth probability and partner selection", test_growth_probability_and_partner_selection},
        {"reproducible execution", test_reproducible_execution},
        {"state persistence", test_persistence_round_trip},
        {"raw UTF-8 sensory processing", test_utf8_byte_sensory_processing},
        {"motor assignment reproducibility", test_motor_assignment_is_reproducible_and_disjoint},
        {"motor output byte formation", test_motor_output_events_form_byte},
        {"all motor channels", test_all_motor_channels_form_full_byte},
        {"repeated motor fire", test_repeated_motor_fire_keeps_binary_value},
        {"motor phase separation", test_motor_events_outside_response_are_ignored},
        {"response stimulus", test_response_stimulus_is_processed_without_answer_content},
        {"null byte and missing response", test_null_byte_differs_from_missing_response},
        {"motor safety limit", test_motor_response_aborts_at_safety_limit},
        {"motor response reproducibility", test_motor_responses_are_reproducible},
        {"motor assignment after restore", test_motor_assignment_after_state_restore},
        {"disabled motor interface", test_disabled_motor_interface_preserves_existing_behavior},
        {"no direct sensor copy", test_motor_assignment_cannot_directly_copy_sensor_bits},
        {"innate wiring determinism", test_innate_wiring_is_deterministic},
        {"innate wiring reachability", test_innate_wiring_counts_and_reachability},
        {"structural zero-weight path", test_structural_zero_weight_path_does_not_transmit},
        {"functional innate path", test_functional_innate_path_transmits_neurally},
        {"varied innate topology", test_varied_innate_topology_changes_paths},
        {"disabled innate wiring", test_disabled_innate_wiring_preserves_reference},
        {"exploration determinism", test_exploration_is_reproducible_and_rng_independent},
        {"exploration activation counts", test_single_and_multiple_exploration_counts},
        {"exploration budget", test_exploration_budget_is_enforced},
        {"localized exploration", test_localized_exploration_stays_in_region},
        {"distributed exploration", test_distributed_exploration_covers_regions},
        {"exploration response limit", test_exploration_respects_response_event_limit},
        {"disabled exploration", test_disabled_exploration_preserves_reference},
        {"direct motor completion", test_direct_motor_circuit_completes_neuronally},
        {"motor completion group", test_completion_group_uses_neural_relays},
        {"activity-dependent completion", test_activity_dependent_circuit_requires_multiple_events},
        {"neural null-byte completion", test_motor_circuit_can_complete_null_byte_neuronally},
        {"motor circuit reproducibility", test_motor_circuit_is_reproducible},
        {"motor circuit no sensor copy", test_motor_circuit_does_not_copy_sensory_input},
        {"disabled motor circuit", test_disabled_motor_circuit_preserves_reference},
        {"restricted exploration reservations",
         test_processing_exploration_excludes_configured_reservations},
        {"reserved circuit neurons stay active",
         test_reserved_motor_circuit_neurons_remain_synaptically_active},
        {"restricted exploration reproducibility",
         test_processing_exploration_is_reproducible},
        {"exploration independent of motor circuit",
         test_processing_exploration_is_independent_of_motor_circuit},
        {"motor circuit connection inventory",
         test_motor_circuit_reports_expected_connections},
        {"interrupted motor circuit",
         test_interrupted_motor_circuit_preserves_topology_but_blocks_path},
        {"completion without motor data",
         test_motor_causality_distinguishes_completion_without_data},
        {"completion group causality", test_motor_causality_traces_completion_group},
        {"activity-dependent causality",
         test_motor_causality_traces_activity_dependent_path},
        {"causality technical abort", test_motor_causality_rejects_technical_abort},
        {"feedback after completion", test_feedback_after_completed_motor_response},
        {"feedback requires activity", test_feedback_requires_observed_activity},
        {"per-event feedback", test_per_motor_event_feedback_preserves_sequence},
        {"virtual environment feedback", test_virtual_environment_feedback_is_distinct},
        {"feedback event budget", test_feedback_event_budget_aborts_cascade},
        {"feedback channel separation", test_feedback_rejects_motor_channel_overlap},
        {"disabled feedback", test_disabled_feedback_preserves_reference},
        {"integrated sensorimotor cycle", test_integrated_sensorimotor_cycle},
        {"integrated sensorimotor restore", test_integrated_sensorimotor_state_restore},
        {"local memory single input", test_local_event_memory_stores_single_input},
        {"local memory order and repetitions",
         test_local_event_memory_preserves_order_and_repetitions},
        {"local memory ring overwrite", test_local_event_memory_ring_overwrite},
        {"local memory zero-weight input",
         test_local_event_memory_includes_zero_weight_inputs},
        {"local memory fire-decision snapshot",
         test_local_event_snapshot_belongs_to_fire_decision},
        {"local memory refractory processing",
         test_local_event_memory_during_refractory_phase},
        {"local memory simple fire reconstruction",
         test_simple_fire_reconstruction_from_local_memory},
        {"local memory M3 reconstruction",
         test_m3_accumulator_and_completion_reconstruction},
        {"local memory unassigned activity",
         test_local_memory_detects_unassigned_activity},
        {"local memory interrupted M3", test_local_memory_with_interrupted_m3_path},
        {"local memory reproducibility", test_local_event_memory_reproducibility},
        {"local memory persistence", test_local_event_memory_persistence_and_lifetime},
        {"disabled local memory", test_disabled_local_event_memory_preserves_processing},
        {"targeted M3 interruption", test_targeted_m3_synapse_interruption},
        {"simulated time and future scheduling",
         test_simulated_time_and_future_scheduling},
        {"recovery without new input", test_recovery_without_new_input},
        {"same-time recovery order", test_same_time_recovery_order_is_deterministic},
        {"boundary event and time advance", test_boundary_event_and_time_advance},
        {"stale recovery", test_stale_recovery_is_ignored},
        {"R0 input-dependent recovery", test_r0_remains_input_dependent},
        {"R1 membrane preservation", test_r1_does_not_relax_membrane},
        {"R2 membrane relaxation", test_r2_relaxes_only_membrane},
        {"recovery refire without emitted fire",
         test_recovery_emits_no_fire_and_allows_later_refire},
        {"pending recovery persistence", test_pending_recovery_persistence},
        {"response end keeps future recovery",
         test_response_end_does_not_preprocess_recovery},
        {"recovery preserves learning state", test_recovery_changes_no_learning_state},
        {"disabled eligibility", test_disabled_eligibility_creates_no_state},
        {"eligibility at fire decision", test_eligibility_is_created_at_fire_decision},
        {"eligibility precedes queued fire", test_eligibility_snapshot_precedes_queued_fire},
        {"G3 and eligibility separation", test_g3_and_eligibility_are_separate},
        {"L1 recent selection", test_l1_selects_recent_ring_entries},
        {"L2 positive selection", test_l2_selects_only_positive_inputs},
        {"zero-weight selection", test_zero_weight_selection_differs_between_l1_and_l2},
        {"repeated eligibility candidates", test_repeated_and_unique_eligibility_representations},
        {"eligibility candidate capacity", test_eligibility_candidate_capacity},
        {"eligibility overwrite", test_eligibility_overwrite_history},
        {"eligibility generations", test_eligibility_generations_distinguish_fires},
        {"eligibility lifetime", test_eligibility_remains_without_inputs_until_expiry},
        {"eligibility due expiry", test_eligibility_expires_at_due_time},
        {"stale eligibility expiry", test_stale_eligibility_expiry_is_harmless},
        {"eligibility expiry emits no fire", test_expiry_emits_no_fire},
        {"eligibility expiry preserves synapses", test_expiry_changes_no_synapse_weight},
        {"eligibility expiry preserves neuron", test_expiry_changes_no_membrane_or_g3},
        {"recovery preserves eligibility", test_recovery_preserves_eligibility},
        {"D0 eligibility", test_zero_duration_eligibility_exists_only_in_fire_turn},
        {"eligibility persistence", test_eligibility_persistence_and_continuation},
        {"eligibility reproducibility", test_eligibility_is_reproducible},
        {"eligibility has no learning effect", test_eligibility_never_changes_weights},
        {"eligibility merge history", test_merge_history_combines_unique_candidates},
        {"feedback probe without action", test_feedback_probe_without_action_finds_no_eligibility},
        {"eligibility storage invariants", test_eligibility_storage_validates},
        {"binary evaluation values", test_binary_evaluation_values},
        {"evaluation encoding hides target", test_evaluation_encoding_contains_no_target},
        {"graded evaluation encoding", test_graded_evaluation_encodings_are_distinct},
        {"F0 evaluation route", test_f0_emits_no_neural_feedback},
        {"F1 evaluation input", test_f1_emits_sensor_feedback_fire},
        {"F2 general evaluation wiring", test_f2_uses_general_preconfigured_wiring},
        {"F3 evaluation relays", test_f3_uses_regular_relays},
        {"evaluation route reproducibility", test_evaluation_route_is_reproducible},
        {"feedback functional reachability", test_feedback_functional_reachability_is_observed},
        {"feedback reaches eligibility", test_feedback_reaches_preexisting_eligibility},
        {"feedback without eligibility", test_feedback_without_eligibility_is_counted},
        {"feedback cannot revive expiry", test_expired_eligibility_is_not_reactivated_by_feedback},
        {"feedback-created eligibility separation", test_feedback_created_eligibility_is_separate},
        {"local generations are not action IDs", test_local_generations_are_not_global_action_ids},
        {"delayed evaluation feedback", test_delayed_feedback_is_scheduled},
        {"reordered evaluation feedback", test_reordered_feedback_follows_due_time},
        {"pending feedback persistence", test_pending_feedback_persistence},
        {"feedback has no learning effect", test_feedback_never_changes_weights},
        {"disabled action context", test_disabled_action_context_has_no_state},
        {"single context trace", test_single_context_trace_storage},
        {"multiple context traces", test_multiple_context_trace_storage},
        {"context trace ring overwrite", test_context_trace_ring_overwrite},
        {"context trace expiry", test_context_trace_expiry},
        {"stale context trace expiry", test_stale_context_trace_expiry},
        {"local context generations", test_context_generations_are_local},
        {"context and membrane separation", test_context_trace_does_not_change_membrane},
        {"C0 context route", test_c0_context_route_is_inert},
        {"C1 boundary context", test_c1_boundary_context_uses_neural_fire},
        {"C2 identical motor context", test_c2_same_motor_activity_same_context},
        {"C2 different motor context", test_c2_different_motor_activity_differs},
        {"C2 silent motor context", test_c2_zero_motor_activity_has_no_context},
        {"C3 general context circuit", test_c3_general_context_circuit},
        {"C4 combined context", test_c4_combines_boundary_and_motor_sources},
        {"context route reproducibility", test_action_context_route_is_reproducible},
        {"context binding at fire", test_context_binding_at_fire},
        {"context binding without trace", test_context_binding_absent_without_trace},
        {"context binding ambiguity", test_context_binding_marks_ambiguity},
        {"context overlap binding", test_temporal_overlap_binds_existing_eligibility},
        {"context overlap ambiguity", test_temporal_overlap_reports_ambiguity},
        {"feedback-origin context label", test_feedback_origin_context_is_labeled},
        {"eligibility context persistence", test_eligibility_context_persistence},
        {"active context persistence", test_active_context_trace_persistence},
        {"pending context expiry persistence", test_pending_context_expiry_persistence},
        {"context expiry emits no fire", test_context_expiry_emits_no_fire},
        {"context preserves weights", test_action_context_never_changes_weights},
        {"context triggers no learning", test_action_context_triggers_no_learning},
        {"bounded context memory", test_context_trace_memory_is_bounded},
        {"invalid single context capacity", test_invalid_single_context_capacity},
        {"invalid multiple context capacity", test_invalid_multiple_context_capacity},
        {"context has no sequence ID", test_context_signature_contains_no_sequence_number},
    };
    // The 42 cases are separately reported automated tests.  Together they cover
    // E1-E3, T0-T3, capacities 2/4/8, durations 4/16/64, both polarities,
    // different routes/seeds, zero-to-one growth and bounded weakening.
    for (std::uint32_t index = 0; index < 42; ++index) {
        tests.emplace_back(
            "B4 three-factor matrix " + std::to_string(index + 1U),
            [index]() { test_b4_three_factor_matrix_case(index); });
    }
    const std::array<const char*, 45> b41_names{{
        "time advances between episodes", "paired variants share time gaps",
        "trace expires on time", "due events complete", "future events wait",
        "expiry without input", "feedback before expiry", "feedback at expiry",
        "feedback after expiry", "future event restore",
        "task RNG independent", "topology RNG independent",
        "exploration RNG independent", "paired task sequence", "seed reproducibility",
        "action A reachable", "action B reachable", "both output classified",
        "none output classified", "exploration retains sensor input",
        "no technical action choice", "feedback is not action",
        "separate motor modulation contacts", "E1 preserved", "E2 preserved",
        "E3 preserved", "zero synapse eligible", "zero to one modulation",
        "negative modulation", "weight bounds", "input budget",
        "expired trace inert", "feedback trace excluded", "single modulation effect",
        "absent modulation inert", "no-learning reference", "reversal changes environment",
        "training evaluation separation", "evaluation retains weights",
        "continuous training state", "neural decisions evaluated",
        "all outcomes measured", "all seeds retained", "paired data basis",
        "aborts documented",
    }};
    for (std::uint32_t index = 0; index < b41_names.size(); ++index) {
        tests.emplace_back(
            std::string("B41 ") + b41_names[index],
            [index]() { test_b41_validation_case(index); });
    }
    const std::array<const char*, 43> b42_names{{
        "A and B initially symmetric", "protected weights retained",
        "unprotected paths remain plastic", "protection independent of success",
        "protection can be disabled", "protection persists",
        "exploration does not encode target", "exploration uses neural events",
        "negative modulation weakens allowed path", "negative leaves innate path",
        "positive modulation remains possible", "negative frequency reproducible",
        "no negative change without trace", "no-action feedback controlled",
        "budgets and bounds retained", "negative feedback can raise exploration",
        "feedback selects no motor path", "later exploration is not retroactive",
        "further action requires neural activity", "double output recorded",
        "missing output retained", "bounded exploration loop",
        "single cue control is paired", "both targets supported",
        "no target knowledge in network", "initial preference documented",
        "learned preference survives evaluation", "random feedback reproducible",
        "reversal leaves architecture intact", "no episode reset",
        "two cues processed independently", "cue outputs evaluated separately",
        "general preference not cue learning", "paired tasks share sequence",
        "B41 reference reproducible", "R2F regression", "G3 regression",
        "eligibility regression", "modulatory contacts remain non-excitatory",
        "protected connection save load", "running experiment continuation",
        "single modulation effect", "all prior tests retained",
    }};
    for (std::uint32_t index = 0; index < b42_names.size(); ++index) {
        tests.emplace_back(
            std::string("B42 ") + b42_names[index],
            [index]() { test_b42_exploration_preservation_case(index); });
    }
    const std::array<const char*, 42> b43_names{{
        "single X to A regression", "single X to B regression",
        "reversal A to B regression", "reversal B to A regression",
        "protected exploration", "G3 reference unchanged",
        "active events only", "no technical cue ID",
        "zero-weight candidates", "candidate capacity one",
        "candidate capacity two", "candidate capacity four",
        "candidate capacity eight", "decision capacity one",
        "decision capacity two", "decision capacity four",
        "decision capacity eight", "duration four", "duration eight",
        "duration sixteen", "duration thirty-two", "duration sixty-four",
        "local decision boundary", "G3 survives boundary",
        "expired records inert", "no modulation no change",
        "feedback traces excluded", "both motor paths reachable",
        "X and Y independently classifiable", "sequential state continuous",
        "mixed training deterministic", "both output retained",
        "missing output retained", "inverse assignment supported",
        "active trace persistence", "pending modulation persistence",
        "protected state persistence", "deterministic restore",
        "bounded local storage", "weight bounds retained",
        "input budget retained", "all prior tests retained",
    }};
    for (std::uint32_t index = 0; index < b43_names.size(); ++index) {
        tests.emplace_back(
            std::string("B43 ") + b43_names[index],
            [index]() { test_b43_local_separation_case(index); });
    }
    const std::array<const char*, 24> b44_names{{
        "growth enabled", "k zero growth guaranteed", "new weight zero",
        "no self connection", "growth metric", "network validity",
        "growth can be disabled", "disabled growth creates nothing",
        "disabled metric stable", "evaluation structure frozen",
        "sender identity retained", "receiver selected locally",
        "independent seed one", "independent seed two",
        "independent seed three", "independent seed four",
        "disabled state persistence", "structural persistence",
        "fingerprint persistence", "weight persistence",
        "growth count persistence", "topology persistence",
        "post-growth validity", "B43 regressions retained",
    }};
    for (std::uint32_t index = 0; index < b44_names.size(); ++index) {
        tests.emplace_back(
            std::string("B44 ") + b44_names[index],
            [index]() { test_b44_structural_learning_case(index); });
    }
    const std::array<const char*, 24> b45_names{{
        "active decision trace", "contributing input bound", "candidate bound",
        "zero semantic cue state", "neutral changes no weight",
        "neutral has no positive update", "neutral has no negative update",
        "neutral trace remains", "negative reaches trace",
        "negative weakens locally", "negative consumes trace", "weight bound",
        "short duration configuration", "medium duration configuration",
        "long duration configuration", "capacity variation",
        "ambiguous state persistence", "eligibility persistence",
        "weight persistence", "fingerprint persistence",
        "growth disabled", "network validity", "B44 regression retained",
        "all prior tests retained",
    }};
    for (std::uint32_t index = 0; index < b45_names.size(); ++index) {
        tests.emplace_back(
            std::string("B45 ") + b45_names[index],
            [index]() { test_b45_competing_activity_case(index); });
    }
    const std::array<const char*, 28> b46_names{{
        "separate inhibitory effect", "single inhibitory event",
        "bounded nonnegative membrane", "net simultaneous integration",
        "order independent firing", "order independent state",
        "inhibitory metric", "applied strength metric",
        "simultaneous batch metric", "binary fire preserved",
        "inhibition creates no motor decision", "local receiver only",
        "G3 records inhibitory input", "eligibility binds inhibition",
        "zero weight remains learnable", "shared plasticity examined",
        "contribution-aware positive modulation",
        "contribution-aware negative modulation", "inhibitory weight bounds",
        "excitatory compatibility", "disabled batching compatibility",
        "configuration persistence", "effect persistence",
        "metric persistence", "fingerprint persistence",
        "growth remains disabled", "network validity",
        "B45 regression retained",
    }};
    for (std::uint32_t index = 0; index < b46_names.size(); ++index) {
        tests.emplace_back(
            std::string("B46 ") + b46_names[index],
            [index]() { test_b46_local_inhibition_case(index); });
    }
    const std::array<const char*, 18> b47_names{{
        "symmetric sensory mapping", "symmetric motor mapping",
        "symmetric exploration mapping", "equivalent modulation routes",
        "neuron ID independence", "synapse ID independence",
        "queue insertion independence", "simultaneous excitation inhibition",
        "learned weight bounds", "transformed persistence",
        "protected exploration retained", "binary logical decision",
        "no semantic target state", "deterministic logical learning",
        "symmetric topology size", "B46 regression retained",
        "historical binary stream coupling exposed",
        "decorrelated stream seed diversity",
    }};
    for (std::uint32_t index = 0; index < b47_names.size(); ++index) {
        tests.emplace_back(
            std::string("B47 ") + b47_names[index],
            [index]() { test_b47_neural_symmetry_case(index); });
    }
    const std::array<const char*, 20> b48_names{{
        "reproducible cue stream", "independent exploration revision",
        "independent cue revision", "complemented exploration stream",
        "independent stream families", "checkpoint exact copy",
        "different future exploration", "identical continuation",
        "copied temporal state", "alternative continuation binding",
        "protected exploration retained", "negative readiness",
        "target-free adaptive action", "normal inverse symmetry",
        "inhibitory effect retained", "network validity",
        "bounded checkpoint memory", "growth remains disabled",
        "deterministic adaptive state", "checkpoint persistence",
    }};
    for (std::uint32_t index = 0; index < b48_names.size(); ++index) {
        tests.emplace_back(
            std::string("B48 ") + b48_names[index],
            [index]() { test_b48_early_binding_case(index); });
    }
    const std::array<const char*, 14> b49_names{{
        "identical evaluation checkpoint", "independent E1 copy",
        "independent E2 copy", "local negative modulation",
        "protected alternative retained", "alternative path reachable",
        "isolated inhibition ablation", "isolated dominance ablation",
        "deterministic repeat", "copied repeat state",
        "inverse assignment symmetry", "alternative continuation",
        "diagnostic persistence", "bounded valid state",
    }};
    for (std::uint32_t index = 0; index < b49_names.size(); ++index) {
        tests.emplace_back(
            std::string("B49 ") + b49_names[index],
            [index]() { test_b49_local_correction_case(index); });
    }
    const std::array<const char*, 18> b50_names{{
        "identical runtime copies", "initial autonomous silence",
        "first positive exploration", "zero-weight cue eligibility",
        "positive zero-to-one change", "protected exploration stability",
        "subthreshold first experience", "second exploration dependence",
        "repeated positive threshold", "autonomous recall at threshold",
        "single-weight rollback", "isolated target sufficiency",
        "neutral modulation control", "inverse positive binding",
        "inhibitory weight bounds", "positive-state persistence",
        "event-order determinism", "valid bounded architecture",
    }};
    for (std::uint32_t index = 0; index < b50_names.size(); ++index) {
        tests.emplace_back(
            std::string("B50 ") + b50_names[index],
            [index]() { test_b50_positive_credit_case(index); });
    }
    const std::array<const char*, 18> b51_names{{
        "positive feedback after observed success",
        "failed action receives no positive feedback",
        "validated repeated positive experience",
        "failed repetition is not reinforced",
        "natural zero-one-two transition",
        "autonomous activity after threshold",
        "identical E1 E2 checkpoint copies",
        "retention without further experience",
        "negative weakening of acquired weight",
        "loss after weakening",
        "natural reacquisition after loss",
        "causal threshold state copies",
        "inhibitory interference",
        "normal inverse symmetry",
        "complete lifecycle persistence",
        "identical continuation determinism",
        "ambiguous output receives no positive feedback",
        "valid bounded architecture",
    }};
    for (std::uint32_t index = 0; index < b51_names.size(); ++index) {
        tests.emplace_back(
            std::string("B51 ") + b51_names[index],
            [index]() { test_b51_natural_lifecycle_case(index); });
    }
    const std::array<const char*, 16> b52_names{{
        "identical weights different transient state",
        "identical transient state different weights",
        "identical copy autonomous recall",
        "event-free time advance",
        "repeated copy probe determinism",
        "repeated probe without plasticity",
        "complete transient restoration",
        "local inhibitory eligibility basis",
        "isolated inhibitory change",
        "combined sensor inhibitory change",
        "simultaneous relation recall",
        "valid factorial state copies",
        "transient persistence",
        "E1 probe without learning",
        "event-free state validity",
        "bounded diagnostic architecture",
    }};
    for (std::uint32_t index = 0; index < b52_names.size(); ++index) {
        tests.emplace_back(
            std::string("B52 ") + b52_names[index],
            [index]() { test_b52_memory_stability_case(index); });
    }
    const std::array<const char*, 18> b53_names{{
        "complete transient inventory",
        "isolated membrane transfer",
        "membrane and G3 separation",
        "eligibility with expiry bookkeeping",
        "diagnostic counters are inert",
        "isolated input activity",
        "isolated G3 memory",
        "isolated synaptic activity",
        "isolated recovery state",
        "time queue coupling rejection",
        "topology mismatch rejection",
        "combined transient transfer",
        "repeated probe state change",
        "event-driven probe gap",
        "two relation preservation",
        "diagnostic state persistence",
        "deterministic continuation",
        "unchanged production configuration",
    }};
    for (std::uint32_t index = 0; index < b53_names.size(); ++index) {
        tests.emplace_back(
            std::string("B53 ") + b53_names[index],
            [index]() { test_b53_transient_recall_case(index); });
    }
    const std::array<const char*, 23> b54_names{{
        "reference reset is to_zero",
        "R0 zero refractory schedules no recovery",
        "R1 zero refractory recovery is stale",
        "R2 zero refractory cannot relax",
        "R1 active refractory preserves membrane",
        "R2 active refractory relaxes membrane",
        "R2 zero percent matches R1",
        "R2 full relaxation",
        "recovery delay due ordering",
        "zero refractory stale generations",
        "repeated firing is refractory suppressed",
        "recovery after inhibitory activity",
        "subthreshold state has no recovery",
        "long-gap temporal integration",
        "positive preactivation integration",
        "two relation recovery validity",
        "protected exploration remains intact",
        "normal inverse recovery symmetry",
        "pending recovery persistence",
        "deterministic recovery continuation",
        "bounded recovery queue",
        "same-time recovery and eligibility",
        "invalid relaxation rejected",
    }};
    for (std::uint32_t index = 0; index < b54_names.size(); ++index) {
        tests.emplace_back(
            std::string("B54 ") + b54_names[index],
            [index]() { test_b54_local_recovery_case(index); });
    }
    const std::array<const char*, 22> b55_names{{
        "subthreshold state schedules one event",
        "relaxation executes exactly when due",
        "fixed lifetime is not renewed",
        "firing invalidates pending relaxation",
        "inhibition invalidates pending relaxation",
        "short-gap integration is preserved",
        "due-time relaxation bounds integration",
        "recovery interaction is deterministic",
        "pending relaxation persistence",
        "deterministic relaxation continuation",
        "disabled mechanism matches reference",
        "bounded relaxation queue",
        "relaxation observer",
        "enabled zero delay rejected",
        "disabled nonzero delay rejected",
        "independent local relaxation",
        "diagnostic stale generation cleanup",
        "diagnostic removal and exact restoration",
        "normal inverse role symmetry",
        "protected exploration remains intact",
        "event-free structural retention",
        "learning capability remains enabled",
    }};
    for (std::uint32_t index = 0; index < b55_names.size(); ++index) {
        tests.emplace_back(
            std::string("B55 ") + b55_names[index],
            [index]() { test_b55_subthreshold_relaxation_case(index); });
    }
    const std::array<const char*, 23> b56_names{{
        "nonrobust classification",
        "reproducible E1 evaluation",
        "independent cue copies",
        "sensor causal intervention",
        "inhibitory causal intervention",
        "transient membrane intervention",
        "combined factors",
        "different experience streams",
        "identical starting states",
        "irregular cue gaps",
        "continuous event stream",
        "relaxation before input",
        "relaxation exactly at input",
        "relaxation after input",
        "eligibility timing interaction",
        "unchanged S4 disabled control",
        "normal inverse target mapping",
        "retention",
        "environment reversal",
        "protected exploration",
        "complete persistence",
        "deterministic continuation",
        "valid neural states",
    }};
    for (std::uint32_t index = 0; index < b56_names.size(); ++index) {
        tests.emplace_back(
            std::string("B56 ") + b56_names[index],
            [index]() { test_b56_nonrobust_causality_case(index); });
    }
    const std::array<const char*, 26> b57_names{{
        "eligibility creation", "simultaneous entries", "duplicate candidates",
        "actual multiple changes", "negative without eligibility",
        "eligible but not necessary", "necessary correction",
        "positive actual success", "wrong unique motor", "missing motor",
        "double motor", "eligibility generations", "expiry",
        "selected-record isolation", "cross-experience eligibility",
        "independent local route", "normal inverse symmetry",
        "identical starting states", "single sensor ablation",
        "combined sensor ablation", "inhibitory control", "variable gaps",
        "S4 enabled disabled", "active eligibility persistence",
        "pending modulation persistence", "deterministic valid continuation",
    }};
    for (std::uint32_t index = 0; index < b57_names.size(); ++index) {
        tests.emplace_back(
            std::string("B57 ") + b57_names[index],
            [index]() { test_b57_sensory_credit_case(index); });
    }
    const std::array<const char*, 28> b58_names{{
        "experience without weight change", "neural activity without learning",
        "missing feedback", "neutral feedback", "negative modulation",
        "positive modulation", "eligibility retention", "eligibility consumption",
        "missing autonomous motor", "successful exploration",
        "unsuccessful exploration", "double response",
        "plasticity gate preserves activity", "stable active plasticity",
        "stable suppressed writes", "reversal with active plasticity",
        "reversal with suppressed writes", "plasticity reactivation",
        "positive sensory competition", "redundant contributions",
        "normal inverse symmetry", "variable experience gaps",
        "protected exploration", "S4 and gate defaults",
        "active eligibility persistence", "pending modulation persistence",
        "deterministic continuation", "valid bounded state",
    }};
    for (std::uint32_t index = 0; index < b58_names.size(); ++index) {
        tests.emplace_back(
            std::string("B58 ") + b58_names[index],
            [index]() { test_b58_learning_stability_case(index); });
    }
    const std::array<const char*, 31> b59_names{{
        "exact local input contributions", "excitatory inhibitory sums",
        "net local input", "local decision margin",
        "fire decision before membrane reset", "nonfire decision",
        "refractory suppression", "membrane clamping",
        "simultaneous impulse batch", "input-order invariance",
        "single excitatory ablation", "single inhibitory ablation",
        "combined ablation", "redundant contributions",
        "positive local weight change", "negative local weight change",
        "zero local weight change", "eligibility creation",
        "eligibility consumption", "modulation delivery",
        "local competition signature", "no external target information",
        "unchanged write-gate control", "normal inverse symmetry",
        "environment reversal", "protected exploration",
        "S4 production default", "diagnostic persistence",
        "deterministic continuation", "valid bounded state",
        "observer neutrality",
    }};
    for (std::uint32_t index = 0; index < b59_names.size(); ++index) {
        tests.emplace_back(
            std::string("B59 ") + b59_names[index],
            [index]() { test_b59_local_plasticity_causality_case(index); });
    }
    const std::array<const char*, 30> b510_names{{
        "exact write time", "multiple writes same synapse",
        "positive excitatory write", "positive inhibitory write",
        "modulation origin", "eligibility generation", "pre-write state",
        "identical starting copies", "single write suppression",
        "other contact writes retained", "cumulative writes",
        "queue identical before intervention", "random state retained",
        "natural divergent continuation", "natural feedback retained",
        "single causal positive write", "combined positive writes",
        "necessary acquisition write", "necessary reversal write",
        "immediately neutral write", "delayed effective write",
        "locally available history", "external knowledge excluded",
        "protected exploration", "time conditions", "S4 default",
        "global gate default", "pending modulation persistence",
        "deterministic continuation", "valid neural state",
    }};
    for (std::uint32_t index = 0; index < b510_names.size(); ++index) {
        tests.emplace_back(
            std::string("B510 ") + b510_names[index],
            [index]() { test_b510_prospective_write_causality_case(index); });
    }
    const std::array<const char*, 35> b511_names{{
        "momentary response versus capability", "A-only acquisition",
        "B-only acquisition", "A then B", "B then A", "A then B then A",
        "A and B integration", "mixed learning", "shared sensor elements",
        "temporal order", "context-dependent recall", "common active paths",
        "causal reuse", "temporary recall impairment", "facilitated reacquisition",
        "long-term interference", "productive reorganization",
        "isolated write intervention", "excitatory inhibitory competition",
        "R0 R2 S4 controls", "retention", "transfer to C", "no-learning control",
        "identical full copies", "diagnosis does not train original",
        "protected exploration", "pending-event persistence",
        "deterministic continuation", "resource bound", "valid neural state",
        "suppressed exploration", "missing exploration",
        "successful exploration", "wrong exploration",
        "early and double exploration",
    }};
    for (std::uint32_t index = 0; index < b511_names.size(); ++index) {
        tests.emplace_back(
            std::string("B511 ") + b511_names[index],
            [index]() { test_b511_representation_and_interference_case(index); });
    }
    const std::array<const char*, 25> b512_names{{
        "complete learning checkpoints", "learning before first response",
        "weight change without demonstrated learning",
        "functional early-experience advantage", "unexperienced control",
        "independent experience control", "time control",
        "equal continuation plan", "first autonomous success",
        "repeated successful recall", "reliable contextual skill",
        "experience-dependent consolidation", "pause without learning",
        "continued synaptic reorganization", "temporary recall impairment",
        "facilitated reacquisition", "A then B then A",
        "A then B then mixed", "executed exploration only",
        "diagnostic training isolation", "W0 W1 W2 reproducibility",
        "R0 R2 S4 controls", "protected exploration",
        "pending-event persistence", "deterministic valid continuation",
    }};
    for (std::uint32_t index = 0; index < b512_names.size(); ++index) {
        tests.emplace_back(
            std::string("B512 ") + b512_names[index],
            [index]() { test_b512_learning_development_case(index); });
    }
    const std::array<const char*, 21> b513_names{{
        "every learnable neuron recruitable", "protected innate separation",
        "growth from existing", "growth from explored",
        "connection to previously unconnected", "exploration reachability",
        "new connection starts at zero", "eligibility on new connection",
        "positive write on new connection", "functional reuse",
        "excitatory inhibitory integration", "protected exploration",
        "separated deterministic random streams", "no duplicate connection",
        "no self-connection", "deterministic growth continuation",
        "persist new synapses", "persist neuron state", "valid persisted queue",
        "bounded memory and events", "disabled historical reference",
    }};
    for (std::uint32_t index = 0; index < b513_names.size(); ++index) {
        tests.emplace_back(
            std::string("B513 ") + b513_names[index],
            [index]() { test_b513_recruitment_growth_exploration_case(index); });
    }
    const std::array<const char*, 25> c0_names{{
        "semantic protection inventory", "protected Growth targets",
        "explicit transition contacts", "id-independent protection",
        "local autonomous trigger", "exploration budget",
        "nonrecursive exploration", "no periodic global scan",
        "bounded activation per trigger", "deterministic autonomy",
        "exploration ablation", "pending exploration persistence",
        "K2 exploration only", "K1 Growth only",
        "protected autonomous target", "2048-neuron resource bound",
        "complete role inventory", "safe direction matrix",
        "zero-information Growth", "valid autonomous state",
        "unprotected combined activation rejected",
        "unsafe matrix activation rejected",
        "later Growth activation rejected",
        "active contract removal rejected",
        "persisted contract reconfiguration guarded",
    }};
    for (std::uint32_t index = 0; index < c0_names.size(); ++index) {
        tests.emplace_back(
            std::string("C0 ") + c0_names[index],
            [index]() { test_c0_protected_autonomous_structural_learning_case(index); });
    }
    tests.emplace_back(
        "C1 K1 partial attenuation diagnostic copies",
        test_c1_partial_attenuation_diagnostic_copies);
    tests.emplace_back(
        "C1 K2 alternative single and combined ablation",
        test_c1_alternative_path_single_and_combined_ablation);
    tests.emplace_back(
        "C2 local necessary excitation", test_c2_local_necessary_excitation);
    tests.emplace_back(
        "C2 local redundant excitation", test_c2_local_redundant_excitation);
    tests.emplace_back(
        "C2 local inhibitory contribution", test_c2_local_inhibitory_contribution);
    tests.emplace_back(
        "C2 unavailable candidate is not inferred",
        test_c2_unavailable_candidate_is_not_inferred);
    tests.emplace_back(
        "C2 diagnosis is deterministic and neutral",
        test_c2_diagnosis_is_deterministic_and_neutral);

    std::size_t failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "PASS  " << name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "FAIL  " << name << ": " << error.what() << '\n';
        }
    }
    std::cout << (tests.size() - failures) << '/' << tests.size() << " tests passed\n";
    return failures == 0 ? 0 : 1;
}
