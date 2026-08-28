import C152AudioCore
import CryptoKit
import Foundation
import Network

enum AuthenticatedNetworkEvent: Sendable {
    case start(sessionID: UInt64, generation: UInt32)
    case audio(sessionID: UInt64, sequence: UInt32, samples: [Int16], arrivalMilliseconds: Int64)
    case stop(sessionID: UInt64)
    case keepalive(sessionID: UInt64)
    case undoRequest(sessionID: UInt64, generation: UInt32, nonce: UInt32)
    case inputInvalidated(sessionID: UInt64, generation: UInt32,
                          reason: InputInvalidationReason)
    case transportReset
}

struct AuthenticatedPacketRouter {
    private(set) var activeSessionID: UInt64?

    mutating func route(header: WirelessAudioHeader, payload: Data,
                        arrivalMilliseconds: Int64) -> AuthenticatedNetworkEvent? {
        switch header.packetType {
        case .start:
            let generation: UInt32
            if payload.isEmpty {
                generation = 0
            } else if payload.count == 4 {
                generation = payload.reduce(UInt32(0)) {
                    ($0 << 8) | UInt32($1)
                }
            } else {
                return nil
            }
            activeSessionID = header.sessionID
            return .start(sessionID: header.sessionID, generation: generation)

        case .audio where activeSessionID == header.sessionID:
            guard payload.count ==
                    JitterBuffer.samplesPerBlock * MemoryLayout<Int16>.size else {
                return nil
            }
            let bytes = [UInt8](payload)
            var samples = [Int16]()
            samples.reserveCapacity(JitterBuffer.samplesPerBlock)
            for offset in stride(from: 0, to: bytes.count, by: 2) {
                let bits = UInt16(bytes[offset]) |
                    (UInt16(bytes[offset + 1]) << 8)
                samples.append(Int16(bitPattern: bits))
            }
            return .audio(sessionID: header.sessionID,
                          sequence: header.sequence,
                          samples: samples,
                          arrivalMilliseconds: arrivalMilliseconds)

        case .stop where payload.isEmpty && activeSessionID == header.sessionID:
            return .stop(sessionID: header.sessionID)

        case .keepalive where payload.isEmpty && activeSessionID == header.sessionID:
            return .keepalive(sessionID: header.sessionID)

        case .undoRequest where activeSessionID == header.sessionID:
            guard let message = try? UndoControlMessage.decode(
                type: .undoRequest, payload: payload
            ), case let .request(generation, nonce) = message else { return nil }
            return .undoRequest(sessionID: header.sessionID,
                                generation: generation, nonce: nonce)

        case .inputInvalidated where activeSessionID == header.sessionID:
            guard let message = try? UndoControlMessage.decode(
                type: .inputInvalidated, payload: payload
            ), case let .invalidated(generation, reason) = message else {
                return nil
            }
            return .inputInvalidated(sessionID: header.sessionID,
                                     generation: generation, reason: reason)

        default:
            return nil
        }
    }

    mutating func reset() { activeSessionID = nil }
}

enum NetworkKeySchedule {
    static func deviceToMac(_ baseKey: Data) -> SymmetricKey {
        HKDF<SHA256>.deriveKey(inputKeyMaterial: SymmetricKey(data: baseKey),
                               info: Data("c152-audio-device-to-mac-v1".utf8),
                               outputByteCount: 32)
    }

    static func macToDevice(_ baseKey: Data) -> SymmetricKey {
        HKDF<SHA256>.deriveKey(inputKeyMaterial: SymmetricKey(data: baseKey),
                               info: Data("c152-audio-mac-to-device-v1".utf8),
                               outputByteCount: 32)
    }
}

final class NetworkReceiver {
    private let queue: DispatchQueue
    private let port: UInt16
    private let receiveKey: SymmetricKey
    private let sendKey: SymmetricKey
    private let serviceRecord: BonjourServiceRecord?
    private let eventHandler: (AuthenticatedNetworkEvent) -> Void
    private let failureHandler: (WirelessAudioSessionFailure) -> Void
    private var listener: NWListener?
    private var connections: [ObjectIdentifier: NWConnection] = [:]
    private var activeConnection: NWConnection?
    private var activeSessionID: UInt64?
    private var replayWindow = ReplayWindow()
    private var responseSequence: UInt32 = 0
    private var router = AuthenticatedPacketRouter()

    init(port: UInt16,
         baseKey: Data,
         queue: DispatchQueue,
         eventHandler: @escaping (AuthenticatedNetworkEvent) -> Void,
         failureHandler: @escaping (WirelessAudioSessionFailure) -> Void) {
        self.port = port
        receiveKey = NetworkKeySchedule.deviceToMac(baseKey)
        sendKey = NetworkKeySchedule.macToDevice(baseKey)
        serviceRecord = try? BonjourServiceRecord(
            identity: DiscoveryIdentity(networkKey: baseKey))
        self.queue = queue
        self.eventHandler = eventHandler
        self.failureHandler = failureHandler
    }

    func start() throws {
        guard let nwPort = NWEndpoint.Port(rawValue: port) else { throw BridgeRuntimeError.invalidConfiguration }
        let listener = try NWListener(using: .udp, on: nwPort)
        guard let serviceRecord else {
            throw BridgeRuntimeError.invalidConfiguration
        }
        listener.service = NWListener.Service(
            name: nil,
            type: BonjourServiceRecord.serviceType,
            domain: nil,
            txtRecord: serviceRecord.txtRecord)
        listener.stateUpdateHandler = { [weak self] state in
            guard let self else { return }
            if case .failed = state { self.failureHandler(.networkLost) }
        }
        listener.newConnectionHandler = { [weak self] connection in self?.accept(connection) }
        self.listener = listener
        listener.start(queue: queue)
    }

    func cancel() {
        listener?.cancel()
        listener = nil
        for connection in connections.values { connection.cancel() }
        connections.removeAll()
        activeConnection = nil
        activeSessionID = nil
        router.reset()
    }

    func sendReady(sessionID: UInt64) {
        send(packetType: .ready, payload: Data(), sessionID: sessionID)
    }

    func sendControl(_ message: UndoControlMessage, sessionID: UInt64) {
        guard let payload = try? message.encode() else { return }
        send(packetType: message.packetType, payload: payload,
             sessionID: sessionID)
    }

    private func send(packetType: WirelessAudioPacketType, payload: Data,
                      sessionID: UInt64) {
        guard activeSessionID == sessionID,
              let connection = activeConnection else { return }
        let header = WirelessAudioHeader(packetType: packetType,
                                         sessionID: sessionID,
                                         sequence: responseSequence,
                                         payloadLength: UInt16(payload.count))
        responseSequence &+= 1
        guard let datagram = try? PacketCrypto.seal(
            header: header, payload: payload, key: sendKey
        ) else { return }
        connection.send(content: datagram, completion: .contentProcessed { [weak self] error in
            if error != nil { self?.failureHandler(.networkLost) }
        })
    }

    private func accept(_ connection: NWConnection) {
        let identifier = ObjectIdentifier(connection)
        connections[identifier] = connection
        connection.stateUpdateHandler = { [weak self, weak connection] state in
            guard let self, let connection else { return }
            switch state {
            case .ready:
                self.receive(on: connection)
            case .failed, .cancelled:
                self.connections.removeValue(forKey: ObjectIdentifier(connection))
                if self.activeConnection === connection {
                    self.activeConnection = nil
                    self.activeSessionID = nil
                    self.router.reset()
                    self.eventHandler(.transportReset)
                    self.failureHandler(.networkLost)
                }
            default: break
            }
        }
        connection.start(queue: queue)
    }

    private func receive(on connection: NWConnection) {
        connection.receiveMessage { [weak self, weak connection] data, _, _, error in
            guard let self, let connection else { return }
            if let data { self.process(data, from: connection) }
            if error == nil { self.receive(on: connection) }
        }
    }

    private func process(_ datagram: Data, from connection: NWConnection) {
        let packet: WirelessAudioPacket
        do {
            packet = try PacketCrypto.open(datagram: datagram,
                                           key: receiveKey,
                                           replayWindow: &replayWindow)
        } catch PacketCryptoError.authenticationFailed {
            failureHandler(.authenticationFailed)
            return
        } catch {
            return
        }

        let header = packet.header
        if header.packetType == .start {
            guard let event = router.route(
                header: header,
                payload: packet.payload,
                arrivalMilliseconds: Int64(
                    DispatchTime.now().uptimeNanoseconds / 1_000_000)
            ) else { return }
            activeConnection = connection
            activeSessionID = header.sessionID
            responseSequence = 0
            eventHandler(event)
            return
        }
        guard activeConnection === connection,
              activeSessionID == header.sessionID else { return }
        let milliseconds = Int64(
            DispatchTime.now().uptimeNanoseconds / 1_000_000
        )
        if let event = router.route(header: header, payload: packet.payload,
                                    arrivalMilliseconds: milliseconds) {
            eventHandler(event)
        }
    }
}
