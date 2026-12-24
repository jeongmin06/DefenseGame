#include "defense_game/player_actor_registry.hpp"

#include <stdexcept>

namespace defense_game {
namespace {

bool is_ascii_whitespace(char value) {
    return value == ' ' || value == '\t' || value == '\n' ||
           value == '\r' || value == '\f' || value == '\v';
}

std::string normalize_user_id(std::string_view user_id) {
    while (!user_id.empty() && is_ascii_whitespace(user_id.front())) user_id.remove_prefix(1);
    while (!user_id.empty() && is_ascii_whitespace(user_id.back())) user_id.remove_suffix(1);
    if (user_id.empty()) throw std::invalid_argument("userId is required");
    return std::string(user_id);
}

} // namespace

std::shared_ptr<cpp_actor_core::ActorMailbox> PlayerActorRegistry::get(std::string_view user_id) {
    auto normalized = normalize_user_id(user_id);
    std::lock_guard lock(mutex_);
    auto existing = actors_.find(normalized);
    if (existing != actors_.end()) return existing->second;
    auto actor = runtime_.create_actor();
    actors_.emplace(std::move(normalized), actor);
    return actor;
}

} // namespace defense_game
