import Foundation

/// Minimal logger used by the plugin.
///
/// It replaces the previous SwiftyBeaver dependency so that the plugin has no
/// third-party native dependencies and can be built with Swift Package Manager.
class Log {
    private init() {}

    enum Level: Int {
        case verbose = 2
        case debug = 3
        case info = 4
        case warning = 5
        case error = 6
    }

    private static var minLevel: Level = .warning

    static let type = Log.self

    static func setLogLevel(level: Level) {
        minLevel = level
    }

    static func setLogLevel(dartLevel: Int) {
        minLevel = Level(rawValue: dartLevel) ?? .warning
    }

    static func verbose(_ message: @autoclosure () -> Any) {
        write(.verbose, message())
    }

    static func debug(_ message: @autoclosure () -> Any) {
        write(.debug, message())
    }

    static func info(_ message: @autoclosure () -> Any) {
        write(.info, message())
    }

    static func warning(_ message: @autoclosure () -> Any) {
        write(.warning, message())
    }

    static func error(_ message: @autoclosure () -> Any) {
        write(.error, message())
    }

    private static func write(_ level: Level, _ message: Any) {
        guard level.rawValue >= minLevel.rawValue else { return }
        NSLog("[on_audio_query_ios] %@: %@", tag(for: level), String(describing: message))
    }

    private static func tag(for level: Level) -> String {
        switch level {
        case .verbose:
            return "VERBOSE"
        case .debug:
            return "DEBUG"
        case .info:
            return "INFO"
        case .warning:
            return "WARNING"
        case .error:
            return "ERROR"
        }
    }
}
