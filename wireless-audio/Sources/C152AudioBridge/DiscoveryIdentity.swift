import CryptoKit
import Foundation

enum DiscoveryIdentityError: Error, Equatable {
    case invalidKeyLength
}

struct DiscoveryIdentity: Equatable {
    static let label = Data("c152-audio-discovery-id-v1".utf8)
    let tag: Data

    init(networkKey: Data) throws {
        guard networkKey.count == 32 else {
            throw DiscoveryIdentityError.invalidKeyLength
        }
        let derived = HKDF<SHA256>.deriveKey(
            inputKeyMaterial: SymmetricKey(data: networkKey),
            salt: Data(),
            info: Self.label,
            outputByteCount: 16)
        tag = derived.withUnsafeBytes { Data($0) }
    }

    var hexTag: String {
        tag.map { String(format: "%02x", $0) }.joined()
    }
}
