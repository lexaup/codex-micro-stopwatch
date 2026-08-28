import Foundation
import Testing
@testable import C152AudioBridge

private func decodeTXT(_ data: Data) -> [String] {
    var result: [String] = []
    var offset = data.startIndex
    while offset < data.endIndex {
        let count = Int(data[offset])
        offset += 1
        let end = offset + count
        guard end <= data.endIndex,
              let value = String(data: data[offset..<end], encoding: .utf8) else {
            return []
        }
        result.append(value)
        offset = end
    }
    return result
}

@Suite struct BonjourServiceRecordTests {
    @Test func publishesOnlyVersionAndDerivedBindingTag() throws {
        let key = Data((0..<32).map(UInt8.init))
        let identity = try DiscoveryIdentity(networkKey: key)
        let record = try BonjourServiceRecord(identity: identity)
        #expect(BonjourServiceRecord.serviceType == "_c152host._udp")
        #expect(decodeTXT(record.txtRecord) == [
            "v=1", "id=27b4fd1e16d287ec4152c310de637f2e",
        ])
        #expect(!record.txtRecord.contains(key))
    }

    @Test func rejectsInvalidTagLength() {
        #expect(throws: BonjourServiceRecordError.invalidBindingTag) {
            try BonjourServiceRecord(bindingTag: "abcd")
        }
    }
}
