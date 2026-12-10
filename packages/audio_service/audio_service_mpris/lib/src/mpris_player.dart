import 'package:dbus/dbus.dart';

/// Callbacks invoked when Linux desktop media controls / hotkeys are triggered.
class MprisCallbacks {
  final Future<void> Function()? onPlay;
  final Future<void> Function()? onPause;
  final Future<void> Function()? onPlayPause;
  final Future<void> Function()? onStop;
  final Future<void> Function()? onSkipToNext;
  final Future<void> Function()? onSkipToPrevious;
  final Future<void> Function(Duration position)? onSeek;

  MprisCallbacks({
    this.onPlay,
    this.onPause,
    this.onPlayPause,
    this.onStop,
    this.onSkipToNext,
    this.onSkipToPrevious,
    this.onSeek,
  });
}

/// DBus Object implementing the `org.mpris.MediaPlayer2` and `org.mpris.MediaPlayer2.Player` interfaces.
class MprisMediaPlayerObject extends DBusObject {
  final String identityName;
  MprisCallbacks callbacks;

  String _playbackStatus = 'Stopped';
  Map<String, DBusValue> _metadata = {};
  int _positionUs = 0;
  double _rate = 1.0;

  bool _canControl = true;
  bool _canPlay = true;
  bool _canPause = true;
  bool _canGoNext = true;
  bool _canGoPrevious = true;
  bool _canSeek = true;

  MprisMediaPlayerObject({
    required this.identityName,
    required this.callbacks,
  }) : super(DBusObjectPath('/org/mpris/MediaPlayer2'));

  void updateCallbacks(MprisCallbacks newCallbacks) {
    callbacks = newCallbacks;
  }

  void updatePlaybackState({
    required String playbackStatus, // 'Playing', 'Paused', 'Stopped'
    required int positionUs,
    required double rate,
    required bool canPlay,
    required bool canPause,
    required bool canGoNext,
    required bool canGoPrevious,
    required bool canSeek,
  }) {
    final changedProps = <String, DBusValue>{};

    if (_playbackStatus != playbackStatus) {
      _playbackStatus = playbackStatus;
      changedProps['PlaybackStatus'] = DBusString(_playbackStatus);
    }
    if (_positionUs != positionUs) {
      _positionUs = positionUs;
    }
    if (_rate != rate) {
      _rate = rate;
      changedProps['Rate'] = DBusDouble(_rate);
    }
    if (_canPlay != canPlay) {
      _canPlay = canPlay;
      changedProps['CanPlay'] = DBusBoolean(_canPlay);
    }
    if (_canPause != canPause) {
      _canPause = canPause;
      changedProps['CanPause'] = DBusBoolean(_canPause);
    }
    if (_canGoNext != canGoNext) {
      _canGoNext = canGoNext;
      changedProps['CanGoNext'] = DBusBoolean(_canGoNext);
    }
    if (_canGoPrevious != canGoPrevious) {
      _canGoPrevious = canGoPrevious;
      changedProps['CanGoPrevious'] = DBusBoolean(_canGoPrevious);
    }
    if (_canSeek != canSeek) {
      _canSeek = canSeek;
      changedProps['CanSeek'] = DBusBoolean(_canSeek);
    }

    if (changedProps.isNotEmpty) {
      emitPropertiesChanged('org.mpris.MediaPlayer2.Player', changedProperties: changedProps);
    }
  }

  void updateMetadata({
    required String id,
    required String title,
    required String artist,
    required String album,
    required String artUrl,
    required int durationUs,
  }) {
    final Map<String, DBusValue> metaMap = {
      'mpris:trackid': DBusObjectPath('/org/mpris/MediaPlayer2/Track/$id'),
      if (title.isNotEmpty) 'xesam:title': DBusString(title),
      if (artist.isNotEmpty) 'xesam:artist': DBusArray.string([artist]),
      if (album.isNotEmpty) 'xesam:album': DBusString(album),
      if (artUrl.isNotEmpty) 'mpris:artUrl': DBusString(artUrl),
      if (durationUs > 0) 'mpris:length': DBusInt64(durationUs),
    };

    _metadata = metaMap;
    emitPropertiesChanged('org.mpris.MediaPlayer2.Player', changedProperties: {
      'Metadata': DBusDict.stringVariant(_metadata),
    });
  }

  @override
  List<DBusIntrospectInterface> introspect() {
    return [
      DBusIntrospectInterface(
        'org.mpris.MediaPlayer2',
        properties: [
          DBusIntrospectProperty('CanQuit', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanRaise', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('HasTrackList', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('Identity', DBusSignature('s'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('SupportedUriSchemes', DBusSignature('as'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('SupportedMimeTypes', DBusSignature('as'), access: DBusPropertyAccess.read),
        ],
        methods: [
          DBusIntrospectMethod('Quit'),
          DBusIntrospectMethod('Raise'),
        ],
      ),
      DBusIntrospectInterface(
        'org.mpris.MediaPlayer2.Player',
        properties: [
          DBusIntrospectProperty('PlaybackStatus', DBusSignature('s'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('LoopStatus', DBusSignature('s'), access: DBusPropertyAccess.readwrite),
          DBusIntrospectProperty('Rate', DBusSignature('d'), access: DBusPropertyAccess.readwrite),
          DBusIntrospectProperty('Shuffle', DBusSignature('b'), access: DBusPropertyAccess.readwrite),
          DBusIntrospectProperty('Metadata', DBusSignature('a{sv}'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('Volume', DBusSignature('d'), access: DBusPropertyAccess.readwrite),
          DBusIntrospectProperty('Position', DBusSignature('x'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('MinimumRate', DBusSignature('d'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('MaximumRate', DBusSignature('d'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanGoNext', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanGoPrevious', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanPlay', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanPause', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanSeek', DBusSignature('b'), access: DBusPropertyAccess.read),
          DBusIntrospectProperty('CanControl', DBusSignature('b'), access: DBusPropertyAccess.read),
        ],
        methods: [
          DBusIntrospectMethod('Next'),
          DBusIntrospectMethod('Previous'),
          DBusIntrospectMethod('Pause'),
          DBusIntrospectMethod('PlayPause'),
          DBusIntrospectMethod('Stop'),
          DBusIntrospectMethod('Play'),
          DBusIntrospectMethod('Seek', args: [DBusIntrospectArgument(DBusSignature('x'), DBusArgumentDirection.in_)]),
          DBusIntrospectMethod('SetPosition', args: [
            DBusIntrospectArgument(DBusSignature('o'), DBusArgumentDirection.in_),
            DBusIntrospectArgument(DBusSignature('x'), DBusArgumentDirection.in_)
          ]),
          DBusIntrospectMethod('OpenUri', args: [DBusIntrospectArgument(DBusSignature('s'), DBusArgumentDirection.in_)]),
        ],
        signals: [
          DBusIntrospectSignal('Seeked', args: [DBusIntrospectArgument(DBusSignature('x'), DBusArgumentDirection.out)]),
        ],
      ),
    ];
  }

  @override
  Future<DBusMethodResponse> handleMethodCall(DBusMethodCall methodCall) async {
    if (methodCall.interface == 'org.mpris.MediaPlayer2') {
      if (methodCall.name == 'Quit') {
        callbacks.onStop?.call();
        return DBusMethodSuccessResponse();
      } else if (methodCall.name == 'Raise') {
        return DBusMethodSuccessResponse();
      }
    } else if (methodCall.interface == 'org.mpris.MediaPlayer2.Player') {
      switch (methodCall.name) {
        case 'Play':
          callbacks.onPlay?.call();
          return DBusMethodSuccessResponse();
        case 'Pause':
          callbacks.onPause?.call();
          return DBusMethodSuccessResponse();
        case 'PlayPause':
          callbacks.onPlayPause?.call();
          return DBusMethodSuccessResponse();
        case 'Stop':
          callbacks.onStop?.call();
          return DBusMethodSuccessResponse();
        case 'Next':
          callbacks.onSkipToNext?.call();
          return DBusMethodSuccessResponse();
        case 'Previous':
          callbacks.onSkipToPrevious?.call();
          return DBusMethodSuccessResponse();
        case 'Seek':
          final offsetUs = methodCall.values.first as DBusInt64;
          final targetPosition = Duration(microseconds: _positionUs + offsetUs.value);
          callbacks.onSeek?.call(targetPosition);
          return DBusMethodSuccessResponse();
        case 'SetPosition':
          final posUs = methodCall.values[1] as DBusInt64;
          callbacks.onSeek?.call(Duration(microseconds: posUs.value));
          return DBusMethodSuccessResponse();
        case 'OpenUri':
          return DBusMethodSuccessResponse();
      }
    }
    return DBusMethodErrorResponse.unknownMethod();
  }

  @override
  Future<DBusMethodResponse> getProperty(String interface, String property) async {
    if (interface == 'org.mpris.MediaPlayer2') {
      switch (property) {
        case 'CanQuit':
          return DBusMethodSuccessResponse([DBusBoolean(true)]);
        case 'CanRaise':
          return DBusMethodSuccessResponse([DBusBoolean(false)]);
        case 'HasTrackList':
          return DBusMethodSuccessResponse([DBusBoolean(false)]);
        case 'Identity':
          return DBusMethodSuccessResponse([DBusString(identityName)]);
        case 'SupportedUriSchemes':
          return DBusMethodSuccessResponse([DBusArray.string([])]);
        case 'SupportedMimeTypes':
          return DBusMethodSuccessResponse([DBusArray.string([])]);
      }
    } else if (interface == 'org.mpris.MediaPlayer2.Player') {
      switch (property) {
        case 'PlaybackStatus':
          return DBusMethodSuccessResponse([DBusString(_playbackStatus)]);
        case 'LoopStatus':
          return DBusMethodSuccessResponse([DBusString('None')]);
        case 'Rate':
          return DBusMethodSuccessResponse([DBusDouble(_rate)]);
        case 'Shuffle':
          return DBusMethodSuccessResponse([DBusBoolean(false)]);
        case 'Metadata':
          return DBusMethodSuccessResponse([DBusDict.stringVariant(_metadata)]);
        case 'Volume':
          return DBusMethodSuccessResponse([DBusDouble(1.0)]);
        case 'Position':
          return DBusMethodSuccessResponse([DBusInt64(_positionUs)]);
        case 'MinimumRate':
          return DBusMethodSuccessResponse([DBusDouble(1.0)]);
        case 'MaximumRate':
          return DBusMethodSuccessResponse([DBusDouble(1.0)]);
        case 'CanGoNext':
          return DBusMethodSuccessResponse([DBusBoolean(_canGoNext)]);
        case 'CanGoPrevious':
          return DBusMethodSuccessResponse([DBusBoolean(_canGoPrevious)]);
        case 'CanPlay':
          return DBusMethodSuccessResponse([DBusBoolean(_canPlay)]);
        case 'CanPause':
          return DBusMethodSuccessResponse([DBusBoolean(_canPause)]);
        case 'CanSeek':
          return DBusMethodSuccessResponse([DBusBoolean(_canSeek)]);
        case 'CanControl':
          return DBusMethodSuccessResponse([DBusBoolean(_canControl)]);
      }
    }
    return DBusMethodErrorResponse.unknownProperty();
  }

  @override
  Future<DBusMethodResponse> setProperty(String interface, String property, DBusValue value) async {
    return DBusMethodErrorResponse.propertyReadOnly();
  }
}
