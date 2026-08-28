import Foundation

public enum JitterBufferPushResult: Equatable, Sendable {
    case accepted
    case duplicate
    case late
    case invalidSampleCount
}

public struct JitterAudioBlock: Equatable, Sendable {
    public let sequence: UInt32
    public let samples: [Int16]
    public let concealed: Bool
}

public struct JitterBuffer: Sendable {
    public static let samplesPerBlock = 480

    public private(set) var targetDepthBlocks = 2
    public var bufferedBlockCount: Int { blocks.count }

    private var blocks: [UInt32: [Int16]] = [:]
    private var nextSequence: UInt32?
    private var stableTimingSamples = 0
    private var lateTimingSamples = 0

    public init() {}

    public mutating func push(sequence: UInt32,
                              samples: [Int16],
                              arrivalMilliseconds: Int64)
        -> JitterBufferPushResult {
        _ = arrivalMilliseconds
        guard samples.count == Self.samplesPerBlock else {
            return .invalidSampleCount
        }
        if let nextSequence, sequence < nextSequence {
            return .late
        }
        guard blocks[sequence] == nil else { return .duplicate }
        blocks[sequence] = samples
        if nextSequence == nil {
            nextSequence = sequence
        }

        // Bound memory independently of network behavior. The real-time reader
        // will conceal anything evicted before it is consumed.
        if blocks.count > 8, let oldest = blocks.keys.min() {
            blocks.removeValue(forKey: oldest)
        }
        return .accepted
    }

    public mutating func readBlock(nowMilliseconds: Int64) -> JitterAudioBlock {
        _ = nowMilliseconds
        let sequence = nextSequence ?? 0
        let samples = blocks.removeValue(forKey: sequence)
        // Advance across a real packet or a confirmed gap only. When the
        // buffer is simply empty, keep waiting for this sequence so one early
        // timer tick cannot make every later packet permanently late.
        if samples != nil || blocks.keys.contains(where: { $0 > sequence }) {
            nextSequence = sequence &+ 1
        }
        if let samples {
            return JitterAudioBlock(sequence: sequence,
                                    samples: samples,
                                    concealed: false)
        }
        return JitterAudioBlock(
            sequence: sequence,
            samples: Array(repeating: 0, count: Self.samplesPerBlock),
            concealed: true
        )
    }

    @discardableResult
    public mutating func noteTimingSample(wasLate: Bool) -> Int {
        if wasLate {
            stableTimingSamples = 0
            lateTimingSamples += 1
            if lateTimingSamples >= 3 {
                targetDepthBlocks = min(4, targetDepthBlocks + 1)
                lateTimingSamples = 0
            }
        } else {
            lateTimingSamples = 0
            stableTimingSamples += 1
            if stableTimingSamples >= 32 {
                targetDepthBlocks = max(1, targetDepthBlocks - 1)
                stableTimingSamples = 0
            }
        }
        return targetDepthBlocks
    }
}
