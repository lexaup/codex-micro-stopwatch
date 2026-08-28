import C152AudioCore
import Foundation
import Testing
@testable import C152AudioBridge

@Suite struct BridgeUndoRuntimeTests {
    private final class FakeComposer: ComposerAccessing {
        var current: ComposerSnapshot
        var undoCount = 0

        init(current: ComposerSnapshot) { self.current = current }
        func permissionStatus(prompt: Bool) -> Bool { true }
        func snapshot(targetBundleIdentifier: String) throws -> ComposerSnapshot {
            current
        }
        func postUndo(toPID pid: pid_t) throws { undoCount += 1 }
    }

    private func snapshot(value: UInt8) -> ComposerSnapshot {
        ComposerSnapshot(pid: 44, elementIdentity: 8,
                         valueDigest: Data([value]),
                         selectionDigest: Data([value]))
    }

    @Test func authenticatedLifecycleSendsEligibleAndVerifiedResult() {
        let composer = FakeComposer(current: snapshot(value: 1))
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )
        var sent: [(UInt64, UndoControlMessage)] = []
        let runtime = BridgeUndoRuntime(coordinator: coordinator) {
            sent.append(($0, $1))
        }

        runtime.start(sessionID: 70, generation: 41)
        runtime.tailComplete(sessionID: 70)
        composer.current = snapshot(value: 2)
        runtime.tick()
        #expect(sent.count == 1)
        #expect(sent[0].0 == 70)
        #expect(sent[0].1 == .eligible(generation: 41))

        runtime.request(sessionID: 70, generation: 41, nonce: 7)
        #expect(composer.undoCount == 1)
        runtime.request(sessionID: 70, generation: 41, nonce: 8)
        #expect(composer.undoCount == 1)

        composer.current = snapshot(value: 1)
        now = now.advanced(by: .milliseconds(100))
        runtime.tick()
        #expect(sent.last?.1 == .result(generation: 41, nonce: 7,
                                        code: .success))
    }

    @Test func legacyStartAndTransportResetCannotUndo() {
        let composer = FakeComposer(current: snapshot(value: 1))
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { ContinuousClock.now }
        )
        var sent: [UndoControlMessage] = []
        let runtime = BridgeUndoRuntime(coordinator: coordinator) {
            sent.append($1)
        }

        runtime.start(sessionID: 80, generation: 0)
        runtime.tailComplete(sessionID: 80)
        composer.current = snapshot(value: 2)
        runtime.tick()
        runtime.request(sessionID: 80, generation: 0, nonce: 9)
        #expect(sent.isEmpty)
        #expect(composer.undoCount == 0)

        runtime.start(sessionID: 81, generation: 42)
        runtime.tailComplete(sessionID: 81)
        composer.current = snapshot(value: 3)
        runtime.tick()
        runtime.transportReset()
        runtime.request(sessionID: 81, generation: 42, nonce: 10)
        #expect(composer.undoCount == 0)
    }
}
