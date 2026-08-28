import CryptoKit
import Darwin
import Foundation
import Testing
@testable import C152AudioBridge

private func configurationData(audioMode: String? = nil) -> Data {
    var value: [String: Any] = [
        "listenPort": 49520,
        "networkKeyBase64": Data(repeating: 1, count: 32).base64EncodedString(),
        "loopbackKeyBase64": Data(repeating: 2, count: 32).base64EncodedString(),
        "recoveryMarkerPath": "/tmp/ignored-in-unit-test",
    ]
    if let audioMode { value["audioMode"] = audioMode }
    return try! JSONSerialization.data(withJSONObject: value, options: [.sortedKeys])
}

private final class AcknowledgementServer: @unchecked Sendable {
    let descriptor: Int32
    let port: UInt16
    private let key: SymmetricKey

    init(keyData: Data) throws {
        key = SymmetricKey(data: keyData)
        let socketFD = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard socketFD >= 0 else { throw BridgeRuntimeError.loopbackUnavailable }
        descriptor = socketFD
        var address = sockaddr_in()
        address.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        address.sin_family = sa_family_t(AF_INET)
        address.sin_port = 0
        address.sin_addr = in_addr(s_addr: inet_addr("127.0.0.1"))
        let bound = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.bind(socketFD, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        guard bound == 0 else { throw BridgeRuntimeError.loopbackUnavailable }
        var actual = sockaddr_in()
        var length = socklen_t(MemoryLayout<sockaddr_in>.size)
        let read = withUnsafeMutablePointer(to: &actual) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.getsockname(socketFD, $0, &length)
            }
        }
        guard read == 0 else { throw BridgeRuntimeError.loopbackUnavailable }
        port = UInt16(bigEndian: actual.sin_port)
    }

    deinit { Darwin.close(descriptor) }

    func acknowledgeOneReset(sessionID: UInt64) {
        var bytes = [UInt8](repeating: 0, count: 1024)
        var peer = sockaddr_storage()
        var peerLength = socklen_t(MemoryLayout<sockaddr_storage>.size)
        let received = withUnsafeMutablePointer(to: &peer) { peerPointer in
            peerPointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { socketAddress in
                Darwin.recvfrom(descriptor, &bytes, bytes.count, 0, socketAddress, &peerLength)
            }
        }
        guard received > 0 else { return }
        let ack = LoopbackPacket.seal(type: LoopbackPacket.acknowledgement,
                                      sessionID: sessionID, sequence: 0,
                                      samples: [], key: key)
        ack.withUnsafeBytes { packet in
            withUnsafePointer(to: &peer) { peerPointer in
                peerPointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { socketAddress in
                    _ = Darwin.sendto(descriptor, packet.baseAddress, packet.count, 0,
                                      socketAddress, peerLength)
                }
            }
        }
    }

    func acknowledgeOneReset(staleSessionID: UInt64, then sessionID: UInt64) {
        var bytes = [UInt8](repeating: 0, count: 1024)
        var peer = sockaddr_storage()
        var peerLength = socklen_t(MemoryLayout<sockaddr_storage>.size)
        let received = withUnsafeMutablePointer(to: &peer) { peerPointer in
            peerPointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { socketAddress in
                Darwin.recvfrom(descriptor, &bytes, bytes.count, 0,
                                socketAddress, &peerLength)
            }
        }
        guard received > 0 else { return }
        for acknowledgedSessionID in [staleSessionID, sessionID] {
            let ack = LoopbackPacket.seal(type: LoopbackPacket.acknowledgement,
                                          sessionID: acknowledgedSessionID,
                                          sequence: 0, samples: [], key: key)
            ack.withUnsafeBytes { packet in
                withUnsafePointer(to: &peer) { peerPointer in
                    peerPointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        _ = Darwin.sendto(descriptor, packet.baseAddress,
                                          packet.count, 0, $0, peerLength)
                    }
                }
            }
        }
    }
}

@Suite struct DirectAudioModeTests {
    @Test func absentModePreservesVirtualInputRollback() throws {
        let configuration = try JSONDecoder().decode(BridgeConfiguration.self,
                                                     from: configurationData())
        #expect(configuration.audioMode == .virtualInput)
        #expect(AudioRoutingPolicy(mode: configuration.audioMode).requiresInputSwitch)
    }

    @Test func directModeSkipsCoreAudioInputChanges() throws {
        let configuration = try JSONDecoder().decode(
            BridgeConfiguration.self,
            from: configurationData(audioMode: "aiv2t-direct"))
        let policy = AudioRoutingPolicy(mode: configuration.audioMode)
        #expect(configuration.audioMode == .aiv2tDirect)
        #expect(!policy.requiresInputSwitch)
        #expect(!policy.requiresInputRestore)
    }

    @Test func resetRequiresAuthenticatedAcknowledgement() async throws {
        let keyData = Data(repeating: 0x42, count: 32)
        let server = try AcknowledgementServer(keyData: keyData)
        let sender = try LoopbackSender(keyData: keyData, port: server.port,
                                        acknowledgementTimeoutMilliseconds: 250)
        async let reply: Void = withCheckedContinuation { continuation in
            DispatchQueue.global().async {
                server.acknowledgeOneReset(sessionID: 77)
                continuation.resume()
            }
        }
        try sender.reset(sessionID: 77)
        await reply
    }

    @Test func resetRejectsMissingAcknowledgement() throws {
        let keyData = Data(repeating: 0x24, count: 32)
        let receiver = try AcknowledgementServer(keyData: keyData)
        let sender = try LoopbackSender(keyData: keyData, port: receiver.port,
                                        acknowledgementTimeoutMilliseconds: 20)
        #expect(throws: BridgeRuntimeError.loopbackUnavailable) {
            try sender.reset(sessionID: 88)
        }
    }

    @Test func resetIgnoresAStaleAcknowledgementBeforeTheCurrentOne() async throws {
        let keyData = Data(repeating: 0x52, count: 32)
        let server = try AcknowledgementServer(keyData: keyData)
        let sender = try LoopbackSender(keyData: keyData, port: server.port,
                                        acknowledgementTimeoutMilliseconds: 250)
        async let reply: Void = withCheckedContinuation { continuation in
            DispatchQueue.global().async {
                server.acknowledgeOneReset(staleSessionID: 90, then: 91)
                continuation.resume()
            }
        }
        try sender.reset(sessionID: 91)
        await reply
    }

    @Test func acknowledgementIsBoundToSessionAndKey() {
        let key = SymmetricKey(data: Data(repeating: 7, count: 32))
        let otherKey = SymmetricKey(data: Data(repeating: 8, count: 32))
        let packet = LoopbackPacket.seal(type: LoopbackPacket.acknowledgement,
                                         sessionID: 99, sequence: 0,
                                         samples: [], key: key)
        #expect(LoopbackPacket.isValidAcknowledgement(packet,
                                                      sessionID: 99, key: key))
        #expect(!LoopbackPacket.isValidAcknowledgement(packet,
                                                       sessionID: 100, key: key))
        #expect(!LoopbackPacket.isValidAcknowledgement(packet,
                                                       sessionID: 99, key: otherKey))
    }

    @Test func stopPacketIsAuthenticatedAndCarriesNoSamples() {
        let key = SymmetricKey(data: Data(repeating: 9, count: 32))
        let packet = LoopbackPacket.seal(type: LoopbackPacket.stop,
                                         sessionID: 101, sequence: 9,
                                         samples: [], key: key)
        #expect(packet[5] == LoopbackPacket.stop)
        #expect(packet.count == LoopbackPacket.headerBytes + LoopbackPacket.tagBytes)
        #expect(packet[20] == 0 && packet[21] == 0)
    }
}
