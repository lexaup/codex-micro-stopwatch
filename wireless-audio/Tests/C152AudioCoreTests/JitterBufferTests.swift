import Testing
@testable import C152AudioCore

@Suite struct JitterBufferTests {
    private let block10 = Array(repeating: Int16(10), count: 480)
    private let block12 = Array(repeating: Int16(12), count: 480)

    @Test func reordersAndConcealsOneMissingTenMillisecondBlock() throws {
        var buffer = JitterBuffer()
        let first = buffer.push(sequence: 10, samples: block10,
                                arrivalMilliseconds: 0)
        let third = buffer.push(sequence: 12, samples: block12,
                                arrivalMilliseconds: 22)

        #expect(first == .accepted)
        #expect(third == .accepted)

        let output10 = buffer.readBlock(nowMilliseconds: 20)
        let output11 = buffer.readBlock(nowMilliseconds: 30)
        let output12 = buffer.readBlock(nowMilliseconds: 40)

        #expect(output10.sequence == 10)
        #expect(output10.samples == block10)
        #expect(!output10.concealed)
        #expect(output11.sequence == 11)
        #expect(output11.samples == Array(repeating: 0, count: 480))
        #expect(output11.concealed)
        #expect(output12.sequence == 12)
        #expect(output12.samples == block12)
        #expect(!output12.concealed)
    }

    @Test func rejectsDuplicateLateAndInvalidBlocks() throws {
        var buffer = JitterBuffer()
        let samples = Array(repeating: Int16(1), count: 480)
        #expect(buffer.push(sequence: 20, samples: samples,
                            arrivalMilliseconds: 0) == .accepted)
        #expect(buffer.push(sequence: 20, samples: samples,
                            arrivalMilliseconds: 1) == .duplicate)
        _ = buffer.readBlock(nowMilliseconds: 20)
        #expect(buffer.push(sequence: 19, samples: samples,
                            arrivalMilliseconds: 21) == .late)
        #expect(buffer.push(sequence: 21, samples: [1, 2],
                            arrivalMilliseconds: 22) == .invalidSampleCount)
    }

    @Test func emptyUnderflowDoesNotMakeTheNextPacketPermanentlyLate() throws {
        var buffer = JitterBuffer()
        let samples = Array(repeating: Int16(27), count: 480)
        #expect(buffer.push(sequence: 40, samples: samples,
                            arrivalMilliseconds: 0) == .accepted)
        #expect(buffer.readBlock(nowMilliseconds: 10).sequence == 40)

        let underflow = buffer.readBlock(nowMilliseconds: 20)
        #expect(underflow.sequence == 41)
        #expect(underflow.concealed)

        #expect(buffer.push(sequence: 41, samples: samples,
                            arrivalMilliseconds: 21) == .accepted)
        let recovered = buffer.readBlock(nowMilliseconds: 30)
        #expect(recovered.sequence == 41)
        #expect(recovered.samples == samples)
        #expect(!recovered.concealed)
    }

    @Test func targetDepthStaysWithinTenToFortyMilliseconds() throws {
        var buffer = JitterBuffer()
        #expect(buffer.targetDepthBlocks == 2)
        for sequence in 1...40 {
            _ = buffer.noteTimingSample(wasLate: false)
            _ = buffer.push(sequence: UInt32(sequence), samples: block10,
                            arrivalMilliseconds: Int64(sequence * 10))
        }
        #expect(buffer.targetDepthBlocks == 1)

        for _ in 0..<3 {
            _ = buffer.noteTimingSample(wasLate: true)
        }
        #expect(buffer.targetDepthBlocks == 2)
        for _ in 0..<12 {
            _ = buffer.noteTimingSample(wasLate: true)
        }
        #expect(buffer.targetDepthBlocks == 4)
    }
}
