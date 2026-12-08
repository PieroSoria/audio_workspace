# flutter_tts example

Demo app for the `flutter_tts` plugin: text-to-speech controls (play, stop and
pause), engine/voice/language selectors, volume/pitch/rate sliders and
"synthesize to file" on Android and iOS.

The example always consumes the plugin from the parent directory
(`flutter_tts: path: ../`), so no extra setup is needed.

## Running

```powershell
cd example
flutter pub get
flutter run -d windows    # or chrome, macos, <device-id>
```

## Platform notes

- **Windows:** the plugin uses C++/WinRT, so `nuget.exe` must be on `PATH`
  (for example from
  <https://dist.nuget.org/win-x86-commandline/latest/nuget.exe>) before running
  `flutter build windows` or `flutter run -d windows`.
- **iOS/macOS:** dependencies are managed with Swift Package Manager
  (`ios/flutter_tts/Package.swift` and `macos/flutter_tts/Package.swift`), so
  CocoaPods is not required.

## Tests

```powershell
flutter test
```

`test/widget_test.dart` mocks the `flutter_tts` method channel, so the widget
tests run without a real text-to-speech engine.

