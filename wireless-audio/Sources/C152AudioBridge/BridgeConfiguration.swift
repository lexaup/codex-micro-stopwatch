import Foundation

enum AudioMode: String, Decodable {
    case virtualInput = "virtual-input"
    case aiv2tDirect = "aiv2t-direct"
}

struct AudioRoutingPolicy {
    let mode: AudioMode
    var requiresInputSwitch: Bool { mode == .virtualInput }
    var requiresInputRestore: Bool { requiresInputSwitch }
}

enum BridgeRuntimeError: Error {
    case invalidArguments
    case invalidConfiguration
    case loopbackUnavailable
    case listenerUnavailable
}

struct BridgeConfiguration: Decodable {
    let listenPort: UInt16
    let networkKeyBase64: String
    let loopbackKeyBase64: String
    let recoveryMarkerPath: String
    let audioMode: AudioMode

    private enum CodingKeys: String, CodingKey {
        case listenPort
        case networkKeyBase64
        case loopbackKeyBase64
        case recoveryMarkerPath
        case audioMode
    }

    init(from decoder: Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        listenPort = try values.decode(UInt16.self, forKey: .listenPort)
        networkKeyBase64 = try values.decode(String.self, forKey: .networkKeyBase64)
        loopbackKeyBase64 = try values.decode(String.self, forKey: .loopbackKeyBase64)
        recoveryMarkerPath = try values.decode(String.self, forKey: .recoveryMarkerPath)
        audioMode = try values.decodeIfPresent(AudioMode.self, forKey: .audioMode) ?? .virtualInput
    }

    var networkKey: Data? {
        guard let data = Data(base64Encoded: networkKeyBase64), data.count == 32 else { return nil }
        return data
    }

    var loopbackKey: Data? {
        guard let data = Data(base64Encoded: loopbackKeyBase64), data.count == 32 else { return nil }
        return data
    }

    static func load(path: String) throws -> BridgeConfiguration {
        let data = try Data(contentsOf: URL(fileURLWithPath: path))
        return try JSONDecoder().decode(BridgeConfiguration.self, from: data)
    }
}
