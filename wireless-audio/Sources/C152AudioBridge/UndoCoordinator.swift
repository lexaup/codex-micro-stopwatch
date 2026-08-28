import C152AudioCore
import Foundation

enum UndoCoordinatorAction: Equatable {
    case eligible(generation: UInt32)
    case result(generation: UInt32, nonce: UInt32, code: UndoResultCode)
    case invalidated(generation: UInt32, reason: InputInvalidationReason)
}

final class UndoCoordinator {
    private enum Phase {
        case recording
        case waitingRecognition
        case eligible
        case verifyingUndo
    }

    private let accessibility: ComposerAccessing
    private let targetBundleIdentifier: String
    private let now: () -> ContinuousClock.Instant
    private var phase: Phase?
    private var generation: UInt32 = 0
    private var requestNonce: UInt32 = 0
    private var beforeSnapshot: ComposerSnapshot?
    private var eligibleSnapshot: ComposerSnapshot?
    private var deadline: ContinuousClock.Instant?

    init(accessibility: ComposerAccessing,
         targetBundleIdentifier: String,
         now: @escaping () -> ContinuousClock.Instant) {
        self.accessibility = accessibility
        self.targetBundleIdentifier = targetBundleIdentifier
        self.now = now
    }

    var hasPendingWork: Bool { phase != nil }
    var activeGeneration: UInt32 { phase == nil ? 0 : generation }

    func beginVoice(generation: UInt32) -> [UndoCoordinatorAction] {
        var actions: [UndoCoordinatorAction] = []
        if phase != nil {
            actions.append(.invalidated(generation: self.generation,
                                        reason: .newVoice))
        }
        clear()
        guard generation != 0,
              accessibility.permissionStatus(prompt: true),
              let snapshot = try? accessibility.snapshot(
                  targetBundleIdentifier: targetBundleIdentifier) else {
            return actions
        }
        self.generation = generation
        beforeSnapshot = snapshot
        phase = .recording
        return actions
    }

    func tailComplete(generation: UInt32) -> [UndoCoordinatorAction] {
        guard phase == .recording, generation == self.generation else {
            return []
        }
        phase = .waitingRecognition
        deadline = now().advanced(by: .seconds(5))
        return []
    }

    func tick() -> [UndoCoordinatorAction] {
        guard let phase else { return [] }
        switch phase {
        case .recording:
            return []
        case .waitingRecognition:
            return tickWaitingRecognition()
        case .eligible:
            return tickEligible()
        case .verifyingUndo:
            return tickVerifyingUndo()
        }
    }

    func request(generation: UInt32,
                 nonce: UInt32) -> [UndoCoordinatorAction] {
        guard phase == .eligible,
              generation == self.generation,
              nonce != 0,
              let expected = eligibleSnapshot else {
            return []
        }

        guard let current = try? accessibility.snapshot(
                  targetBundleIdentifier: targetBundleIdentifier),
              current == expected else {
            clear()
            return [.result(generation: generation, nonce: nonce,
                            code: .rejected)]
        }

        requestNonce = nonce
        phase = .verifyingUndo
        deadline = now().advanced(by: .milliseconds(750))
        do {
            try accessibility.postUndo(toPID: current.pid)
            return []
        } catch {
            clear()
            return [.result(generation: generation, nonce: nonce,
                            code: .failed)]
        }
    }

    func invalidate(reason: InputInvalidationReason) -> [UndoCoordinatorAction] {
        guard phase != nil else { return [] }
        let activeGeneration = generation
        clear()
        return [.invalidated(generation: activeGeneration, reason: reason)]
    }

    private func tickWaitingRecognition() -> [UndoCoordinatorAction] {
        guard let before = beforeSnapshot else {
            return invalidate(reason: .hostStateChanged)
        }
        if isAtOrPastDeadline() {
            return invalidate(reason: .timeout)
        }
        guard let current = try? accessibility.snapshot(
                  targetBundleIdentifier: targetBundleIdentifier) else {
            return invalidate(reason: .hostStateChanged)
        }
        guard current.isSameElement(as: before) else {
            return invalidate(reason: .hostStateChanged)
        }
        guard current.valueDigest != before.valueDigest else { return [] }

        eligibleSnapshot = current
        phase = .eligible
        deadline = now().advanced(by: .seconds(60))
        return [.eligible(generation: generation)]
    }

    private func tickEligible() -> [UndoCoordinatorAction] {
        if isAtOrPastDeadline() {
            return invalidate(reason: .timeout)
        }
        guard let expected = eligibleSnapshot,
              let current = try? accessibility.snapshot(
                  targetBundleIdentifier: targetBundleIdentifier),
              current == expected else {
            return invalidate(reason: .hostStateChanged)
        }
        return []
    }

    private func tickVerifyingUndo() -> [UndoCoordinatorAction] {
        let activeGeneration = generation
        let nonce = requestNonce
        guard let before = beforeSnapshot,
              let current = try? accessibility.snapshot(
                  targetBundleIdentifier: targetBundleIdentifier) else {
            clear()
            return [.result(generation: activeGeneration, nonce: nonce,
                            code: .failed)]
        }
        if current == before {
            clear()
            return [.result(generation: activeGeneration, nonce: nonce,
                            code: .success)]
        }
        if isAtOrPastDeadline() {
            clear()
            return [.result(generation: activeGeneration, nonce: nonce,
                            code: .failed)]
        }
        return []
    }

    private func isAtOrPastDeadline() -> Bool {
        guard let deadline else { return false }
        return now() >= deadline
    }

    private func clear() {
        phase = nil
        generation = 0
        requestNonce = 0
        beforeSnapshot = nil
        eligibleSnapshot = nil
        deadline = nil
    }
}
