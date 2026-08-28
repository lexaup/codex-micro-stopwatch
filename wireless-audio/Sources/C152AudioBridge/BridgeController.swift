import C152AudioCore
import Foundation

protocol BridgeEffects: AnyObject {
    func selectWirelessInput() throws -> String
    func startVirtualInput(sessionID: UInt64) throws
    func triggerAIv2tStart() throws
    func sendReady(sessionID: UInt64)
    func sendAudio(_ block: JitterAudioBlock, sessionID: UInt64) throws
    func triggerAIv2tStop()
    func restoreInput(deviceUID: String)
    func showError(_ failure: WirelessAudioSessionFailure)
}

enum BridgeEvent: Sendable {
    case startAuthenticated(sessionID: UInt64)
    case audio(sequence: UInt32, samples: [Int16], arrivalMilliseconds: Int64)
    case stopAuthenticated(sessionID: UInt64)
    case tailComplete(sessionID: UInt64)
    case tick(nowMilliseconds: Int64)
    case failed(WirelessAudioSessionFailure)
}

enum AudioForwardingMode: Sendable {
    case clocked
    case packetDriven
}

final class BridgeController {
    private let effects: BridgeEffects
    private let forwardingMode: AudioForwardingMode
    private var session = WirelessAudioSession()
    private var jitter = JitterBuffer()
    private var activeSessionID: UInt64?
    private var didPrime = false

    init(effects: BridgeEffects, forwardingMode: AudioForwardingMode = .clocked) {
        self.effects = effects
        self.forwardingMode = forwardingMode
    }

    func handle(_ event: BridgeEvent) {
        switch event {
        case .startAuthenticated(let sessionID):
            if let activeSessionID {
                guard activeSessionID != sessionID else { return }
                reduce(.failed(.networkLost))
                self.activeSessionID = nil
            }
            activeSessionID = sessionID
            jitter = JitterBuffer()
            didPrime = false
            reduce(.authenticatedStart(sessionID: sessionID))

        case .audio(let sequence, let samples, let arrivalMilliseconds):
            guard activeSessionID != nil else { return }
            guard jitter.push(sequence: sequence,
                              samples: samples,
                              arrivalMilliseconds: arrivalMilliseconds) == .accepted else { return }
            if !didPrime, jitter.bufferedBlockCount >= jitter.targetDepthBlocks {
                didPrime = true
                reduce(.bufferPrimed)
            }
            if forwardingMode == .packetDriven, session.phase == .recording {
                forwardNextBlock(nowMilliseconds: arrivalMilliseconds)
            }

        case .tick(let nowMilliseconds):
            guard forwardingMode == .clocked else { return }
            guard let activeSessionID,
                  session.phase == .recording || session.phase == .tailing else { return }
            _ = activeSessionID
            forwardNextBlock(nowMilliseconds: nowMilliseconds)

        case .stopAuthenticated(let sessionID):
            guard activeSessionID == sessionID else { return }
            if forwardingMode == .packetDriven, session.phase == .recording,
               jitter.bufferedBlockCount > 0 {
                forwardNextBlock(nowMilliseconds: Int64(
                    DispatchTime.now().uptimeNanoseconds / 1_000_000))
            }
            guard activeSessionID == sessionID else { return }
            reduce(.stopReceived)

        case .tailComplete(let sessionID):
            guard activeSessionID == sessionID else { return }
            reduce(.tailComplete)
            activeSessionID = nil

        case .failed(let failure):
            reduce(.failed(failure))
            activeSessionID = nil
        }
    }

    private func forwardNextBlock(nowMilliseconds: Int64) {
        guard let activeSessionID else { return }
        do {
            try effects.sendAudio(jitter.readBlock(nowMilliseconds: nowMilliseconds),
                                  sessionID: activeSessionID)
        } catch {
            reduce(.failed(.bridgeUnavailable))
            self.activeSessionID = nil
        }
    }

    private func reduce(_ event: WirelessAudioSessionEvent) {
        let actions = session.handle(event)
        for action in actions { perform(action) }
    }

    private func perform(_ action: WirelessAudioSessionAction) {
        switch action {
        case .selectWirelessInput:
            do {
                let previousUID = try effects.selectWirelessInput()
                reduce(.inputReady(previousDeviceUID: previousUID))
            } catch {
                reduce(.failed(.virtualInputUnavailable))
                activeSessionID = nil
            }

        case .startVirtualInput:
            guard let activeSessionID else { return }
            do {
                try effects.startVirtualInput(sessionID: activeSessionID)
            } catch {
                reduce(.failed(.bridgeUnavailable))
                self.activeSessionID = nil
            }

        case .triggerAIv2tStart:
            do {
                try effects.triggerAIv2tStart()
            } catch {
                reduce(.failed(.aiv2tUnavailable))
                activeSessionID = nil
            }

        case .sendReady:
            if let activeSessionID { effects.sendReady(sessionID: activeSessionID) }

        case .triggerAIv2tStop:
            effects.triggerAIv2tStop()

        case .restoreInput(let deviceUID):
            effects.restoreInput(deviceUID: deviceUID)

        case .showError(let failure):
            effects.showError(failure)
        }
    }
}
