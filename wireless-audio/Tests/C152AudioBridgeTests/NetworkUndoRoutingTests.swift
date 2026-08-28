import C152AudioCore
import Foundation
import Testing
@testable import C152AudioBridge

@Suite struct NetworkUndoRoutingTests {
    private func header(type: WirelessAudioPacketType,
                        sessionID: UInt64 = 77,
                        sequence: UInt32 = 1,
                        payload: Data) -> WirelessAudioHeader {
        WirelessAudioHeader(packetType: type,
                            sessionID: sessionID,
                            sequence: sequence,
                            payloadLength: UInt16(payload.count))
    }

    @Test func acceptsGenerationStartAndLegacyStartDisablesUndo() {
        var router = AuthenticatedPacketRouter()

        let modernPayload = Data([0, 0, 0, 41])
        let modern = router.route(
            header: header(type: .start, payload: modernPayload),
            payload: modernPayload,
            arrivalMilliseconds: 10
        )
        guard case .start(sessionID: 77, generation: 41) = modern else {
            Issue.record("modern Start did not expose generation")
            return
        }

        let legacy = router.route(
            header: header(type: .start, sessionID: 78, payload: Data()),
            payload: Data(),
            arrivalMilliseconds: 20
        )
        guard case .start(sessionID: 78, generation: 0) = legacy else {
            Issue.record("legacy Start did not disable undo")
            return
        }

        let malformed = Data([1, 2, 3])
        #expect(router.route(
            header: header(type: .start, sessionID: 79, payload: malformed),
            payload: malformed,
            arrivalMilliseconds: 30
        ) == nil)
    }

    @Test func routesOnlyStrictControlsForTheActiveSession() throws {
        var router = AuthenticatedPacketRouter()
        let startPayload = Data([0, 0, 0, 41])
        _ = router.route(header: header(type: .start,
                                        payload: startPayload),
                         payload: startPayload, arrivalMilliseconds: 0)
        let requestPayload = try UndoControlMessage.request(
            generation: 41, nonce: 7
        ).encode()

        let request = router.route(
            header: header(type: .undoRequest, sequence: 2,
                           payload: requestPayload),
            payload: requestPayload,
            arrivalMilliseconds: 1
        )
        guard case .undoRequest(sessionID: 77, generation: 41, nonce: 7) = request else {
            Issue.record("valid UndoRequest was not routed")
            return
        }

        #expect(router.route(
            header: header(type: .undoRequest, sessionID: 99, sequence: 3,
                           payload: requestPayload),
            payload: requestPayload,
            arrivalMilliseconds: 2
        ) == nil)
        let malformedRequest = Data(repeating: 0, count: 7)
        #expect(router.route(
            header: header(type: .undoRequest, sequence: 4,
                           payload: malformedRequest),
            payload: malformedRequest,
            arrivalMilliseconds: 3
        ) == nil)
    }
}
