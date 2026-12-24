#include "defense_game/actor_runtime.hpp"

#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using defense_game::ActorCancelled;
using defense_game::ActorRuntime;
using defense_game::CancellationSource;
using defense_game::CancellationToken;

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template <typename Future>
void require_ready(Future& future) {
    require(future.wait_for(2s) == std::future_status::ready, "future timed out");
}

template <typename Future>
void require_cancelled(Future& future) {
    require_ready(future);
    try {
        future.get();
    } catch (const ActorCancelled&) {
        return;
    }
    throw std::runtime_error("future was not cancelled");
}

void fifo_and_single_execution() {
    ActorRuntime runtime(4);
    auto actor = runtime.create_actor();
    std::atomic<int> active{0};
    std::vector<int> order;
    std::vector<std::future<int>> results;
    for (int index = 0; index < 40; ++index) {
        results.push_back(actor->ask([&, index](CancellationToken) {
            require(active.fetch_add(1) == 0, "same actor ran concurrently");
            order.push_back(index);
            active.fetch_sub(1);
            return index;
        }));
    }
    for (int index = 0; index < 40; ++index) {
        require_ready(results[index]);
        require(results[index].get() == index, "wrong result");
        require(order[index] == index, "FIFO order changed");
    }
}

void distinct_actors_can_overlap() {
    ActorRuntime runtime(2);
    auto first = runtime.create_actor();
    auto second = runtime.create_actor();
    std::promise<void> release;
    auto released = release.get_future().share();
    std::atomic<int> entered{0};
    auto action = [&](CancellationToken) {
        entered.fetch_add(1);
        released.wait();
        return 7;
    };
    auto a = first->ask(action);
    auto b = second->ask(action);
    auto deadline = std::chrono::steady_clock::now() + 2s;
    while (entered.load() != 2 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
    bool overlapped = entered.load() == 2;
    release.set_value();
    require(overlapped, "different actors did not overlap");
    require(a.get() == 7 && b.get() == 7, "wrong parallel result");
}

void failure_does_not_stop_worker() {
    ActorRuntime runtime(1);
    auto actor = runtime.create_actor();
    auto failed = actor->ask([](CancellationToken) -> int { throw std::runtime_error("expected"); });
    auto next = actor->ask([](CancellationToken) { return 42; });
    try {
        failed.get();
        throw std::runtime_error("failure was lost");
    } catch (const std::runtime_error& error) {
        require(std::string(error.what()) == "expected", "wrong exception");
    }
    require(next.get() == 42, "worker stopped after exception");
}

void busy_actor_yields_to_another() {
    ActorRuntime runtime(1);
    auto busy = runtime.create_actor();
    auto other = runtime.create_actor();
    std::promise<void> entered;
    auto entered_future = entered.get_future();
    std::promise<void> release;
    auto released = release.get_future().share();
    std::vector<int> order;
    auto first = busy->ask([&](CancellationToken) {
        entered.set_value();
        released.wait();
        order.push_back(1);
    });
    require_ready(entered_future);
    auto second = busy->ask([&](CancellationToken) { order.push_back(3); });
    auto separate = other->ask([&](CancellationToken) { order.push_back(2); });
    release.set_value();
    first.get();
    second.get();
    separate.get();
    require(order == std::vector<int>({1, 2, 3}), "busy actor monopolized the worker");
}

void cancellation_preserves_action_order() {
    ActorRuntime runtime(1);
    auto actor = runtime.create_actor();
    std::promise<void> entered;
    auto entered_future = entered.get_future();
    std::promise<void> release;
    auto released = release.get_future().share();
    CancellationSource request;
    std::atomic<bool> first_finished{false};
    auto first = actor->ask([&](CancellationToken) {
        entered.set_value();
        released.wait();
        first_finished = true;
        return 1;
    }, request.token());
    require_ready(entered_future);
    auto second = actor->ask([&](CancellationToken) {
        require(first_finished.load(), "next action started before cancelled action ended");
        return 2;
    });
    request.cancel();
    require_cancelled(first);
    require(second.wait_for(20ms) != std::future_status::ready, "next action ran early");
    release.set_value();
    require(second.get() == 2, "next action failed");
}

void pending_cancellation_and_shutdown() {
    ActorRuntime runtime(1);
    auto actor = runtime.create_actor();
    std::promise<void> entered;
    auto entered_future = entered.get_future();
    auto running = actor->ask([&](CancellationToken stop) {
        entered.set_value();
        while (!stop.cancelled()) std::this_thread::sleep_for(1ms);
        return 1;
    });
    require_ready(entered_future);
    CancellationSource request;
    std::atomic<bool> pending_ran{false};
    auto pending = actor->ask([&](CancellationToken) {
        pending_ran = true;
        return 2;
    }, request.token());
    request.cancel();
    require_cancelled(pending);
    auto on_shutdown = actor->ask([&](CancellationToken) {
        pending_ran = true;
        return 3;
    });
    runtime.stop();
    require_cancelled(running);
    require_cancelled(on_shutdown);
    require(!pending_ran.load(), "cancelled queued action ran");
    auto after_stop = actor->ask([](CancellationToken) { return 4; });
    require_cancelled(after_stop);
}

} // namespace

int main() {
    try {
        fifo_and_single_execution();
        distinct_actors_can_overlap();
        failure_does_not_stop_worker();
        busy_actor_yields_to_another();
        cancellation_preserves_action_order();
        pending_cancellation_and_shutdown();
        std::cout << "Actor runtime tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Actor runtime test failed: " << error.what() << '\n';
        return 1;
    }
}
