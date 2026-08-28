import Foundation
import Testing
@testable import C152AudioCore

@Suite struct UndoControlMessageTests {
    @Test func knownUndoRequestVectorRoundTrips() throws {
        let message = UndoControlMessage.request(
            generation: 0x01020304,
            nonce: 0xA1A2A3A4
        )

        let encoded = try message.encode()

        #expect(encoded == Data([1, 2, 3, 4, 0xA1, 0xA2, 0xA3, 0xA4]))
        #expect(try UndoControlMessage.decode(type: .undoRequest,
                                              payload: encoded) == message)
    }

    @Test func encodesEveryPayloadShape() throws {
        #expect(try UndoControlMessage.eligible(generation: 0x01020304).encode()
            == Data([1, 2, 3, 4]))
        #expect(try UndoControlMessage.result(
            generation: 0x01020304,
            nonce: 0xA1A2A3A4,
            code: .success
        ).encode() == Data([1, 2, 3, 4, 0xA1, 0xA2, 0xA3, 0xA4, 1]))
        #expect(try UndoControlMessage.invalidated(
            generation: 0x01020304,
            reason: .send
        ).encode() == Data([1, 2, 3, 4, 2]))
    }

    @Test func rejectsWrongLengthUnknownCodeAndNonControlType() {
        #expect(throws: UndoControlCodecError.self) {
            try UndoControlMessage.decode(type: .undoResult,
                                          payload: Data(repeating: 0, count: 8))
        }
        #expect(throws: UndoControlCodecError.self) {
            try UndoControlMessage.decode(
                type: .undoResult,
                payload: Data([0, 0, 0, 1, 0, 0, 0, 2, 0xFF])
            )
        }
        #expect(throws: UndoControlCodecError.self) {
            try UndoControlMessage.decode(type: .audio, payload: Data())
        }
    }

    @Test func headerRecognizesUndoPacketTypes() throws {
        for type in [WirelessAudioPacketType.undoEligible, .undoRequest,
                     .undoResult, .inputInvalidated] {
            let header = WirelessAudioHeader(packetType: type,
                                             sessionID: 1,
                                             sequence: 2,
                                             payloadLength: 0)
            #expect(try WirelessAudioHeader.decode(header.encoded).packetType == type)
        }
    }
}
