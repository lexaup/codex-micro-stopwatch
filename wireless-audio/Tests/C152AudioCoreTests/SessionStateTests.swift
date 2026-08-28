import Testing
@testable import C152AudioCore

@Suite struct SessionStateTests {
    @Test func startsOnlyAfterRouteAndBufferAreReadyThenStopsAfterTail() {
        var session = WirelessAudioSession()

        #expect(session.handle(.authenticatedStart(sessionID: 7)) == [
            .selectWirelessInput,
            .startVirtualInput,
        ])
        #expect(session.handle(.bufferPrimed) == [])
        #expect(session.handle(.inputReady(previousDeviceUID: "builtin")) == [
            .triggerAIv2tStart,
            .sendReady,
        ])
        #expect(session.phase == .recording)
        #expect(session.handle(.stopReceived) == [])
        #expect(session.phase == .tailing)
        #expect(session.handle(.tailComplete) == [
            .triggerAIv2tStop,
            .restoreInput(deviceUID: "builtin"),
        ])
        #expect(session.phase == .idle)
    }

    @Test func failureReleasesTriggerAndRestoresExactPriorInputOnce() {
        var session = WirelessAudioSession()
        _ = session.handle(.authenticatedStart(sessionID: 8))
        _ = session.handle(.inputReady(previousDeviceUID: "display-mic"))
        _ = session.handle(.bufferPrimed)

        #expect(session.handle(.failed(.networkLost)) == [
            .triggerAIv2tStop,
            .restoreInput(deviceUID: "display-mic"),
            .showError(.networkLost),
        ])
        #expect(session.handle(.failed(.networkLost)) == [])
        #expect(session.phase == .idle)
    }

    @Test func unavailableBridgeNeverTriggersEitherVoicePath() {
        var session = WirelessAudioSession()
        #expect(session.handle(.failed(.bridgeUnavailable)) == [
            .showError(.bridgeUnavailable),
        ])
        #expect(session.phase == .idle)
    }
}
