#include "defense_game/actor_runtime.hpp"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace defense_game {

class CancellationState {
public:
    struct Callback {
        std::mutex mutex;
        std::function<void()> function;
    };

    std::mutex mutex;
    bool cancelled = false;
    std::vector<std::weak_ptr<Callback>> callbacks;
};

CancellationRegistration::CancellationRegistration(std::shared_ptr<void> callback)
    : callback_(std::move(callback)) {}

CancellationRegistration::~CancellationRegistration() {
    auto callback = std::static_pointer_cast<CancellationState::Callback>(callback_);
    std::lock_guard lock(callback->mutex);
    callback->function = {};
}

CancellationSource::CancellationSource() : state_(std::make_shared<CancellationState>()) {}

bool CancellationToken::cancelled() const {
    std::lock_guard lock(state_->mutex);
    return state_->cancelled;
}

std::unique_ptr<CancellationRegistration> CancellationToken::on_cancel(
    std::function<void()> callback) const {
    auto slot = std::make_shared<CancellationState::Callback>();
    slot->function = std::move(callback);
    bool invoke_now = false;
    {
        std::lock_guard lock(state_->mutex);
        if (state_->cancelled) invoke_now = true;
        else {
            std::erase_if(state_->callbacks, [](const auto& existing) { return existing.expired(); });
            state_->callbacks.push_back(slot);
        }
    }
    if (invoke_now) slot->function();
    return std::unique_ptr<CancellationRegistration>(new CancellationRegistration(std::move(slot)));
}

void CancellationSource::cancel() {
    std::vector<std::shared_ptr<CancellationState::Callback>> callbacks;
    {
        std::lock_guard lock(state_->mutex);
        if (state_->cancelled) return;
        state_->cancelled = true;
        for (auto& weak_callback : state_->callbacks) {
            if (auto callback = weak_callback.lock()) callbacks.push_back(std::move(callback));
        }
        state_->callbacks.clear();
    }
    for (auto& callback : callbacks) {
        std::lock_guard lock(callback->mutex);
        if (callback->function) callback->function();
    }
}

struct ActorMailbox::Queue {
    std::mutex mutex;
    std::deque<std::shared_ptr<ActorMessageBase>> messages;
    bool scheduled = false;
    bool closed = false;
};

class ActorRuntimeState {
public:
    CancellationToken stop_token() const { return stopping_source.token(); }

    bool schedule(const std::shared_ptr<ActorMailbox>& actor) {
        std::lock_guard lock(mutex);
        if (stopping) return false;
        ready.push_back(actor);
        ready_available.notify_one();
        return true;
    }

    std::shared_ptr<ActorMailbox> take_ready() {
        std::unique_lock lock(mutex);
        ready_available.wait(lock, [this] { return stopping || !ready.empty(); });
        if (stopping) return {};
        auto actor = std::move(ready.front());
        ready.pop_front();
        return actor;
    }

    std::mutex mutex;
    std::condition_variable ready_available;
    std::deque<std::shared_ptr<ActorMailbox>> ready;
    std::vector<std::weak_ptr<ActorMailbox>> actors;
    CancellationSource stopping_source;
    bool stopping = false;
};

struct ActorRuntime::Workers {
    std::vector<std::thread> threads;
};

ActorMailbox::ActorMailbox(std::shared_ptr<ActorRuntimeState> state, CancellationToken runtime_stop)
    : state_(state), runtime_stop_(runtime_stop), queue_(std::make_unique<Queue>()) {}

ActorMailbox::~ActorMailbox() = default;

void ActorMailbox::post(const std::shared_ptr<ActorMessageBase>& message) {
    bool schedule_now = false;
    {
        std::lock_guard lock(queue_->mutex);
        if (queue_->closed) {
            message->cancel();
            return;
        }
        queue_->messages.push_back(message);
        if (!queue_->scheduled) {
            queue_->scheduled = true;
            schedule_now = true;
        }
    }
    if (schedule_now) {
        auto state = state_.lock();
        if (!state || !state->schedule(shared_from_this())) close();
    }
}

void ActorMailbox::run_one() {
    std::shared_ptr<ActorMessageBase> message;
    {
        std::lock_guard lock(queue_->mutex);
        if (queue_->closed || queue_->messages.empty()) {
            queue_->scheduled = false;
            return;
        }
        message = std::move(queue_->messages.front());
        queue_->messages.pop_front();
    }

    message->run();

    bool schedule_again = false;
    {
        std::lock_guard lock(queue_->mutex);
        if (!queue_->closed && !queue_->messages.empty()) {
            schedule_again = true;
        } else {
            queue_->scheduled = false;
        }
    }
    if (schedule_again) {
        auto state = state_.lock();
        if (!state || !state->schedule(shared_from_this())) close();
    }
}

void ActorMailbox::close() {
    std::deque<std::shared_ptr<ActorMessageBase>> pending;
    {
        std::lock_guard lock(queue_->mutex);
        if (queue_->closed) return;
        queue_->closed = true;
        pending.swap(queue_->messages);
    }
    for (const auto& message : pending) message->cancel();
}

ActorRuntime::ActorRuntime(unsigned int worker_count)
    : state_(std::make_shared<ActorRuntimeState>()), workers_(std::make_unique<Workers>()) {
    if (worker_count == 0) throw std::invalid_argument("worker_count must be positive");
    for (unsigned int index = 0; index < worker_count; ++index) {
        workers_->threads.emplace_back([state = state_] {
            while (auto actor = state->take_ready()) actor->run_one();
        });
    }
}

ActorRuntime::~ActorRuntime() { stop(); }

std::shared_ptr<ActorMailbox> ActorRuntime::create_actor() {
    std::lock_guard lock(state_->mutex);
    if (state_->stopping) throw ActorCancelled{};
    auto actor = std::shared_ptr<ActorMailbox>(new ActorMailbox(state_, state_->stop_token()));
    state_->actors.push_back(actor);
    return actor;
}

void ActorRuntime::stop() {
    if (!workers_) return;
    std::vector<std::shared_ptr<ActorMailbox>> actors;
    {
        std::lock_guard lock(state_->mutex);
        if (!state_->stopping) {
            state_->stopping = true;
            state_->ready.clear();
            for (auto& weak_actor : state_->actors) {
                if (auto actor = weak_actor.lock()) actors.push_back(std::move(actor));
            }
            state_->actors.clear();
        }
    }
    state_->stopping_source.cancel();
    for (auto& actor : actors) actor->close();
    state_->ready_available.notify_all();
    for (auto& thread : workers_->threads) {
        if (thread.joinable()) thread.join();
    }
    workers_.reset();
}

} // namespace defense_game
