// swift-tools-version: 5.10

import PackageDescription

let commandLineToolsFrameworks =
    "/Library/Developer/CommandLineTools/Library/Developer/Frameworks"
let commandLineToolsDeveloperLibraries =
    "/Library/Developer/CommandLineTools/Library/Developer/usr/lib"

let package = Package(
    name: "CodexWatchCompanion",
    platforms: [.macOS(.v13)],
    products: [
        .executable(name: "codex-watch-companion", targets: ["CodexWatchCompanion"]),
    ],
    targets: [
        .executableTarget(name: "CodexWatchCompanion"),
        .testTarget(
            name: "CodexWatchCompanionTests",
            dependencies: ["CodexWatchCompanion"],
            swiftSettings: [
                .unsafeFlags(["-F", commandLineToolsFrameworks]),
            ],
            linkerSettings: [
                .unsafeFlags([
                    "-F", commandLineToolsFrameworks,
                    "-framework", "Testing",
                    "-Xlinker", "-rpath",
                    "-Xlinker", commandLineToolsFrameworks,
                    "-Xlinker", "-rpath",
                    "-Xlinker", commandLineToolsDeveloperLibraries,
                ]),
            ]
        ),
    ]
)
