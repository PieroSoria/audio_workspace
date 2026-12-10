import 'package:audio_work/audio_work.dart';
import 'package:audio_work_example/main.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  testWidgets('Example app builds', (tester) async {
    await AudioService.init<ExampleAudioHandler>(
      builder: () => _TestHandler(),
      config: const AudioServiceConfig(),
    );
    await tester.pumpWidget(AudioWorkExample(handler: _TestHandler()));
    expect(find.byType(AudioWorkExample), findsOneWidget);
  });
}

class _TestHandler extends ExampleAudioHandler {
  _TestHandler() : super(AudioPlayer());
}
