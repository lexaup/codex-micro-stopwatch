import Foundation
import Testing
@testable import C152AudioBridge

@Suite struct DiscoveryIdentityTests {
    @Test func matchesFirmwareHKDFVector() throws {
        let key = Data((0..<32).map(UInt8.init))
        let identity = try DiscoveryIdentity(networkKey: key)
        #expect(identity.hexTag == "27b4fd1e16d287ec4152c310de637f2e")
    }

    @Test func differentKeysProduceDifferentTags() throws {
        let first = try DiscoveryIdentity(networkKey: Data(repeating: 1, count: 32))
        let second = try DiscoveryIdentity(networkKey: Data(repeating: 2, count: 32))
        #expect(first.hexTag != second.hexTag)
    }

    @Test func rejectsInvalidKeyLength() {
        #expect(throws: DiscoveryIdentityError.invalidKeyLength) {
            try DiscoveryIdentity(networkKey: Data(repeating: 1, count: 31))
        }
    }
}
