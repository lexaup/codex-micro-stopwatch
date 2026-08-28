import C152AudioCore
import Foundation

final class BridgeUndoRuntime {
    typealias Sender = (UInt64, UndoControlMessage) -> Void

    private let coordinator: UndoCoordinator
    private let sender: Sender
    private var activeSessionID: UInt64?

    init(coordinator: UndoCoordinator, sender: @escaping Sender) {
        self.coordinator = coordinator
        self.sender = sender
    }

    func start(sessionID: UInt64, generation: UInt32) {
        if let previousSessionID = activeSessionID {
            emit(coordinator.invalidate(reason: .newVoice),
                 sessionID: previousSessionID)
        }
        activeSessionID = sessionID
        emit(coordinator.beginVoice(generation: generation),
             sessionID: sessionID)
    }

    func tailComplete(sessionID: UInt64) {
        guard activeSessionID == sessionID else { return }
        emit(coordinator.tailComplete(generation: currentGeneration),
             sessionID: sessionID)
    }

    func request(sessionID: UInt64, generation: UInt32, nonce: UInt32) {
        guard activeSessionID == sessionID else { return }
        emit(coordinator.request(generation: generation, nonce: nonce),
             sessionID: sessionID)
    }

    func inputInvalidated(sessionID: UInt64,
                          generation: UInt32,
                          reason: InputInvalidationReason) {
        guard activeSessionID == sessionID,
              generation == currentGeneration else { return }
        _ = coordinator.invalidate(reason: reason)
    }

    func tick() {
        guard let activeSessionID else { return }
        emit(coordinator.tick(), sessionID: activeSessionID)
    }

    func transportReset() {
        _ = coordinator.invalidate(reason: .reconnect)
        activeSessionID = nil
    }

    private var currentGeneration: UInt32 {
        coordinator.activeGeneration
    }

    private func emit(_ actions: [UndoCoordinatorAction], sessionID: UInt64) {
        for action in actions {
            switch action {
            case let .eligible(generation):
                sender(sessionID, .eligible(generation: generation))
            case let .result(generation, nonce, code):
                sender(sessionID, .result(generation: generation,
                                          nonce: nonce, code: code))
            case let .invalidated(generation, reason):
                sender(sessionID, .invalidated(generation: generation,
                                               reason: reason))
            }
        }
    }
}
