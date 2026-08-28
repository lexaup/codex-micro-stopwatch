import C152AudioCore
import CryptoKit
import Foundation
import Testing
@testable import C152AudioBridge

private final class FakeEffects: BridgeEffects {
    enum Call: Equatable {
        case selectInput
        case startVirtualInput(UInt64)
        case triggerStart
        case ready(UInt64)
        case audio(UInt32)
        case triggerStop
        case restore(String)
        case error(WirelessAudioSessionFailure)
    }

    var calls: [Call] = []
    var selectedPreviousUID = "builtin-input"
    var selectError: Error?

    func selectWirelessInput() throws -> String {
        calls.append(.selectInput)
        if let selectError { throw selectError }
        return selectedPreviousUID
    }

    func startVirtualInput(sessionID: UInt64) throws {
        calls.append(.startVirtualInput(sessionID))
    }

    func triggerAIv2tStart() throws { calls.append(.triggerStart) }
    func sendReady(sessionID: UInt64) { calls.append(.ready(sessionID)) }
    func sendAudio(_ block: JitterAudioBlock, sessionID: UInt64) throws {
        _ = sessionID
        calls.append(.audio(block.sequence))
    }
    func triggerAIv2tStop() { calls.append(.triggerStop) }
    func restoreInput(deviceUID: String) { calls.append(.restore(deviceUID)) }
    func showError(_ failure: WirelessAudioSessionFailure) { calls.append(.error(failure)) }
}

@Suite struct BridgeIntegrationTests {
    private let pcm = Array(repeating: Int16(7), count: 480)

    @Test func startsOnlyAfterTwoAuthenticatedAudioBlocks() {
        let effects = FakeEffects()
        let bridge = BridgeController(effects: effects)
        bridge.handle(.startAuthenticated(sessionID: 9))
        bridge.handle(.audio(sequence: 1, samples: pcm, arrivalMilliseconds: 10))
        #expect(effects.calls == [.selectInput, .startVirtualInput(9)])
        bridge.handle(.audio(sequence: 2, samples: pcm, arrivalMilliseconds: 20))
        #expect(effects.calls == [
            .selectInput, .startVirtualInput(9), .triggerStart, .ready(9),
        ])
        bridge.handle(.tick(nowMilliseconds: 30))
        #expect(effects.calls.last == .audio(1))
    }

    @Test func stopTailRestoresTheExactPriorInput() {
        let effects = FakeEffects()
        effects.selectedPreviousUID = "display-input"
        let bridge = BridgeController(effects: effects)
        bridge.handle(.startAuthenticated(sessionID: 10))
        bridge.handle(.audio(sequence: 4, samples: pcm, arrivalMilliseconds: 0))
        bridge.handle(.audio(sequence: 5, samples: pcm, arrivalMilliseconds: 10))
        bridge.handle(.stopAuthenticated(sessionID: 10))
        bridge.handle(.tailComplete(sessionID: 10))
        #expect(effects.calls.suffix(2) == [.triggerStop, .restore("display-input")])
    }

    @Test func packetDrivenDirectModePreservesEveryAudioBlock() {
        let effects = FakeEffects()
        let bridge = BridgeController(effects: effects, forwardingMode: .packetDriven)
        bridge.handle(.startAuthenticated(sessionID: 13))
        bridge.handle(.audio(sequence: 1, samples: pcm, arrivalMilliseconds: 10))
        bridge.handle(.audio(sequence: 2, samples: pcm, arrivalMilliseconds: 20))
        bridge.handle(.audio(sequence: 3, samples: pcm, arrivalMilliseconds: 30))
        bridge.handle(.stopAuthenticated(sessionID: 13))
        #expect(effects.calls.filter {
            if case .audio = $0 { return true }
            return false
        } == [.audio(1), .audio(2), .audio(3)])
        bridge.handle(.tailComplete(sessionID: 13))
        #expect(effects.calls.last == .triggerStop)
    }

    @Test func staleStopCannotReleaseANewerSession() {
        let effects = FakeEffects()
        let bridge = BridgeController(effects: effects)
        bridge.handle(.startAuthenticated(sessionID: 11))
        bridge.handle(.stopAuthenticated(sessionID: 10))
        #expect(!effects.calls.contains(.triggerStop))
    }

    @Test func newAuthenticatedStartReplacesAnAbandonedSession() {
        let effects = FakeEffects()
        let bridge = BridgeController(effects: effects)
        bridge.handle(.startAuthenticated(sessionID: 20))
        bridge.handle(.audio(sequence: 1, samples: pcm, arrivalMilliseconds: 10))
        bridge.handle(.audio(sequence: 2, samples: pcm, arrivalMilliseconds: 20))

        bridge.handle(.startAuthenticated(sessionID: 21))

        #expect(effects.calls.suffix(5) == [
            .triggerStop,
            .restore("builtin-input"),
            .error(.networkLost),
            .selectInput,
            .startVirtualInput(21),
        ])
    }

    @Test func missingDriverFailsWithoutTriggeringAIv2t() {
        struct MissingDriver: Error {}
        let effects = FakeEffects()
        effects.selectError = MissingDriver()
        let bridge = BridgeController(effects: effects)
        bridge.handle(.startAuthenticated(sessionID: 12))
        #expect(effects.calls == [.selectInput, .error(.virtualInputUnavailable)])
        #expect(!effects.calls.contains(.triggerStart))
    }

    @Test func loopbackPacketMatchesIndependentHMACVector() {
        let keyData = Data((0..<32).map(UInt8.init))
        let packet = LoopbackPacket.seal(
            type: LoopbackPacket.audio,
            sessionID: 0x0102030405060708,
            sequence: 1,
            samples: [-32768, 0, 32767],
            key: SymmetricKey(data: keyData)
        )
        #expect(packet.map { String(format: "%02x", $0) }.joined() ==
            "43314c42010200000102030405060708000000010003000000800000ff7f" +
            "c0096d11410fe01f7ea8bf0ab52db6f8bf3a4d075cd463da6364bfeff70e4f07")
    }

    @Test func directionalNetworkKeysCannotReuseGCMNonces() {
        let base = Data(repeating: 0x5a, count: 32)
        let message = Data("same nonce input".utf8)
        let receiveTag = HMAC<SHA256>.authenticationCode(
            for: message, using: NetworkKeySchedule.deviceToMac(base))
        let sendTag = HMAC<SHA256>.authenticationCode(
            for: message, using: NetworkKeySchedule.macToDevice(base))
        #expect(Data(receiveTag) != Data(sendTag))
    }
}
