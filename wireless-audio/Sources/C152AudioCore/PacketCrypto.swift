import CryptoKit
import Foundation

public enum PacketCryptoError: Error, Equatable {
    case payloadLengthMismatch
    case truncatedDatagram
    case authenticationFailed
    case replayRejected
}

public struct WirelessAudioPacket: Equatable, Sendable {
    public let header: WirelessAudioHeader
    public let payload: Data
}

public struct ReplayWindow: Sendable {
    private var sessionID: UInt64?
    private var retiredSessions: [UInt64] = []
    private var highestSequence: UInt32 = 0
    private var acceptedBits: UInt64 = 0

    public init() {}

    public mutating func accept(sessionID newSessionID: UInt64,
                                sequence: UInt32) -> Bool {
        if retiredSessions.contains(newSessionID) {
            return false
        }
        if sessionID != newSessionID {
            if let sessionID {
                retiredSessions.append(sessionID)
                if retiredSessions.count > 8 {
                    retiredSessions.removeFirst(retiredSessions.count - 8)
                }
            }
            sessionID = newSessionID
            highestSequence = sequence
            acceptedBits = 1
            return true
        }

        if sequence > highestSequence {
            let distance = sequence - highestSequence
            acceptedBits = distance >= 64 ? 0 : acceptedBits << distance
            acceptedBits |= 1
            highestSequence = sequence
            return true
        }

        let distance = highestSequence - sequence
        guard distance < 64 else { return false }
        let bit = UInt64(1) << UInt64(distance)
        guard acceptedBits & bit == 0 else { return false }
        acceptedBits |= bit
        return true
    }
}

public enum PacketCrypto {
    public static let tagByteCount = 16

    public static func seal(header: WirelessAudioHeader,
                            payload: Data,
                            key: SymmetricKey) throws -> Data {
        guard payload.count == Int(header.payloadLength) else {
            throw PacketCryptoError.payloadLengthMismatch
        }
        let nonce = try AES.GCM.Nonce(data: header.nonce)
        let box = try AES.GCM.seal(
            payload,
            using: key,
            nonce: nonce,
            authenticating: header.encoded
        )
        return header.encoded + box.ciphertext + box.tag
    }

    public static func open(datagram: Data,
                            key: SymmetricKey,
                            replayWindow: inout ReplayWindow) throws
        -> WirelessAudioPacket {
        let minimumBytes = WirelessAudioHeader.byteCount + tagByteCount
        guard datagram.count >= minimumBytes else {
            throw PacketCryptoError.truncatedDatagram
        }

        let headerData = Data(datagram.prefix(WirelessAudioHeader.byteCount))
        let header = try WirelessAudioHeader.decode(headerData)
        let encrypted = datagram.dropFirst(WirelessAudioHeader.byteCount)
        guard encrypted.count >= tagByteCount else {
            throw PacketCryptoError.truncatedDatagram
        }
        let ciphertext = Data(encrypted.dropLast(tagByteCount))
        let tag = Data(encrypted.suffix(tagByteCount))

        let plaintext: Data
        do {
            let box = try AES.GCM.SealedBox(
                nonce: AES.GCM.Nonce(data: header.nonce),
                ciphertext: ciphertext,
                tag: tag
            )
            plaintext = try AES.GCM.open(
                box,
                using: key,
                authenticating: header.encoded
            )
        } catch {
            throw PacketCryptoError.authenticationFailed
        }

        guard plaintext.count == Int(header.payloadLength) else {
            throw PacketCryptoError.payloadLengthMismatch
        }
        guard replayWindow.accept(sessionID: header.sessionID,
                                  sequence: header.sequence) else {
            throw PacketCryptoError.replayRejected
        }
        return WirelessAudioPacket(header: header, payload: plaintext)
    }
}
