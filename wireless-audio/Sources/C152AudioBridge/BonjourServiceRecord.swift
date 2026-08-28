import Foundation

enum BonjourServiceRecordError: Error, Equatable {
    case invalidBindingTag
}

struct BonjourServiceRecord: Equatable {
    static let serviceType = "_c152host._udp"
    let txtRecord: Data

    init(identity: DiscoveryIdentity) throws {
        try self.init(bindingTag: identity.hexTag)
    }

    init(bindingTag: String) throws {
        guard bindingTag.count == 32,
              bindingTag.utf8.allSatisfy({
                  ($0 >= 48 && $0 <= 57) || ($0 >= 97 && $0 <= 102)
              }) else {
            throw BonjourServiceRecordError.invalidBindingTag
        }
        let entries = ["v=1", "id=\(bindingTag)"]
        var encoded = Data()
        for entry in entries {
            let bytes = Data(entry.utf8)
            encoded.append(UInt8(bytes.count))
            encoded.append(bytes)
        }
        txtRecord = encoded
    }
}
