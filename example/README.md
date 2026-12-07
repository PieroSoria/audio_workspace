# audio_work example

This Flutter app demonstrates the unified package from the repository root.
It configures `audio_session`, plays a bundled sample through `just_audio` and
`audio_service`, queries device songs with `on_audio_query`, and extracts a
waveform using `just_waveform`.

Run it from the repository root after connecting an Android or iOS device:

```powershell
cd example
flutter run
```

The song query asks for media-library permission. Waveform extraction is
available on the Android and iOS targets generated for this example.
