import Foundation

public enum WirelessAudioSessionPhase: Equatable, Sendable {
    case idle
    case preparing
    case recording
    case tailing
}

public enum WirelessAudioSessionFailure: Equatable, Sendable {
    case bridgeUnavailable
    case virtualInputUnavailable
    case aiv2tUnavailable
    case networkLost
    case bluetoothLost
    case authenticationFailed
}

public enum WirelessAudioSessionEvent: Equatable, Sendable {
    case authenticatedStart(sessionID: UInt64)
    case inputReady(previousDeviceUID: String)
    case bufferPrimed
    case stopReceived
    case tailComplete
    case failed(WirelessAudioSessionFailure)
}

public enum WirelessAudioSessionAction: Equatable, Sendable {
    case selectWirelessInput
    case startVirtualInput
    case triggerAIv2tStart
    case sendReady
    case triggerAIv2tStop
    case restoreInput(deviceUID: String)
    case showError(WirelessAudioSessionFailure)
}

public struct WirelessAudioSession: Sendable {
    public private(set) var phase: WirelessAudioSessionPhase = .idle

    private var sessionID: UInt64?
    private var previousDeviceUID: String?
    private var inputReady = false
    private var bufferReady = false
    private var lastReportedFailure: WirelessAudioSessionFailure?

    public init() {}

    public mutating func handle(_ event: WirelessAudioSessionEvent)
        -> [WirelessAudioSessionAction] {
        switch event {
        case .authenticatedStart(let newSessionID):
            guard phase == .idle else { return [] }
            sessionID = newSessionID
            previousDeviceUID = nil
            inputReady = false
            bufferReady = false
            lastReportedFailure = nil
            phase = .preparing
            return [.selectWirelessInput, .startVirtualInput]

        case .inputReady(let previousUID):
            guard phase == .preparing else { return [] }
            previousDeviceUID = previousUID
            inputReady = true
            return beginRecordingIfReady()

        case .bufferPrimed:
            guard phase == .preparing else { return [] }
            bufferReady = true
            return beginRecordingIfReady()

        case .stopReceived:
            guard phase == .recording else { return [] }
            phase = .tailing
            return []

        case .tailComplete:
            guard phase == .tailing else { return [] }
            var actions: [WirelessAudioSessionAction] = [.triggerAIv2tStop]
            if let previousDeviceUID {
                actions.append(.restoreInput(deviceUID: previousDeviceUID))
            }
            resetToIdle()
            return actions

        case .failed(let failure):
            if phase == .idle, lastReportedFailure == failure {
                return []
            }
            var actions: [WirelessAudioSessionAction] = []
            if phase == .recording || phase == .tailing {
                actions.append(.triggerAIv2tStop)
            }
            if let previousDeviceUID {
                actions.append(.restoreInput(deviceUID: previousDeviceUID))
            }
            actions.append(.showError(failure))
            resetToIdle(preserving: failure)
            return actions
        }
    }

    private mutating func beginRecordingIfReady()
        -> [WirelessAudioSessionAction] {
        guard inputReady, bufferReady else { return [] }
        phase = .recording
        return [.triggerAIv2tStart, .sendReady]
    }

    private mutating func resetToIdle(
        preserving failure: WirelessAudioSessionFailure? = nil
    ) {
        phase = .idle
        sessionID = nil
        previousDeviceUID = nil
        inputReady = false
        bufferReady = false
        lastReportedFailure = failure
    }
}
