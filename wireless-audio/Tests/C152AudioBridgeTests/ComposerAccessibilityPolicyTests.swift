import Foundation
import Testing
@testable import C152AudioBridge

@Suite struct ComposerAccessibilityPolicyTests {
    @Test func enhancedInterfaceUsesReadbackWhenSetterReportsNotImplemented() {
        var setterCalls = 0
        let enabler = EnhancedAccessibilityEnabler(
            setEnabled: {
                setterCalls += 1
                return .notImplemented
            },
            readEnabled: { (.success, true) }
        )

        #expect(enabler.enable())
        #expect(setterCalls == 1)
    }

    @Test func defaultConfigurationTargetsInstalledChatGPTBundle() throws {
        let data = try JSONSerialization.data(withJSONObject: [
            "listenPort": 49520,
            "networkKeyBase64": Data(repeating: 1, count: 32).base64EncodedString(),
            "loopbackKeyBase64": Data(repeating: 2, count: 32).base64EncodedString(),
            "recoveryMarkerPath": "/tmp/not-used-by-policy-test",
        ])
        let configuration = try JSONDecoder().decode(BridgeConfiguration.self,
                                                     from: data)

        #expect(configuration.targetBundleIdentifier == "com.openai.codex")
    }

    @Test func policyRequiresTargetProcessEditableTextRole() {
        #expect(ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 40,
            role: "AXTextArea",
            valueSettable: true
        ))
        #expect(ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 40,
            role: "AXTextField",
            valueSettable: true
        ))
        #expect(!ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.apple.TextEdit",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 40,
            role: "AXTextArea",
            valueSettable: true
        ))
        #expect(!ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 41,
            role: "AXTextArea",
            valueSettable: true
        ))
        #expect(!ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 40,
            role: "AXButton",
            valueSettable: true
        ))
        #expect(!ComposerAccessibilityPolicy.accepts(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            elementPID: 40,
            role: "AXTextArea",
            valueSettable: false
        ))
    }

    @Test func uniqueEditableDescendantRecoversWhenFocusedElementIsUnavailable() {
        let candidates = [
            ComposerElementCandidate(index: 0, elementPID: 40,
                                     role: "AXGroup", valueSettable: true),
            ComposerElementCandidate(index: 1, elementPID: 40,
                                     role: "AXTextArea", valueSettable: true),
            ComposerElementCandidate(index: 2, elementPID: 41,
                                     role: "AXTextArea", valueSettable: true),
        ]

        #expect(ComposerAccessibilityPolicy.uniqueEditableCandidate(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            candidates: candidates
        )?.index == 1)
    }

    @Test func ambiguousEditableDescendantsFailClosed() {
        let candidates = [
            ComposerElementCandidate(index: 0, elementPID: 40,
                                     role: "AXTextArea", valueSettable: true),
            ComposerElementCandidate(index: 1, elementPID: 40,
                                     role: "AXTextField", valueSettable: true),
        ]

        #expect(ComposerAccessibilityPolicy.uniqueEditableCandidate(
            frontmostBundleIdentifier: "com.openai.codex",
            targetBundleIdentifier: "com.openai.codex",
            frontmostPID: 40,
            candidates: candidates
        ) == nil)
    }

    @Test func diagnosticsNeverIncludeUnderlyingComposerText() {
        struct SensitiveError: Error {
            let text: String
        }
        let sentinel = "private recognized composer sentence"

        let diagnostic = ComposerAccessibility.diagnostic(
            for: SensitiveError(text: sentinel)
        )

        #expect(!diagnostic.contains(sentinel))
        #expect(diagnostic.contains("SensitiveError"))
    }
}
