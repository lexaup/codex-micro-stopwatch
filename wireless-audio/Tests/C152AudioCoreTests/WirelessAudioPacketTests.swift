import Foundation
import Testing
@testable import C152AudioCore

@Suite struct WirelessAudioPacketTests {
    private let vector = Data([
        0x43, 0x31, 0x35, 0x32, 0x01, 0x02, 0x00, 0x00,
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
        0x11, 0x22, 0x33, 0x44,
        0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
        0x03, 0xC0, 0x00, 0x00,
    ])

    @Test func decodesCrossLanguageHeaderVector() throws {
        let header = try WirelessAudioHeader.decode(vector)

        #expect(header.packetType == .audio)
        #expect(header.flags == 0)
        #expect(header.sessionID == 0x0102030405060708)
        #expect(header.sequence == 0x11223344)
        #expect(header.sampleCounter == 0x1020304050607080)
        #expect(header.payloadLength == 960)
        #expect(header.encoded == vector)
        #expect(header.nonce == Data([
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
            0x07, 0x08, 0x11, 0x22, 0x33, 0x44,
        ]))
    }

    @Test func rejectsMalformedHeadersBeforePayloadProcessing() throws {
        var badMagic = vector
        badMagic[0] = 0
        #expect(throws: (any Error).self) {
            try WirelessAudioHeader.decode(badMagic)
        }

        var unknownType = vector
        unknownType[5] = 0xFF
        #expect(throws: (any Error).self) {
            try WirelessAudioHeader.decode(unknownType)
        }

        var reserved = vector
        reserved[31] = 1
        #expect(throws: (any Error).self) {
            try WirelessAudioHeader.decode(reserved)
        }

        #expect(throws: (any Error).self) {
            try WirelessAudioHeader.decode(Data(vector.dropLast()))
        }
    }
}
