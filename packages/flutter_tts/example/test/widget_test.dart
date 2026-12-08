// Widget tests for the flutter_tts example app.
//
// `flutter_tts` talks to the platform over the "flutter_tts" method channel,
// which isn't available in widget tests, so the channel is mocked with
// deterministic voices/languages data.

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_tts_example/main.dart';

const MethodChannel _ttsChannel = MethodChannel('flutter_tts');

/// Records every call the example makes to the platform implementation.
final List<MethodCall> _platformCalls = <MethodCall>[];

Future<Object?> _handleMethodCall(MethodCall call) async {
  _platformCalls.add(call);
  switch (call.method) {
    case 'getLanguages':
      return <String>['en-US'];
    case 'getVoices':
      return <Map<String, String>>[
        <String, String>{'name': 'Test Voice', 'locale': 'en-US'},
      ];
    case 'getDefaultVoice':
      return <String, String>{'name': 'Test Voice', 'locale': 'en-US'};
    case 'getMaxSpeechInputLength':
      return 4000;
    default:
      // Every other method used by the example (setVolume, setSpeechRate,
      // setPitch, awaitSpeakCompletion, speak, stop, pause, ...) answers 1.
      return 1;
  }
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  setUp(() {
    _platformCalls.clear();
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(_ttsChannel, _handleMethodCall);
  });

  testWidgets('renders the text to speech controls', (
    WidgetTester tester,
  ) async {
    await tester.pumpWidget(const MyApp());
    await tester.pumpAndSettle();

    expect(find.text('Flutter TTS'), findsOneWidget);
    expect(find.byType(TextField), findsOneWidget);
    expect(find.text('PLAY'), findsOneWidget);
    expect(find.text('STOP'), findsOneWidget);
    expect(find.text('PAUSE'), findsOneWidget);
    expect(find.byType(Slider), findsNWidgets(3));

    // Voices and languages are populated from the platform channel.
    expect(find.text('Test Voice (en-US)'), findsWidgets);
    expect(find.text('en-US'), findsWidgets);
    expect(
      _platformCalls.map((MethodCall call) => call.method),
      containsAll(<String>['awaitSpeakCompletion', 'getVoices', 'getLanguages']),
    );
  });

  testWidgets('speaks the text typed by the user', (WidgetTester tester) async {
    await tester.pumpWidget(const MyApp());
    await tester.pumpAndSettle();

    await tester.enterText(find.byType(TextField), 'Hola mundo');
    await tester.pump();

    await tester.tap(find.byIcon(Icons.play_arrow));
    await tester.pumpAndSettle();

    final MethodCall speakCall = _platformCalls.firstWhere(
      (MethodCall call) => call.method == 'speak',
    );
    expect(speakCall.arguments, 'Hola mundo');
    expect(
      _platformCalls.map((MethodCall call) => call.method),
      containsAll(<String>['setVolume', 'setSpeechRate', 'setPitch', 'speak']),
    );
  });
}
