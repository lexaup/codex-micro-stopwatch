import AppKit
import ApplicationServices
import Foundation

enum AIv2tTriggerError: Error {
    case notRunning
    case accessibilityDenied
    case eventCreationFailed
}

final class AIv2tTrigger {
    static let bundleIdentifier = "com.vvclaw.commander"
    private static let nxKeyTypePlay: Int32 = 16

    func probe() throws {
        guard !NSRunningApplication.runningApplications(withBundleIdentifier: Self.bundleIdentifier).isEmpty else {
            throw AIv2tTriggerError.notRunning
        }
        guard AXIsProcessTrusted() else { throw AIv2tTriggerError.accessibilityDenied }
    }

    func toggle() throws {
        try probe()
        try postMediaKey(isDown: true)
        try postMediaKey(isDown: false)
    }

    private func postMediaKey(isDown: Bool) throws {
        let keyState: Int32 = isDown ? 0x0a : 0x0b
        let data1 = Int((Self.nxKeyTypePlay << 16) | (keyState << 8))
        guard let event = NSEvent.otherEvent(with: .systemDefined,
                                             location: .zero,
                                             modifierFlags: [],
                                             timestamp: ProcessInfo.processInfo.systemUptime,
                                             windowNumber: 0,
                                             context: nil,
                                             subtype: 8,
                                             data1: data1,
                                             data2: -1)?.cgEvent else {
            throw AIv2tTriggerError.eventCreationFailed
        }
        event.post(tap: .cghidEventTap)
    }
}
