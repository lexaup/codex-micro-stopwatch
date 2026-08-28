import Foundation

@main
enum BridgeMain {
    static func main() {
        if CommandLine.arguments.contains("--version") {
            print("c152-audio-bridge 1.0.0")
            return
        }
        do {
            let arguments = CommandLine.arguments
            guard let configIndex = arguments.firstIndex(of: "--config"),
                  configIndex + 1 < arguments.count else { throw BridgeRuntimeError.invalidArguments }
            let configuration = try BridgeConfiguration.load(path: arguments[configIndex + 1])
            let runtime = try BridgeRuntime(configuration: configuration,
                                            verbose: arguments.contains("--verbose"))
            if arguments.contains("--dry-run") {
                try runtime.dryRun()
                print("c152-audio-bridge: dry-run-ok")
                return
            }
            try runtime.start()
            signal(SIGINT, SIG_IGN)
            signal(SIGTERM, SIG_IGN)
            let interrupt = DispatchSource.makeSignalSource(signal: SIGINT, queue: .main)
            let terminate = DispatchSource.makeSignalSource(signal: SIGTERM, queue: .main)
            interrupt.setEventHandler { runtime.stop(); exit(0) }
            terminate.setEventHandler { runtime.stop(); exit(0) }
            interrupt.resume()
            terminate.resume()
            dispatchMain()
        } catch {
            // Configuration keys are never interpolated into these error enums.
            // Preserve the concrete failure so permission and receiver problems
            // do not collapse into the same unhelpful startup message.
            fputs("c152-audio-bridge: startup-failed error=\(String(reflecting: error))\n", stderr)
            exit(1)
        }
    }
}
