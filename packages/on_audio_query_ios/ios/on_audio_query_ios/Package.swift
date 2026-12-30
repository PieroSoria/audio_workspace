// swift-tools-version: 5.9
// The swift-tools-version declares the minimum version of Swift required to build this package.

import PackageDescription

let package = Package(
    name: "on_audio_query_ios",
    platforms: [
        .iOS("15.0")
    ],
    products: [
        .library(name: "on-audio-query-ios", targets: ["on_audio_query_ios"])
    ],
    dependencies: [],
    targets: [
        .target(
            name: "on_audio_query_ios",
            dependencies: [],
            path: "Sources/on_audio_query_ios"
        )
    ]
)
