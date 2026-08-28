import CryptoKit
import Foundation
import Testing
@testable import C152AudioCore

@Suite struct PacketCryptoTests {
    private let headerData = Data([
        0x43, 0x31, 0x35, 0x32, 0x01, 0x02, 0x00, 0x00,
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
        0x11, 0x22, 0x33, 0x44,
        0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
        0x00, 0x20, 0x00, 0x00,
    ])
    private let keyData = Data((0..<32).map(UInt8.init))
    private let plaintext = Data((0..<32).map(UInt8.init))
    private let expectedCiphertext = Data(hex:
        "f9db5466d8a0902f415fc2215b0a00598ecd3445246d9ac9528342bd216002a9")
    private let expectedTag = Data(hex: "3afa8e6199656d01f13e544a74c76922")

    @Test func sealsKnownAnswerVector() throws {
        let header = try WirelessAudioHeader.decode(headerData)
        let sealed = try PacketCrypto.seal(
            header: header,
            payload: plaintext,
            key: SymmetricKey(data: keyData)
        )

        #expect(sealed == headerData + expectedCiphertext + expectedTag)
    }

    @Test func authenticatesBeforeReturningPlaintext() throws {
        let datagram = headerData + expectedCiphertext + expectedTag
        var replay = ReplayWindow()
        let packet = try PacketCrypto.open(
            datagram: datagram,
            key: SymmetricKey(data: keyData),
            replayWindow: &replay
        )
        #expect(packet.payload == plaintext)

        var tampered = datagram
        tampered[WirelessAudioHeader.byteCount] ^= 1
        var independentReplay = ReplayWindow()
        #expect(throws: PacketCryptoError.authenticationFailed) {
            try PacketCrypto.open(
                datagram: tampered,
                key: SymmetricKey(data: keyData),
                replayWindow: &independentReplay
            )
        }
    }

    @Test func rejectsReplayAndTooOldSequences() throws {
        var replay = ReplayWindow()
        let first = replay.accept(sessionID: 9, sequence: 100)
        let outOfOrder = replay.accept(sessionID: 9, sequence: 99)
        let duplicate = replay.accept(sessionID: 9, sequence: 100)
        let advanced = replay.accept(sessionID: 9, sequence: 165)
        let tooOld = replay.accept(sessionID: 9, sequence: 100)
        let newSession = replay.accept(sessionID: 10, sequence: 1)
        let retiredSession = replay.accept(sessionID: 9, sequence: 166)

        #expect(first)
        #expect(outOfOrder)
        #expect(!duplicate)
        #expect(advanced)
        #expect(!tooOld)
        #expect(newSession)
        #expect(!retiredSession)
    }
}

private extension Data {
    init(hex: String) {
        precondition(hex.count.isMultiple(of: 2))
        self.init(stride(from: 0, to: hex.count, by: 2).map { offset in
            let start = hex.index(hex.startIndex, offsetBy: offset)
            let end = hex.index(start, offsetBy: 2)
            return UInt8(hex[start..<end], radix: 16)!
        })
    }
}
