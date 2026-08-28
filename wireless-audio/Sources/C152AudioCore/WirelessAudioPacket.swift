import Foundation

public enum WirelessAudioPacketType: UInt8, Sendable {
    case start = 1
    case audio = 2
    case stop = 3
    case ready = 4
    case keepalive = 5
    case error = 6
    case undoEligible = 7
    case undoRequest = 8
    case undoResult = 9
    case inputInvalidated = 10
}

public enum WirelessAudioPacketError: Error, Equatable {
    case invalidHeaderLength
    case invalidMagic
    case unsupportedVersion(UInt8)
    case unknownPacketType(UInt8)
    case reservedBitsSet
}

public struct WirelessAudioHeader: Equatable, Sendable {
    public static let byteCount = 32
    public static let protocolVersion: UInt8 = 1

    public let packetType: WirelessAudioPacketType
    public let flags: UInt16
    public let sessionID: UInt64
    public let sequence: UInt32
    public let sampleCounter: UInt64
    public let payloadLength: UInt16
    public let encoded: Data

    public var nonce: Data {
        Data(Self.bigEndianBytes(sessionID) + Self.bigEndianBytes(sequence))
    }

    public init(packetType: WirelessAudioPacketType,
                flags: UInt16 = 0,
                sessionID: UInt64,
                sequence: UInt32,
                sampleCounter: UInt64 = 0,
                payloadLength: UInt16) {
        var bytes: [UInt8] = [0x43, 0x31, 0x35, 0x32,
                              Self.protocolVersion, packetType.rawValue]
        bytes += Self.bigEndianBytes(flags)
        bytes += Self.bigEndianBytes(sessionID)
        bytes += Self.bigEndianBytes(sequence)
        bytes += Self.bigEndianBytes(sampleCounter)
        bytes += Self.bigEndianBytes(payloadLength)
        bytes += [0, 0]
        self.packetType = packetType
        self.flags = flags
        self.sessionID = sessionID
        self.sequence = sequence
        self.sampleCounter = sampleCounter
        self.payloadLength = payloadLength
        self.encoded = Data(bytes)
    }

    private init(packetType: WirelessAudioPacketType,
                 flags: UInt16,
                 sessionID: UInt64,
                 sequence: UInt32,
                 sampleCounter: UInt64,
                 payloadLength: UInt16,
                 encoded: Data) {
        self.packetType = packetType
        self.flags = flags
        self.sessionID = sessionID
        self.sequence = sequence
        self.sampleCounter = sampleCounter
        self.payloadLength = payloadLength
        self.encoded = encoded
    }

    public static func decode(_ data: Data) throws -> WirelessAudioHeader {
        guard data.count == byteCount else {
            throw WirelessAudioPacketError.invalidHeaderLength
        }
        let bytes = [UInt8](data)
        guard Array(bytes[0..<4]) == [0x43, 0x31, 0x35, 0x32] else {
            throw WirelessAudioPacketError.invalidMagic
        }
        guard bytes[4] == protocolVersion else {
            throw WirelessAudioPacketError.unsupportedVersion(bytes[4])
        }
        guard let packetType = WirelessAudioPacketType(rawValue: bytes[5]) else {
            throw WirelessAudioPacketError.unknownPacketType(bytes[5])
        }
        guard bytes[30] == 0, bytes[31] == 0 else {
            throw WirelessAudioPacketError.reservedBitsSet
        }

        return WirelessAudioHeader(
            packetType: packetType,
            flags: readUInt16(bytes, at: 6),
            sessionID: readUInt64(bytes, at: 8),
            sequence: readUInt32(bytes, at: 16),
            sampleCounter: readUInt64(bytes, at: 20),
            payloadLength: readUInt16(bytes, at: 28),
            encoded: data
        )
    }

    private static func readUInt16(_ bytes: [UInt8], at offset: Int) -> UInt16 {
        (UInt16(bytes[offset]) << 8) | UInt16(bytes[offset + 1])
    }

    private static func readUInt32(_ bytes: [UInt8], at offset: Int) -> UInt32 {
        var value: UInt32 = 0
        for byte in bytes[offset..<(offset + 4)] {
            value = (value << 8) | UInt32(byte)
        }
        return value
    }

    private static func readUInt64(_ bytes: [UInt8], at offset: Int) -> UInt64 {
        var value: UInt64 = 0
        for byte in bytes[offset..<(offset + 8)] {
            value = (value << 8) | UInt64(byte)
        }
        return value
    }

    private static func bigEndianBytes<T: FixedWidthInteger>(_ value: T) -> [UInt8] {
        let width = MemoryLayout<T>.size
        return (0..<width).map { index in
            UInt8(truncatingIfNeeded: value >> T((width - index - 1) * 8))
        }
    }
}
