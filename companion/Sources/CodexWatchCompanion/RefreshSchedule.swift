import Foundation

let defaultRefreshInterval: TimeInterval = 60

func nextRefreshDelay(
    configuredInterval: TimeInterval,
    resetInSeconds: Int
) -> TimeInterval {
    guard resetInSeconds > 0 else { return configuredInterval }
    return min(configuredInterval, TimeInterval(resetInSeconds) + 1)
}
