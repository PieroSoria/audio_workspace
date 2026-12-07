/*
=============



=============
Plugin/Id: on_audio_query#0
Homepage: https://github.com/PieroSoria/audio_workspace/tree/main/on_audio_query
Homepage(Web): https://github.com/PieroSoria/audio_workspace/tree/main/on_audio_query/on_audio_query_web
Pub: https://pub.dev/packages/on_audio_query
License: https://github.com/PieroSoria/audio_workspace/tree/main/on_audio_query/blob/main/on_audio_query/LICENSE

=============
*/

import 'package:material_ui/material_ui.dart';

void main() {
  runApp(
    const MaterialApp(
      home: MyApp(),
    ),
  );
}

class MyApp extends StatelessWidget {
  const MyApp({super.key});
  @override
  Widget build(BuildContext context) {
    return const Scaffold(
      body: Center(
        child: Text("Just a random text."),
      ),
    );
  }
}
