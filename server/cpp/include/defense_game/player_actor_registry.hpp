#pragma once

#include "cpp_actor_core/actor_runtime.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace defense_game {

// DefenseGame owns the userId-to-Actor mapping; CppActorCore owns only execution.
class PlayerActorRegistry final {
public:
    explicit PlayerActorRegistry(cpp_actor_core::ActorRuntime& runtime) : runtime_(runtime) {}

    std::shared_ptr<cpp_actor_core::ActorMailbox> get(std::string_view user_id);

private:
    cpp_actor_core::ActorRuntime& runtime_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<cpp_actor_core::ActorMailbox>> actors_;
};

} // namespace defense_game
