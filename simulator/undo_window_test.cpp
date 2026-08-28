#include <array>
#include <cassert>
#include <cstdint>

#include "UndoWindow.h"

int main() {
  using undo_window::ApplyResult;
  using undo_window::Request;
  using undo_window::State;
  using undo_window::Window;
  using wireless_undo::InvalidationReason;
  using wireless_undo::ResultCode;

  {
    Window window;
    Request request{};
    assert(window.state() == State::Inactive);
    window.beginVoice(7);
    assert(window.generation() == 7);
    assert(!window.eligible());
    window.finishVoice(7);
    assert(window.state() == State::WaitingEligibility);
    assert(!window.markEligible(6, 1000));
    assert(window.markEligible(7, 1000));
    assert(window.state() == State::Eligible);
    assert(window.eligible());
    assert(!window.request(1001, 0, request));
    assert(window.request(1001, 0xA1A2A3A4U, request));
    assert(request.generation == 7);
    assert(request.nonce == 0xA1A2A3A4U);
    assert(window.state() == State::Requested);
    assert(window.applyResult(6, request.nonce, ResultCode::Success) ==
           ApplyResult::Ignored);
    assert(window.applyResult(7, request.nonce + 1, ResultCode::Success) ==
           ApplyResult::Ignored);
    assert(window.applyResult(7, request.nonce, ResultCode::Success) ==
           ApplyResult::Success);
    assert(window.state() == State::Succeeded);
    assert(window.applyResult(7, request.nonce, ResultCode::Success) ==
           ApplyResult::Ignored);
    assert(!window.request(1002, 9, request));
  }

  {
    Window window;
    window.beginVoice(10);
    window.finishVoice(9);
    assert(window.state() == State::Inactive);
    window.finishVoice(10);
    assert(window.markEligible(10, 2000));
    assert(!window.update(61999));
    assert(window.update(62000));
    assert(window.state() == State::Failed);
    assert(!window.eligible());
  }

  {
    Window window;
    Request request{};
    window.beginVoice(101);
    window.finishVoice(101);
    assert(window.markEligible(101, 1000));
    assert(!window.request(61000, 55, request));
    assert(window.state() == State::Failed);
  }

  {
    Window window;
    Request request{};
    window.beginVoice(11);
    window.finishVoice(11);
    assert(window.markEligible(11, 3000));
    assert(window.request(3500, 99, request));
    assert(!window.update(4999));
    assert(window.update(5000));
    assert(window.state() == State::Failed);
    assert(window.applyResult(11, 99, ResultCode::Success) ==
           ApplyResult::Ignored);
  }

  {
    constexpr std::array<InvalidationReason, 6> reasons{
        InvalidationReason::NewVoice,
        InvalidationReason::Send,
        InvalidationReason::Sleep,
        InvalidationReason::Reconnect,
        InvalidationReason::Timeout,
        InvalidationReason::HostStateChanged,
    };
    for (const auto reason : reasons) {
      Window window;
      window.beginVoice(12);
      window.finishVoice(12);
      assert(window.markEligible(12, 4000));
      assert(window.invalidate(reason));
      assert(window.state() == State::Inactive);
      assert(!window.invalidate(reason));
    }
  }

  {
    Window window;
    Request request{};
    window.beginVoice(13);
    window.finishVoice(13);
    assert(window.markEligible(13, UINT32_MAX - 1000U));
    assert(!window.update(UINT32_MAX - 500U));
    assert(window.request(UINT32_MAX - 200U, 123, request));
    assert(!window.update(1000U));
    assert(window.update(1300U));
    assert(window.state() == State::Failed);
  }

  {
    Window window;
    Request request{};
    window.beginVoice(20);
    window.finishVoice(20);
    assert(window.markEligible(20, 10));
    assert(window.request(20, 88, request));
    assert(window.applyResult(20, 88, ResultCode::Rejected) ==
           ApplyResult::Rejected);
    assert(window.state() == State::Failed);

    window.beginVoice(21);
    window.finishVoice(21);
    assert(window.markEligible(21, 30));
    assert(window.request(40, 89, request));
    assert(window.applyResult(21, 89, ResultCode::Failed) ==
           ApplyResult::Failed);
    assert(window.state() == State::Failed);
  }
}
