import AppKit
import ApplicationServices
import CryptoKit
import Darwin
import Foundation

extension BridgeConfiguration {
    var targetBundleIdentifier: String { "com.openai.codex" }
}

enum ComposerAccessibilityError: Error {
    case permissionUnavailable
    case targetNotFrontmost
    case focusedElementUnavailable
    case focusedElementNotEditable
    case valueUnavailable
    case eventCreationFailed
}

struct EnhancedAccessibilityEnabler {
    typealias Setter = () -> AXError
    typealias Reader = () -> (AXError, Bool)

    let setEnabled: Setter
    let readEnabled: Reader

    func enable() -> Bool {
        // ChatGPT 26.818 applies this attribute while returning
        // kAXErrorNotImplemented. The readback is therefore authoritative.
        _ = setEnabled()
        let (status, enabled) = readEnabled()
        return status == .success && enabled
    }
}

struct ComposerElementCandidate: Equatable {
    let index: Int
    let elementPID: pid_t
    let role: String
    let valueSettable: Bool
}

enum ComposerAccessibilityPolicy {
    static func accepts(frontmostBundleIdentifier: String?,
                        targetBundleIdentifier: String,
                        frontmostPID: pid_t,
                        elementPID: pid_t,
                        role: String,
                        valueSettable: Bool) -> Bool {
        frontmostBundleIdentifier == targetBundleIdentifier &&
            frontmostPID == elementPID &&
            (role == kAXTextAreaRole as String ||
             role == kAXTextFieldRole as String) &&
            valueSettable
    }

    static func uniqueEditableCandidate(
        frontmostBundleIdentifier: String?,
        targetBundleIdentifier: String,
        frontmostPID: pid_t,
        candidates: [ComposerElementCandidate]
    ) -> ComposerElementCandidate? {
        let accepted = candidates.filter {
            accepts(
                frontmostBundleIdentifier: frontmostBundleIdentifier,
                targetBundleIdentifier: targetBundleIdentifier,
                frontmostPID: frontmostPID,
                elementPID: $0.elementPID,
                role: $0.role,
                valueSettable: $0.valueSettable
            )
        }
        return accepted.count == 1 ? accepted[0] : nil
    }
}

final class ComposerAccessibility: ComposerAccessing {
    private static let fallbackMaximumDepth = 40
    private static let fallbackMaximumElements = 4_096
    private var cachedElement: AXUIElement?
    private var cachedTargetBundleIdentifier: String?

    func permissionStatus(prompt: Bool) -> Bool {
        let promptKey = kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String
        return AXIsProcessTrustedWithOptions([promptKey: prompt] as CFDictionary)
    }

    func snapshot(targetBundleIdentifier: String) throws -> ComposerSnapshot {
        guard AXIsProcessTrusted() else {
            throw ComposerAccessibilityError.permissionUnavailable
        }
        guard let frontmost = NSWorkspace.shared.frontmostApplication,
              frontmost.bundleIdentifier == targetBundleIdentifier else {
            throw ComposerAccessibilityError.targetNotFrontmost
        }

        let appElement = AXUIElementCreateApplication(
            frontmost.processIdentifier
        )
        _ = enhancedAccessibilityEnabler(for: appElement).enable()

        let element: AXUIElement
        if let cachedElement,
           let cached = candidate(for: cachedElement, index: 0),
           ComposerAccessibilityPolicy.accepts(
               frontmostBundleIdentifier: frontmost.bundleIdentifier,
               targetBundleIdentifier: targetBundleIdentifier,
               frontmostPID: frontmost.processIdentifier,
               elementPID: cached.elementPID,
               role: cached.role,
               valueSettable: cached.valueSettable
           ) {
            element = cachedElement
        } else {
            element = try resolveComposerElement(
                frontmost: frontmost,
                targetBundleIdentifier: targetBundleIdentifier
            )
            cachedElement = element
            cachedTargetBundleIdentifier = targetBundleIdentifier
        }

        let value = try stringAttribute(kAXValueAttribute, from: element)
        let selection = selectionDigest(from: element)
        var elementPID: pid_t = 0
        guard AXUIElementGetPid(element, &elementPID) == .success else {
            throw ComposerAccessibilityError.focusedElementUnavailable
        }
        return ComposerSnapshot(
            pid: elementPID,
            elementIdentity: UInt(CFHash(element)),
            valueDigest: Self.digest(Data(value.utf8)),
            selectionDigest: selection
        )
    }

    func postUndo(toPID pid: pid_t) throws {
        guard let frontmost = NSWorkspace.shared.frontmostApplication,
              frontmost.processIdentifier == pid else {
            throw ComposerAccessibilityError.targetNotFrontmost
        }
        guard let cachedElement,
              let cachedTargetBundleIdentifier else {
            throw ComposerAccessibilityError.focusedElementUnavailable
        }
        let currentElement = try resolveComposerElement(
            frontmost: frontmost,
            targetBundleIdentifier: cachedTargetBundleIdentifier
        )
        guard CFEqual(cachedElement, currentElement) else {
            throw ComposerAccessibilityError.focusedElementNotEditable
        }
        guard AXUIElementSetAttributeValue(
            currentElement,
            kAXFocusedAttribute as CFString,
            kCFBooleanTrue
        ) == .success else {
            throw ComposerAccessibilityError.focusedElementNotEditable
        }
        guard let source = CGEventSource(stateID: .hidSystemState),
              let keyDown = CGEvent(keyboardEventSource: source,
                                    virtualKey: 6, keyDown: true),
              let keyUp = CGEvent(keyboardEventSource: source,
                                  virtualKey: 6, keyDown: false) else {
            throw ComposerAccessibilityError.eventCreationFailed
        }
        keyDown.flags = .maskCommand
        keyUp.flags = .maskCommand
        keyDown.postToPid(pid)
        keyUp.postToPid(pid)
    }

    static func diagnostic(for error: Error) -> String {
        "accessibility-error=\(String(reflecting: type(of: error)))"
    }

    private func enhancedAccessibilityEnabler(
        for appElement: AXUIElement
    ) -> EnhancedAccessibilityEnabler {
        let attribute = "AXEnhancedUserInterface" as CFString
        return EnhancedAccessibilityEnabler(
            setEnabled: {
                AXUIElementSetAttributeValue(
                    appElement, attribute, kCFBooleanTrue
                )
            },
            readEnabled: {
                var value: CFTypeRef?
                let status = AXUIElementCopyAttributeValue(
                    appElement, attribute, &value
                )
                guard status == .success,
                      let value,
                      CFGetTypeID(value) == CFBooleanGetTypeID() else {
                    return (status, false)
                }
                let boolean = unsafeBitCast(value, to: CFBoolean.self)
                return (status, CFBooleanGetValue(boolean))
            }
        )
    }

    private func stringAttribute(_ attribute: String,
                                 from element: AXUIElement) throws -> String {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(
            element, attribute as CFString, &value
        ) == .success,
        let string = value as? String else {
            throw ComposerAccessibilityError.valueUnavailable
        }
        return string
    }

    private func resolveComposerElement(
        frontmost: NSRunningApplication,
        targetBundleIdentifier: String
    ) throws -> AXUIElement {
        let appElement = AXUIElementCreateApplication(frontmost.processIdentifier)
        if let focused = elementAttribute(kAXFocusedUIElementAttribute,
                                          from: appElement),
           let direct = candidate(for: focused, index: 0),
           ComposerAccessibilityPolicy.accepts(
               frontmostBundleIdentifier: frontmost.bundleIdentifier,
               targetBundleIdentifier: targetBundleIdentifier,
               frontmostPID: frontmost.processIdentifier,
               elementPID: direct.elementPID,
               role: direct.role,
               valueSettable: direct.valueSettable
           ) {
            return focused
        }

        let root = elementAttribute(kAXFocusedWindowAttribute,
                                    from: appElement) ?? appElement
        let elements = descendants(of: root)
        let candidates = elements.enumerated().compactMap {
            candidate(for: $0.element, index: $0.offset)
        }
        guard let selected = ComposerAccessibilityPolicy.uniqueEditableCandidate(
            frontmostBundleIdentifier: frontmost.bundleIdentifier,
            targetBundleIdentifier: targetBundleIdentifier,
            frontmostPID: frontmost.processIdentifier,
            candidates: candidates
        ) else {
            throw ComposerAccessibilityError.focusedElementNotEditable
        }
        return elements[selected.index]
    }

    private func candidate(for element: AXUIElement,
                           index: Int) -> ComposerElementCandidate? {
        var elementPID: pid_t = 0
        guard AXUIElementGetPid(element, &elementPID) == .success,
              let role = try? stringAttribute(kAXRoleAttribute, from: element) else {
            return nil
        }
        var valueSettable = DarwinBoolean(false)
        guard AXUIElementIsAttributeSettable(
            element,
            kAXValueAttribute as CFString,
            &valueSettable
        ) == .success else {
            return nil
        }
        return ComposerElementCandidate(index: index, elementPID: elementPID,
                                        role: role,
                                        valueSettable: valueSettable.boolValue)
    }

    private func elementAttribute(_ attribute: String,
                                  from element: AXUIElement) -> AXUIElement? {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(
            element, attribute as CFString, &value
        ) == .success,
        let value,
        CFGetTypeID(value) == AXUIElementGetTypeID() else {
            return nil
        }
        return unsafeBitCast(value, to: AXUIElement.self)
    }

    private func descendants(of root: AXUIElement) -> [AXUIElement] {
        var result: [AXUIElement] = []
        var queue: [(AXUIElement, Int)] = [(root, 0)]
        var cursor = 0
        while cursor < queue.count,
              result.count < Self.fallbackMaximumElements {
            let (element, depth) = queue[cursor]
            cursor += 1
            result.append(element)
            guard depth < Self.fallbackMaximumDepth else { continue }
            var childrenValue: CFTypeRef?
            guard AXUIElementCopyAttributeValue(
                element,
                kAXChildrenAttribute as CFString,
                &childrenValue
            ) == .success,
            let children = childrenValue as? [AXUIElement] else { continue }
            queue.append(contentsOf: children.map { ($0, depth + 1) })
        }
        return result
    }

    private func selectionDigest(from element: AXUIElement) -> Data {
        var selectionValue: CFTypeRef?
        guard AXUIElementCopyAttributeValue(
            element,
            kAXSelectedTextRangeAttribute as CFString,
            &selectionValue
        ) == .success,
        let selectionValue,
        CFGetTypeID(selectionValue) == AXValueGetTypeID() else {
            return Self.digest(Data([0]))
        }
        let axValue = unsafeBitCast(selectionValue, to: AXValue.self)
        guard AXValueGetType(axValue) == .cfRange else {
            return Self.digest(Data([0]))
        }
        var range = CFRange()
        guard AXValueGetValue(axValue, .cfRange, &range) else {
            return Self.digest(Data([0]))
        }
        var location = Int64(range.location).bigEndian
        var length = Int64(range.length).bigEndian
        var bytes = Data(bytes: &location, count: MemoryLayout<Int64>.size)
        bytes.append(Data(bytes: &length, count: MemoryLayout<Int64>.size))
        return Self.digest(bytes)
    }

    private static func digest(_ data: Data) -> Data {
        Data(SHA256.hash(data: data))
    }
}
