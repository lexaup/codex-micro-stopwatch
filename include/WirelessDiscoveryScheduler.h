#pragma once

#include <cstdint>

namespace wireless_discovery_scheduler {

struct Endpoint {
  std::uint32_t address = 0;
  std::uint16_t port = 0;

  bool valid() const { return address != 0 && port != 0; }
};

enum class State : std::uint8_t { Idle, Running, Matched, Failed };
enum class Action : std::uint8_t {
  None,
  StartWorker,
  ApplyEndpoint,
  ScheduleRetry,
};

struct Outcome {
  Action action = Action::None;
  Endpoint endpoint{};
};

class Scheduler {
 public:
  Action request() {
    if (state_ != State::Idle) return Action::None;
    state_ = State::Running;
    return Action::StartWorker;
  }

  void complete(Endpoint endpoint) {
    if (state_ != State::Running) return;
    endpoint_ = endpoint;
    state_ = endpoint.valid() ? State::Matched : State::Failed;
  }

  void fail() {
    if (state_ == State::Running) state_ = State::Failed;
  }

  void cancelAfterWorker() { fail(); }

  Outcome poll() {
    if (state_ == State::Matched) {
      const Endpoint endpoint = endpoint_;
      reset();
      return {Action::ApplyEndpoint, endpoint};
    }
    if (state_ == State::Failed) {
      reset();
      return {Action::ScheduleRetry, {}};
    }
    return {};
  }

  State state() const { return state_; }

 private:
  void reset() {
    state_ = State::Idle;
    endpoint_ = {};
  }

  State state_ = State::Idle;
  Endpoint endpoint_{};
};

}  // namespace wireless_discovery_scheduler
