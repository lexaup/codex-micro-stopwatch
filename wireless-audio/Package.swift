// swift-tools-version: 5.10

import PackageDescription

let commandLineToolsFrameworks =
    "/Library/Developer/CommandLineTools/Library/Developer/Frameworks"
let commandLineToolsDeveloperLibraries =
    "/Library/Developer/CommandLineTools/Library/Developer/usr/lib"

let package = Package(
    name: "C152WirelessAudio",
    platforms: [.macOS(.v14)],
    products: [
        .library(name: "C152AudioCore", targets: ["C152AudioCore"]),
        .executable(name: "c152-audio-bridge", targets: ["C152AudioBridge"]),
    ],
    targets: [
        .target(name: "C152AudioCore"),
        .executableTarget(
            name: "C152AudioBridge",
            dependencies: ["C152AudioCore"],
            linkerSettings: [
                .linkedFramework("AppKit"),
                .linkedFramework("ApplicationServices"),
                .linkedFramework("CoreAudio"),
                .linkedFramework("Network"),
            ]
        ),
        .testTarget(
            name: "C152AudioCoreTests",
            dependencies: ["C152AudioCore"],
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
        .testTarget(
            name: "C152AudioBridgeTests",
            dependencies: ["C152AudioBridge", "C152AudioCore"],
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
