#pragma once

#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace defense_game {

class ActorCancelled final : public std::runtime_error {
public:
    ActorCancelled() : std::runtime_error("Actor message cancelled") {}
};

class CancellationState;

class CancellationRegistration final {
public:
    ~CancellationRegistration();

private:
    friend class CancellationToken;
    explicit CancellationRegistration(std::shared_ptr<void> callback);
    std::shared_ptr<void> callback_;
};

class CancellationToken final {
public:
    bool cancelled() const;
    std::unique_ptr<CancellationRegistration> on_cancel(std::function<void()> callback) const;

private:
    friend class CancellationSource;
    explicit CancellationToken(std::shared_ptr<CancellationState> state) : state_(std::move(state)) {}
    std::shared_ptr<CancellationState> state_;
};

class CancellationSource final {
public:
    CancellationSource();
    CancellationToken token() const { return CancellationToken(state_); }
    void cancel();

private:
    std::shared_ptr<CancellationState> state_;
};

class ActorRuntimeState;

class ActorMessageBase {
public:
    virtual ~ActorMessageBase() = default;
    virtual void run() = 0;
    virtual void cancel() = 0;
};

template <typename Result>
class ActorMessage final : public ActorMessageBase {
public:
    using Action = std::function<Result(CancellationToken)>;

    ActorMessage(Action action, CancellationToken request_stop, CancellationToken runtime_stop)
        : action_(std::move(action)) {
        linked_callback_ = linked_stop_.token().on_cancel([this] {
            complete_exception(std::make_exception_ptr(ActorCancelled{}));
        });
        request_callback_ = request_stop.on_cancel([this] {
            linked_stop_.cancel();
        });
        runtime_callback_ = runtime_stop.on_cancel([this] {
            linked_stop_.cancel();
        });
    }

    ~ActorMessage() override {
        runtime_callback_.reset();
        request_callback_.reset();
        linked_callback_.reset();
    }

    std::future<Result> result() { return completion_.get_future(); }

    void run() override {
        if (linked_stop_.token().cancelled()) return;
        try {
            if constexpr (std::is_void_v<Result>) {
                action_(linked_stop_.token());
                if (!completed_.exchange(true)) completion_.set_value();
            } else {
                Result value = action_(linked_stop_.token());
                if (!completed_.exchange(true)) completion_.set_value(std::move(value));
            }
        } catch (...) {
            complete_exception(std::current_exception());
        }
    }

    void cancel() override { linked_stop_.cancel(); }

private:
    void complete_exception(std::exception_ptr error) {
        if (!completed_.exchange(true)) completion_.set_exception(std::move(error));
    }

    Action action_;
    std::promise<Result> completion_;
    std::atomic<bool> completed_{false};
    CancellationSource linked_stop_;
    std::unique_ptr<CancellationRegistration> linked_callback_;
    std::unique_ptr<CancellationRegistration> request_callback_;
    std::unique_ptr<CancellationRegistration> runtime_callback_;
};

class ActorMailbox final : public std::enable_shared_from_this<ActorMailbox> {
public:
    ~ActorMailbox();

    template <typename Action>
    auto ask(Action action, CancellationToken request_stop = CancellationSource{}.token())
        -> std::future<std::invoke_result_t<Action, CancellationToken>> {
        using Result = std::invoke_result_t<Action, CancellationToken>;
        auto state = state_.lock();
        if (!state) throw ActorCancelled{};
        auto message = std::make_shared<ActorMessage<Result>>(
            std::function<Result(CancellationToken)>(std::move(action)),
            request_stop, runtime_stop_);
        auto future = message->result();
        post(message);
        return future;
    }

private:
    friend class ActorRuntime;
    friend class ActorRuntimeState;
    ActorMailbox(std::shared_ptr<ActorRuntimeState> state, CancellationToken runtime_stop);
    void post(const std::shared_ptr<ActorMessageBase>& message);
    void run_one();
    void close();

    std::weak_ptr<ActorRuntimeState> state_;
    CancellationToken runtime_stop_;
    struct Queue;
    std::unique_ptr<Queue> queue_;
};

class ActorRuntime final {
public:
    explicit ActorRuntime(unsigned int worker_count);
    ~ActorRuntime();
    ActorRuntime(const ActorRuntime&) = delete;
    ActorRuntime& operator=(const ActorRuntime&) = delete;

    std::shared_ptr<ActorMailbox> create_actor();
    void stop();

private:
    std::shared_ptr<ActorRuntimeState> state_;
    struct Workers;
    std::unique_ptr<Workers> workers_;
};

} // namespace defense_game
