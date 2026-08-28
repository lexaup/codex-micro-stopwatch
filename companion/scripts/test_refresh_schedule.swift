import Foundation

@main
enum RefreshScheduleExecutableTests {
    static func main() {
        precondition(defaultRefreshInterval == 60)
        precondition(defaultRefreshInterval < 180)
        precondition(nextRefreshDelay(
            configuredInterval: 1_800,
            resetInSeconds: 7_200
        ) == 1_800)
        precondition(nextRefreshDelay(
            configuredInterval: 1_800,
            resetInSeconds: 299
        ) == 300)
        precondition(nextRefreshDelay(
            configuredInterval: 1_800,
            resetInSeconds: 0
        ) == 1_800)
        print("refresh-schedule=PASS interval=60 reset-boundary=PASS")
    }
}
