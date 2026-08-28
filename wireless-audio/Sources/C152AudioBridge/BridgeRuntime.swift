import C152AudioCore
import Foundation

final class RuntimeEffects: BridgeEffects {
    private let routing: AudioRouting
    private let trigger: AIv2tTrigger
    private let loopback: LoopbackSender
    private let verbose: Bool
    private let routingPolicy: AudioRoutingPolicy
    private let audioMode: AudioMode
    private var directSessionID: UInt64?
    var readyHandler: ((UInt64) -> Void)?

    init(routing: AudioRouting, trigger: AIv2tTrigger,
         loopback: LoopbackSender, routingPolicy: AudioRoutingPolicy,
         verbose: Bool) {
        self.routing = routing
        self.trigger = trigger
        self.loopback = loopback
        self.routingPolicy = routingPolicy
        audioMode = routingPolicy.requiresInputSwitch ? .virtualInput : .aiv2tDirect
        self.verbose = verbose
    }

    func selectWirelessInput() throws -> String {
        guard routingPolicy.requiresInputSwitch else { return "" }
        return try routing.selectWirelessInput()
    }
    func startVirtualInput(sessionID: UInt64) throws {
        try loopback.reset(sessionID: sessionID)
        if audioMode == .aiv2tDirect { directSessionID = sessionID }
    }
    func probeDirectReceiver() throws { try loopback.probe(sessionID: 1) }
    func triggerAIv2tStart() throws {
        guard audioMode == .virtualInput else { return }
        try trigger.toggle()
    }
    func sendReady(sessionID: UInt64) { readyHandler?(sessionID) }
    func sendAudio(_ block: JitterAudioBlock, sessionID: UInt64) throws {
        try loopback.send(block: block, sessionID: sessionID)
        if verbose && block.concealed { fputs("c152-audio-bridge: concealed-block\n", stderr) }
    }
    func triggerAIv2tStop() {
        if audioMode == .aiv2tDirect {
            guard let sessionID = directSessionID else { return }
            directSessionID = nil
            do {
                try loopback.stop(sessionID: sessionID)
            } catch {
                fputs("c152-audio-bridge: aiv2t-direct-stop-failed error=\(String(reflecting: error))\n", stderr)
            }
            return
        }
        do {
            try trigger.toggle()
        } catch {
            fputs("c152-audio-bridge: aiv2t-stop-trigger-failed error=\(String(reflecting: error))\n", stderr)
        }
    }
    func restoreInput(deviceUID: String) {
        guard routingPolicy.requiresInputRestore else { return }
        try? routing.restoreInput(deviceUID: deviceUID)
    }
    func showError(_ failure: WirelessAudioSessionFailure) {
        fputs("c152-audio-bridge: \(failure)\n", stderr)
    }
}

final class BridgeRuntime {
    private let queue = DispatchQueue(label: "io.github.codex-micro-stopwatch.c152-audio-bridge")
    private let configuration: BridgeConfiguration
    private let routing: AudioRouting
    private let trigger = AIv2tTrigger()
    private let effects: RuntimeEffects
    private let composerAccessibility = ComposerAccessibility()
    private lazy var undoCoordinator = UndoCoordinator(
        accessibility: composerAccessibility,
        targetBundleIdentifier: configuration.targetBundleIdentifier,
        now: { ContinuousClock.now }
    )
    private lazy var undoRuntime = BridgeUndoRuntime(
        coordinator: undoCoordinator,
        sender: { [weak self] sessionID, message in
            self?.receiver.sendControl(message, sessionID: sessionID)
        }
    )
    private lazy var controller = BridgeController(
        effects: effects,
        forwardingMode: configuration.audioMode == .aiv2tDirect ? .packetDriven : .clocked)
    private lazy var receiver = NetworkReceiver(
        port: configuration.listenPort,
        baseKey: configuration.networkKey!,
        queue: queue,
        eventHandler: { [weak self] event in self?.handle(event) },
        failureHandler: { [weak self] failure in
            self?.handleNetworkFailure(failure)
        }
    )
    private var timer: DispatchSourceTimer?
    private var lastUndoTickMilliseconds: Int64 = 0

    init(configuration: BridgeConfiguration, verbose: Bool) throws {
        guard let loopbackKey = configuration.loopbackKey,
              configuration.networkKey != nil else { throw BridgeRuntimeError.invalidConfiguration }
        self.configuration = configuration
        routing = AudioRouting(recoveryMarkerPath: configuration.recoveryMarkerPath)
        let policy = AudioRoutingPolicy(mode: configuration.audioMode)
        let acknowledgementTimeout = configuration.audioMode == .aiv2tDirect ? 150 : nil
        let loopback = try LoopbackSender(
            keyData: loopbackKey,
            port: configuration.audioMode == .aiv2tDirect ? LoopbackSender.directPort : 49152,
            acknowledgementTimeoutMilliseconds: acknowledgementTimeout)
        effects = RuntimeEffects(routing: routing, trigger: trigger,
                                 loopback: loopback, routingPolicy: policy,
                                 verbose: verbose)
    }

    func dryRun() throws {
        try routing.recoverIfNeeded()
        if configuration.audioMode == .virtualInput {
            try routing.probeWirelessInput()
        } else {
            try effects.probeDirectReceiver()
        }
        if configuration.audioMode == .virtualInput { try trigger.probe() }
        let undoAvailable = composerAccessibility.permissionStatus(prompt: true)
        print("c152-audio-bridge: undo_accessibility=\(undoAvailable ? "available" : "unavailable")")
    }

    func start() throws {
        try routing.recoverIfNeeded()
        effects.readyHandler = { [weak self] sessionID in self?.receiver.sendReady(sessionID: sessionID) }
        try receiver.start()
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now() + .milliseconds(10),
                       repeating: .milliseconds(10), leeway: .milliseconds(1))
        timer.setEventHandler { [weak self] in
            let now = Int64(DispatchTime.now().uptimeNanoseconds / 1_000_000)
            self?.controller.handle(.tick(nowMilliseconds: now))
            guard let self,
                  now - self.lastUndoTickMilliseconds >= 100 else { return }
            self.lastUndoTickMilliseconds = now
            self.undoRuntime.tick()
        }
        self.timer = timer
        timer.resume()
    }

    func stop() {
        queue.sync {
            controller.handle(.failed(.networkLost))
            undoRuntime.transportReset()
            timer?.cancel()
            timer = nil
            receiver.cancel()
        }
    }

    private func handle(_ event: AuthenticatedNetworkEvent) {
        switch event {
        case .start(let sessionID, let generation):
            undoRuntime.start(sessionID: sessionID, generation: generation)
            controller.handle(.startAuthenticated(sessionID: sessionID))
        case .audio(let sessionID, let sequence, let samples, let arrivalMilliseconds):
            _ = sessionID
            controller.handle(.audio(sequence: sequence, samples: samples,
                                     arrivalMilliseconds: arrivalMilliseconds))
        case .stop(let sessionID):
            controller.handle(.stopAuthenticated(sessionID: sessionID))
            queue.asyncAfter(deadline: .now() + .milliseconds(100)) { [weak self] in
                self?.controller.handle(.tailComplete(sessionID: sessionID))
                self?.undoRuntime.tailComplete(sessionID: sessionID)
            }
        case .keepalive:
            break
        case .undoRequest(let sessionID, let generation, let nonce):
            undoRuntime.request(sessionID: sessionID, generation: generation,
                                nonce: nonce)
        case .inputInvalidated(let sessionID, let generation, let reason):
            undoRuntime.inputInvalidated(sessionID: sessionID,
                                         generation: generation,
                                         reason: reason)
        case .transportReset:
            undoRuntime.transportReset()
        }
    }

    private func handleNetworkFailure(_ failure: WirelessAudioSessionFailure) {
        controller.handle(.failed(failure))
        undoRuntime.transportReset()
    }
}
