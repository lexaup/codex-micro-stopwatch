import CoreAudio
import Darwin
import Foundation

enum AudioRoutingError: Error {
    case wirelessDeviceMissing
    case propertyFailure(OSStatus)
    case verificationFailure
    case recoveryMarkerFailure
}

final class AudioRouting {
    static let wirelessDeviceUID = "io.github.codex-micro-stopwatch.C152WirelessMic.device"
    private let markerURL: URL

    init(recoveryMarkerPath: String) {
        markerURL = URL(fileURLWithPath: recoveryMarkerPath)
    }

    func probeWirelessInput() throws {
        _ = try device(matching: Self.wirelessDeviceUID)
    }

    func selectWirelessInput() throws -> String {
        let priorDevice = try defaultInputDevice()
        let priorUID = try deviceUID(priorDevice)
        let wireless = try device(matching: Self.wirelessDeviceUID)
        try persistRecoveryMarker(priorUID)
        do {
            try setDefaultInput(wireless)
            guard try defaultInputDevice() == wireless else { throw AudioRoutingError.verificationFailure }
            return priorUID
        } catch {
            try? restoreInput(deviceUID: priorUID)
            throw error
        }
    }

    func restoreInput(deviceUID: String) throws {
        let prior = try device(matching: deviceUID)
        try setDefaultInput(prior)
        guard try defaultInputDevice() == prior else { throw AudioRoutingError.verificationFailure }
        try? FileManager.default.removeItem(at: markerURL)
    }

    func recoverIfNeeded() throws {
        guard FileManager.default.fileExists(atPath: markerURL.path) else { return }
        let data = try Data(contentsOf: markerURL)
        let marker = try JSONDecoder().decode(RecoveryMarker.self, from: data)
        try restoreInput(deviceUID: marker.previousDeviceUID)
    }

    private struct RecoveryMarker: Codable {
        let previousDeviceUID: String
    }

    private func persistRecoveryMarker(_ uid: String) throws {
        let directory = markerURL.deletingLastPathComponent()
        try FileManager.default.createDirectory(at: directory,
                                                withIntermediateDirectories: true)
        let data = try JSONEncoder().encode(RecoveryMarker(previousDeviceUID: uid))
        try data.write(to: markerURL, options: .atomic)
        guard chmod(markerURL.path, S_IRUSR | S_IWUSR) == 0 else {
            try? FileManager.default.removeItem(at: markerURL)
            throw AudioRoutingError.recoveryMarkerFailure
        }
    }

    private func defaultInputDevice() throws -> AudioDeviceID {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDefaultInputDevice,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var deviceID = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        let status = AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject),
                                                &address, 0, nil, &size, &deviceID)
        guard status == noErr else { throw AudioRoutingError.propertyFailure(status) }
        return deviceID
    }

    private func setDefaultInput(_ deviceID: AudioDeviceID) throws {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDefaultInputDevice,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var mutableID = deviceID
        let size = UInt32(MemoryLayout<AudioDeviceID>.size)
        let status = AudioObjectSetPropertyData(AudioObjectID(kAudioObjectSystemObject),
                                                &address, 0, nil, size, &mutableID)
        guard status == noErr else { throw AudioRoutingError.propertyFailure(status) }
    }

    private func allDevices() throws -> [AudioDeviceID] {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDevices,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var size: UInt32 = 0
        var status = AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject),
                                                    &address, 0, nil, &size)
        guard status == noErr else { throw AudioRoutingError.propertyFailure(status) }
        var devices = Array(repeating: AudioDeviceID(0),
                            count: Int(size) / MemoryLayout<AudioDeviceID>.size)
        status = AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject),
                                            &address, 0, nil, &size, &devices)
        guard status == noErr else { throw AudioRoutingError.propertyFailure(status) }
        return devices
    }

    private func device(matching uid: String) throws -> AudioDeviceID {
        for device in try allDevices() where try deviceUID(device) == uid { return device }
        throw AudioRoutingError.wirelessDeviceMissing
    }

    private func deviceUID(_ device: AudioDeviceID) throws -> String {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioDevicePropertyDeviceUID,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var value: CFString? = nil
        var size = UInt32(MemoryLayout<CFString?>.size)
        let status = withUnsafeMutablePointer(to: &value) { pointer in
            AudioObjectGetPropertyData(device, &address, 0, nil, &size, pointer)
        }
        guard status == noErr, let value else { throw AudioRoutingError.propertyFailure(status) }
        return value as String
    }
}
