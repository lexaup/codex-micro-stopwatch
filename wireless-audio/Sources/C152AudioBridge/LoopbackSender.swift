import C152AudioCore
import CryptoKit
import Darwin
import Foundation

enum LoopbackPacket {
    static let reset: UInt8 = 1
    static let audio: UInt8 = 2
    static let acknowledgement: UInt8 = 3
    static let stop: UInt8 = 4
    static let probe: UInt8 = 5
    static let headerBytes = 24
    static let tagBytes = 32

    static func seal(type: UInt8,
                     sessionID: UInt64,
                     sequence: UInt32,
                     samples: [Int16],
                     key: SymmetricKey) -> Data {
        precondition(type == reset || type == audio || type == acknowledgement ||
                     type == stop || type == probe)
        precondition(samples.count <= JitterBuffer.samplesPerBlock)
        precondition(type == audio || samples.isEmpty)
        var packet = Data([0x43, 0x31, 0x4c, 0x42, 1, type, 0, 0])
        packet.append(contentsOf: bigEndianBytes(sessionID))
        packet.append(contentsOf: bigEndianBytes(sequence))
        packet.append(contentsOf: bigEndianBytes(UInt16(samples.count)))
        packet.append(contentsOf: [0, 0])
        for sample in samples {
            let littleEndian = sample.littleEndian
            withUnsafeBytes(of: littleEndian) { packet.append(contentsOf: $0) }
        }
        let tag = HMAC<SHA256>.authenticationCode(for: packet, using: key)
        packet.append(contentsOf: tag)
        return packet
    }

    static func isValidAcknowledgement(_ packet: Data,
                                       sessionID: UInt64,
                                       key: SymmetricKey) -> Bool {
        let expected = seal(type: acknowledgement, sessionID: sessionID,
                            sequence: 0, samples: [], key: key)
        guard packet.count == expected.count else { return false }
        return zip(packet, expected).reduce(UInt8(0)) { mismatch, pair in
            mismatch | (pair.0 ^ pair.1)
        } == 0
    }

    private static func bigEndianBytes<T: FixedWidthInteger>(_ value: T) -> [UInt8] {
        let width = MemoryLayout<T>.size
        return (0..<width).map { index in
            UInt8(truncatingIfNeeded: value >> T((width - index - 1) * 8))
        }
    }
}

final class LoopbackSender {
    static let directPort: UInt16 = 49153
    private let socketFD: Int32
    private var address: sockaddr_in
    private let key: SymmetricKey
    private let acknowledgementTimeoutMilliseconds: Int?
    private var nextSequence: UInt32 = 1

    init(keyData: Data, port: UInt16 = 49152,
         acknowledgementTimeoutMilliseconds: Int? = nil) throws {
        guard keyData.count == 32 else { throw BridgeRuntimeError.invalidConfiguration }
        if let acknowledgementTimeoutMilliseconds,
           acknowledgementTimeoutMilliseconds <= 0 {
            throw BridgeRuntimeError.invalidConfiguration
        }
        let descriptor = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard descriptor >= 0 else { throw BridgeRuntimeError.loopbackUnavailable }
        socketFD = descriptor
        key = SymmetricKey(data: keyData)
        self.acknowledgementTimeoutMilliseconds = acknowledgementTimeoutMilliseconds
        address = sockaddr_in()
        address.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        address.sin_family = sa_family_t(AF_INET)
        address.sin_port = port.bigEndian
        address.sin_addr = in_addr(s_addr: inet_addr("127.0.0.1"))
    }

    deinit { Darwin.close(socketFD) }

    func reset(sessionID: UInt64) throws {
        nextSequence = 1
        try send(LoopbackPacket.seal(type: LoopbackPacket.reset,
                                     sessionID: sessionID,
                                     sequence: 0,
                                     samples: [],
                                     key: key))
        if let timeout = acknowledgementTimeoutMilliseconds {
            try receiveAcknowledgement(sessionID: sessionID,
                                       timeoutMilliseconds: timeout)
        }
    }

    func probe(sessionID: UInt64) throws {
        try send(LoopbackPacket.seal(type: LoopbackPacket.probe,
                                     sessionID: sessionID,
                                     sequence: 0,
                                     samples: [],
                                     key: key))
        if let timeout = acknowledgementTimeoutMilliseconds {
            try receiveAcknowledgement(sessionID: sessionID,
                                       timeoutMilliseconds: timeout)
        }
    }

    func send(block: JitterAudioBlock, sessionID: UInt64) throws {
        let packet = LoopbackPacket.seal(type: LoopbackPacket.audio,
                                         sessionID: sessionID,
                                         sequence: nextSequence,
                                         samples: block.samples,
                                         key: key)
        try send(packet)
        nextSequence &+= 1
    }

    func stop(sessionID: UInt64) throws {
        try send(LoopbackPacket.seal(type: LoopbackPacket.stop,
                                     sessionID: sessionID,
                                     sequence: nextSequence,
                                     samples: [],
                                     key: key))
        nextSequence &+= 1
    }

    private func send(_ packet: Data) throws {
        let sent = packet.withUnsafeBytes { bytes -> Int in
            withUnsafePointer(to: &address) { pointer in
                pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { socketAddress in
                    Darwin.sendto(socketFD, bytes.baseAddress, bytes.count, 0,
                                  socketAddress, socklen_t(MemoryLayout<sockaddr_in>.size))
                }
            }
        }
        guard sent == packet.count else { throw BridgeRuntimeError.loopbackUnavailable }
    }

    private func receiveAcknowledgement(sessionID: UInt64,
                                        timeoutMilliseconds: Int) throws {
        let deadline = DispatchTime.now().uptimeNanoseconds +
            UInt64(timeoutMilliseconds) * 1_000_000
        while true {
            let now = DispatchTime.now().uptimeNanoseconds
            guard now < deadline else { throw BridgeRuntimeError.loopbackUnavailable }
            let remainingMicroseconds = max(UInt64(1), (deadline - now) / 1_000)
            var timeout = timeval(
                tv_sec: Int(remainingMicroseconds / 1_000_000),
                tv_usec: Int32(remainingMicroseconds % 1_000_000))
            guard setsockopt(socketFD, SOL_SOCKET, SO_RCVTIMEO,
                             &timeout, socklen_t(MemoryLayout<timeval>.size)) == 0 else {
                throw BridgeRuntimeError.loopbackUnavailable
            }
            var bytes = [UInt8](repeating: 0,
                                count: LoopbackPacket.headerBytes + LoopbackPacket.tagBytes)
            let received = Darwin.recv(socketFD, &bytes, bytes.count, 0)
            if received < 0 && errno == EINTR { continue }
            guard received > 0 else { throw BridgeRuntimeError.loopbackUnavailable }
            let packet = Data(bytes.prefix(received))
            if LoopbackPacket.isValidAcknowledgement(packet,
                                                      sessionID: sessionID,
                                                      key: key) {
                return
            }
        }
    }
}
