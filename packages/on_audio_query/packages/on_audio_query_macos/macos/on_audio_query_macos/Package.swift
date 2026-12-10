// swift-tools-version: 5.9
// The swift-tools-version declares the minimum version of Swift required to build this package.

import PackageDescription

let package = Package(
    name: "on_audio_query_macos",
    platforms: [
        .macOS("12.0")
    ],
    products: [
        .library(name: "on-audio-query-macos", targets: ["on_audio_query_macos"])
    ],
    dependencies: [],
    targets: [
        .target(
            name: "on_audio_query_macos",
            dependencies: [],
            path: "Sources/on_audio_query_macos",
            linkerSettings: [
                .linkedFramework("AVFoundation"),
                .linkedFramework("CoreMedia")
            ]
        )
    ]
)
