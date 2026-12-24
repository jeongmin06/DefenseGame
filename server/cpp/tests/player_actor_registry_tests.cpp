#include "defense_game/player_actor_registry.hpp"

#include <iostream>
#include <stdexcept>

int main() {
    try {
        cpp_actor_core::ActorRuntime runtime(2);
        defense_game::PlayerActorRegistry players(runtime);
        auto player = players.get("  guest_123  ");
        if (player != players.get("guest_123")) throw std::runtime_error("same user got two actors");
        if (player == players.get("Guest_123")) throw std::runtime_error("user IDs lost case sensitivity");
        bool rejected = false;
        try {
            players.get(" \t ");
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("empty user ID was accepted");
        auto result = player->ask([](cpp_actor_core::CancellationToken) { return 42; });
        if (result.get() != 42) throw std::runtime_error("actor did not execute");
        std::cout << "Player actor registry tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Player actor registry test failed: " << error.what() << '\n';
        return 1;
    }
}
