import Darwin
import Foundation

struct ComposerSnapshot: Equatable, Sendable {
    let pid: pid_t
    let elementIdentity: UInt
    let valueDigest: Data
    let selectionDigest: Data

    func isSameElement(as other: ComposerSnapshot) -> Bool {
        pid == other.pid && elementIdentity == other.elementIdentity
    }
}

protocol ComposerAccessing: AnyObject {
    func permissionStatus(prompt: Bool) -> Bool
    func snapshot(targetBundleIdentifier: String) throws -> ComposerSnapshot
    func postUndo(toPID pid: pid_t) throws
}
