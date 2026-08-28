import Foundation

public enum UndoResultCode: UInt8, Sendable {
    case success = 1
    case rejected = 2
    case failed = 3
}

public enum InputInvalidationReason: UInt8, Sendable {
    case newVoice = 1
    case send = 2
    case sleep = 3
    case reconnect = 4
    case timeout = 5
    case hostStateChanged = 6
}

public enum UndoControlCodecError: Error, Equatable {
    case unsupportedPacketType(WirelessAudioPacketType)
    case invalidPayloadLength(expected: Int, actual: Int)
    case unknownResultCode(UInt8)
    case unknownInvalidationReason(UInt8)
}

public enum UndoControlMessage: Equatable, Sendable {
    case eligible(generation: UInt32)
    case request(generation: UInt32, nonce: UInt32)
    case result(generation: UInt32, nonce: UInt32, code: UndoResultCode)
    case invalidated(generation: UInt32, reason: InputInvalidationReason)

    public var packetType: WirelessAudioPacketType {
        switch self {
        case .eligible: .undoEligible
        case .request: .undoRequest
        case .result: .undoResult
        case .invalidated: .inputInvalidated
        }
    }

    public func encode() throws -> Data {
        switch self {
        case let .eligible(generation):
            return Data(Self.bigEndianBytes(generation))
        case let .request(generation, nonce):
            return Data(Self.bigEndianBytes(generation) + Self.bigEndianBytes(nonce))
        case let .result(generation, nonce, code):
            return Data(Self.bigEndianBytes(generation)
                        + Self.bigEndianBytes(nonce) + [code.rawValue])
        case let .invalidated(generation, reason):
            return Data(Self.bigEndianBytes(generation) + [reason.rawValue])
        }
    }

    public static func decode(type: WirelessAudioPacketType,
                              payload: Data) throws -> UndoControlMessage {
        let bytes = [UInt8](payload)
        switch type {
        case .undoEligible:
            try requireLength(bytes, 4)
            return .eligible(generation: readUInt32(bytes, at: 0))
        case .undoRequest:
            try requireLength(bytes, 8)
            return .request(generation: readUInt32(bytes, at: 0),
                            nonce: readUInt32(bytes, at: 4))
        case .undoResult:
            try requireLength(bytes, 9)
            guard let code = UndoResultCode(rawValue: bytes[8]) else {
                throw UndoControlCodecError.unknownResultCode(bytes[8])
            }
            return .result(generation: readUInt32(bytes, at: 0),
                           nonce: readUInt32(bytes, at: 4), code: code)
        case .inputInvalidated:
            try requireLength(bytes, 5)
            guard let reason = InputInvalidationReason(rawValue: bytes[4]) else {
                throw UndoControlCodecError.unknownInvalidationReason(bytes[4])
            }
            return .invalidated(generation: readUInt32(bytes, at: 0),
                                reason: reason)
        default:
            throw UndoControlCodecError.unsupportedPacketType(type)
        }
    }

    private static func requireLength(_ bytes: [UInt8], _ expected: Int) throws {
        guard bytes.count == expected else {
            throw UndoControlCodecError.invalidPayloadLength(
                expected: expected,
                actual: bytes.count
            )
        }
    }

    private static func readUInt32(_ bytes: [UInt8], at offset: Int) -> UInt32 {
        var value: UInt32 = 0
        for byte in bytes[offset..<(offset + 4)] {
            value = (value << 8) | UInt32(byte)
        }
        return value
    }

    private static func bigEndianBytes(_ value: UInt32) -> [UInt8] {
        [UInt8(truncatingIfNeeded: value >> 24),
         UInt8(truncatingIfNeeded: value >> 16),
         UInt8(truncatingIfNeeded: value >> 8),
         UInt8(truncatingIfNeeded: value)]
    }
}
