import Testing
@testable import CodexWatchCompanion

@Test func defaultRefreshArrivesBeforeFirmwareStaleDeadline() {
    #expect(defaultRefreshInterval == 60)
    #expect(defaultRefreshInterval < 180)
}

@Test func normalRefreshUsesConfiguredInterval() {
    #expect(
        nextRefreshDelay(configuredInterval: 1_800, resetInSeconds: 7_200) == 1_800
    )
}

@Test func resetBoundaryRefreshesBeforeThirtyMinutes() {
    #expect(
        nextRefreshDelay(configuredInterval: 1_800, resetInSeconds: 299) == 300
    )
}

@Test func expiredResetDoesNotCreateBusyLoop() {
    #expect(
        nextRefreshDelay(configuredInterval: 1_800, resetInSeconds: 0) == 1_800
    )
}
