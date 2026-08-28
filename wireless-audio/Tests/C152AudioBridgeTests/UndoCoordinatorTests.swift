import C152AudioCore
import Foundation
import Testing
@testable import C152AudioBridge

@Suite struct UndoCoordinatorTests {
    private final class FakeComposer: ComposerAccessing {
        var permission = true
        var current: ComposerSnapshot?
        var snapshotError: Error?
        var postedPIDs: [pid_t] = []

        func permissionStatus(prompt: Bool) -> Bool {
            _ = prompt
            return permission
        }

        func snapshot(targetBundleIdentifier: String) throws -> ComposerSnapshot {
            _ = targetBundleIdentifier
            if let snapshotError { throw snapshotError }
            guard let current else { throw FakeError.noSnapshot }
            return current
        }

        func postUndo(toPID pid: pid_t) throws {
            postedPIDs.append(pid)
        }
    }

    private enum FakeError: Error { case noSnapshot }

    private func snapshot(pid: pid_t = 42, element: UInt = 7,
                          value: UInt8, selection: UInt8 = 1) -> ComposerSnapshot {
        ComposerSnapshot(pid: pid, elementIdentity: element,
                         valueDigest: Data([value]),
                         selectionDigest: Data([selection]))
    }

    @Test func missingPermissionNeverCreatesAnUndoWindow() {
        let composer = FakeComposer()
        composer.permission = false
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )

        #expect(coordinator.beginVoice(generation: 1).isEmpty)
        composer.current = snapshot(value: 2)
        now = now.advanced(by: .seconds(1))
        #expect(coordinator.tailComplete(generation: 1).isEmpty)
        #expect(coordinator.tick().isEmpty)
        #expect(!coordinator.hasPendingWork)
    }

    @Test func changedSameComposerBecomesEligibleThenInvalidatesOnEdit() {
        let composer = FakeComposer()
        composer.current = snapshot(value: 1)
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )

        #expect(coordinator.beginVoice(generation: 9).isEmpty)
        #expect(coordinator.tailComplete(generation: 9).isEmpty)
        composer.current = snapshot(value: 2, selection: 2)
        #expect(coordinator.tick() == [.eligible(generation: 9)])

        composer.current = snapshot(value: 3, selection: 3)
        now = now.advanced(by: .milliseconds(100))
        #expect(coordinator.tick() == [
            .invalidated(generation: 9, reason: .hostStateChanged)
        ])
        #expect(!coordinator.hasPendingWork)
    }

    @Test func recognitionAndEligibilityDeadlinesFailClosed() {
        let composer = FakeComposer()
        composer.current = snapshot(value: 1)
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )

        _ = coordinator.beginVoice(generation: 10)
        _ = coordinator.tailComplete(generation: 10)
        now = now.advanced(by: .seconds(5))
        #expect(coordinator.tick() == [
            .invalidated(generation: 10, reason: .timeout)
        ])

        composer.current = snapshot(value: 4)
        _ = coordinator.beginVoice(generation: 11)
        _ = coordinator.tailComplete(generation: 11)
        composer.current = snapshot(value: 5)
        #expect(coordinator.tick() == [.eligible(generation: 11)])
        now = now.advanced(by: .seconds(60))
        #expect(coordinator.tick() == [
            .invalidated(generation: 11, reason: .timeout)
        ])
    }

    @Test func oneRequestPostsOneUndoAndSuccessRequiresRestoration() {
        let composer = FakeComposer()
        let before = snapshot(value: 1)
        let after = snapshot(value: 2, selection: 2)
        composer.current = before
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )

        _ = coordinator.beginVoice(generation: 12)
        _ = coordinator.tailComplete(generation: 12)
        composer.current = after
        #expect(coordinator.tick() == [.eligible(generation: 12)])
        #expect(coordinator.request(generation: 12, nonce: 99).isEmpty)
        #expect(composer.postedPIDs == [42])
        #expect(coordinator.request(generation: 12, nonce: 100).isEmpty)
        #expect(composer.postedPIDs == [42])

        composer.current = before
        now = now.advanced(by: .milliseconds(100))
        #expect(coordinator.tick() == [
            .result(generation: 12, nonce: 99, code: .success)
        ])
        #expect(!coordinator.hasPendingWork)
    }

    @Test func staleRequestNeverPostsAndVerificationTimesOut() {
        let composer = FakeComposer()
        composer.current = snapshot(value: 1)
        var now = ContinuousClock.now
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { now }
        )

        _ = coordinator.beginVoice(generation: 13)
        _ = coordinator.tailComplete(generation: 13)
        composer.current = snapshot(value: 2)
        _ = coordinator.tick()
        #expect(coordinator.request(generation: 12, nonce: 1).isEmpty)
        #expect(composer.postedPIDs.isEmpty)
        #expect(coordinator.request(generation: 13, nonce: 2).isEmpty)
        #expect(composer.postedPIDs == [42])

        now = now.advanced(by: .milliseconds(750))
        #expect(coordinator.tick() == [
            .result(generation: 13, nonce: 2, code: .failed)
        ])
        #expect(composer.postedPIDs == [42])
    }

    @Test func nextVoiceInvalidatesThePreviousGeneration() {
        let composer = FakeComposer()
        composer.current = snapshot(value: 1)
        let coordinator = UndoCoordinator(
            accessibility: composer,
            targetBundleIdentifier: "com.openai.codex",
            now: { ContinuousClock.now }
        )

        _ = coordinator.beginVoice(generation: 20)
        _ = coordinator.tailComplete(generation: 20)
        composer.current = snapshot(value: 2)
        _ = coordinator.tick()

        #expect(coordinator.beginVoice(generation: 21) == [
            .invalidated(generation: 20, reason: .newVoice)
        ])
    }
}
