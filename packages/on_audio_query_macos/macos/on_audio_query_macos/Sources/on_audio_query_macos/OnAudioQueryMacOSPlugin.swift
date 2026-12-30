import AVFoundation
import CoreMedia
import FlutterMacOS
import Foundation

/// Native macOS implementation of `on_audio_query`.
///
/// The plugin has no equivalent of Android's MediaStore, so it walks the user's
/// Music libraries, keeps only known audio extensions and enriches every file
/// with metadata read through AVFoundation. Ids are stable hashes of the file
/// path (and of album/artist/genre names) so they can be stored by the app and
/// reused across calls.
public class OnAudioQueryMacOSPlugin: NSObject, FlutterPlugin {
  private static let channelName = "com.lucasjosino.on_audio_query"
  private static let audioExtensions: Set<String> = [
    "mp3", "m4a", "m4b", "m4p", "aac", "flac", "wav", "ogg", "oga", "opus",
    "wma", "aiff", "aif", "alac", "ape", "wv", "mka", "amr", "ac3", "dts",
    "tta", "dsf", "dff", "mpc", "spx", "3gp",
  ]

  private struct ScannedFile {
    let url: URL
    let fileName: String
    let displayName: String
    let fileExtension: String
    let size: Int64
    let dateModified: Int64
    let dateAdded: Int64
  }

  private struct AudioMetadata {
    var title = ""
    var artist = ""
    var album = ""
    var albumArtist = ""
    var genre = ""
    var composer = ""
    var track = 0
    var durationMs: Int64 = 0
  }

  private struct SongEntry {
    let file: ScannedFile
    let metadata: AudioMetadata
    let id: Int
    let albumId: Int?
    let artistId: Int?
    let genreId: Int?
    let title: String
    let artist: String
    let album: String
    let genre: String
  }

  private struct Playlist {
    var id: Int
    var name: String
    var author: String
    var description: String
    var dateAdded: Int64
    var dateModified: Int64
    var audioIds: [Int]
  }

  private var entries: [SongEntry] = []
  private var idToPath: [Int: String] = [:]
  private var loaded = false
  private var loadedAt = Date.distantPast
  private var playlists: [Playlist] = []
  private var nextPlaylistId = 1

  public static func register(with registrar: FlutterPluginRegistrar) {
    let channel = FlutterMethodChannel(
      name: channelName,
      binaryMessenger: registrar.messenger
    )
    let instance = OnAudioQueryMacOSPlugin()
    instance.loadPlaylists()
    registrar.addMethodCallDelegate(instance, channel: channel)
  }

  public func handle(_ call: FlutterMethodCall, result: @escaping FlutterResult) {
    let args = (call.arguments as? [String: Any]) ?? [:]

    switch call.method {
    case "setLogConfig":
      result(true)
    case "permissionsStatus", "permissionsRequest":
      result(true)
    case "querySongs":
      let path = args["path"] as? String
      let songs: [SongEntry]
      if let path = path, !path.isEmpty {
        songs = scanFolder(URL(fileURLWithPath: path, isDirectory: true))
      } else {
        songs = ensureLibrary()
      }
      result(sortedSongs(songs, args: args).map(songMap))
    case "queryFromFolder":
      guard let path = args["path"] as? String, !path.isEmpty else {
        result([])
        return
      }
      let songs = scanFolder(URL(fileURLWithPath: path, isDirectory: true))
      result(sortedSongs(songs, args: args).map(songMap))
    case "queryAlbums":
      result(sortDatabaseMaps(albumMaps(), args: args,
                               stringKeys: [0: "album", 1: "artist"],
                               intKey: "numsongs"))
    case "queryArtists":
      result(sortDatabaseMaps(artistMaps(), args: args,
                               stringKeys: [0: "artist"],
                               intKey: "number_of_tracks",
                               intKeys: [1: "number_of_tracks", 2: "number_of_albums"]))
    case "queryGenres":
      result(sortDatabaseMaps(genreMaps(), args: args,
                               stringKeys: [0: "name"],
                               intKey: "num_of_songs"))
    case "queryPlaylists":
      result(sortPlaylistMaps(playlistMaps(), args: args))
    case "queryAudiosFrom":
      result(queryAudiosFrom(args).map(songMap))
    case "queryWithFilters":
      result(queryWithFilters(args))
    case "queryArtwork":
      let type = args["type"] as? Int ?? 0
      let id = args["id"] as? Int ?? 0
      result(queryArtwork(type: type, id: id))
    case "queryAllPath":
      result(musicRoots().map { $0.path })
    case "queryDeviceInfo":
      let process = ProcessInfo.processInfo
      result([
        "device_model": process.hostName,
        "device_sys_type": "macOS",
        "device_sys_version": process.operatingSystemVersion.majorVersion,
      ])
    case "scan":
      loaded = false
      result(true)
    case "createPlaylist":
      result(createPlaylist(args))
    case "removePlaylist":
      result(removePlaylist(args))
    case "renamePlaylist":
      result(renamePlaylist(args))
    case "addToPlaylist":
      result(addToPlaylist(args))
    case "removeFromPlaylist":
      result(removeFromPlaylist(args))
    case "moveItemTo":
      result(moveItemTo(args))
    default:
      result(FlutterMethodNotImplemented)
    }
  }

  // MARK: - Library

  private func musicRoots() -> [URL] {
    let manager = FileManager.default
    var roots: [URL] = []
    var seen = Set<String>()

    func add(_ url: URL?) {
      guard let url = url else { return }
      var isDirectory: ObjCBool = false
      guard manager.fileExists(atPath: url.path, isDirectory: &isDirectory),
            isDirectory.boolValue else { return }
      let path = url.standardizedFileURL.path
      if seen.insert(path).inserted {
        roots.append(url)
      }
    }

    add(manager.urls(for: .musicDirectory, in: .userDomainMask).first)
    add(URL(fileURLWithPath: "/Users/Shared/Music", isDirectory: true))

    return roots
  }

  private func ensureLibrary() -> [SongEntry] {
    if loaded && Date().timeIntervalSince(loadedAt) < 60 {
      return entries
    }

    var scanned: [SongEntry] = []
    for root in musicRoots() {
      scanned.append(contentsOf: scanFolder(root))
    }

    entries = []
    idToPath = [:]
    var seen = Set<Int>()
    for entry in scanned where seen.insert(entry.id).inserted {
      entries.append(entry)
      idToPath[entry.id] = entry.file.url.path
    }
    loaded = true
    loadedAt = Date()
    return entries
  }

  private func scanFolder(_ root: URL) -> [SongEntry] {
    let manager = FileManager.default
    let keys: [URLResourceKey] = [
      .isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey,
      .creationDateKey, .contentModificationDateKey,
    ]
    guard let enumerator = manager.enumerator(
      at: root,
      includingPropertiesForKeys: keys,
      options: [.skipsHiddenFiles, .skipsPackageDescendants]
    ) else {
      return []
    }

    var files: [ScannedFile] = []
    for case let url as URL in enumerator {
      let fileExtension = url.pathExtension.lowercased()
      guard Self.audioExtensions.contains(fileExtension) else { continue }
      guard let values = try? url.resourceValues(forKeys: Set(keys)) else {
        continue
      }
      if values.isSymbolicLink == true || values.isRegularFile == false {
        continue
      }
      let created = Int64(values.creationDate?.timeIntervalSince1970 ?? 0)
      let modified = Int64(values.contentModificationDate?.timeIntervalSince1970 ?? 0)
      files.append(
        ScannedFile(
          url: url,
          fileName: url.lastPathComponent,
          displayName: url.deletingPathExtension().lastPathComponent,
          fileExtension: fileExtension,
          size: Int64(values.fileSize ?? 0),
          dateModified: modified,
          dateAdded: created == 0 ? modified : created
        )
      )
    }

    files.sort { $0.url.path.lowercased() < $1.url.path.lowercased() }
    return files.map(makeEntry)
  }

  private func makeEntry(_ file: ScannedFile) -> SongEntry {
    let metadata = readMetadata(file.url)

    var title = metadata.title
    var artist = metadata.artist
    if title.isEmpty || artist.isEmpty {
      let parts = file.displayName.components(separatedBy: " - ")
      if parts.count >= 2, !parts[0].isEmpty {
        if artist.isEmpty { artist = parts[0].trimmingCharacters(in: .whitespaces) }
        if title.isEmpty {
          title = parts.dropFirst().joined(separator: " - ")
            .trimmingCharacters(in: .whitespaces)
        }
      }
      if title.isEmpty { title = file.displayName }
    }

    let album = metadata.album
    let albumArtist = metadata.albumArtist.isEmpty ? artist : metadata.albumArtist

    return SongEntry(
      file: file,
      metadata: metadata,
      id: stableId(file.url.path),
      albumId: album.isEmpty ? nil : stableId("album\u{1F}\(album)\u{1F}\(albumArtist)"),
      artistId: artist.isEmpty ? nil : stableId("artist\u{1F}\(artist)"),
      genreId: metadata.genre.isEmpty ? nil : stableId("genre\u{1F}\(metadata.genre)"),
      title: title,
      artist: artist,
      album: album,
      genre: metadata.genre
    )
  }

  private func readMetadata(_ url: URL) -> AudioMetadata {
    var metadata = AudioMetadata()
    let asset = AVURLAsset(url: url)
    let items = asset.commonMetadata

    metadata.title = firstValue(items, key: AVMetadataKey.commonKeyTitle) ?? ""
    metadata.artist = firstValue(items, key: AVMetadataKey.commonKeyArtist) ?? ""
    metadata.album = firstValue(items, key: AVMetadataKey.commonKeyAlbumName) ?? ""
    metadata.composer = firstValue(items, key: AVMetadataKey.commonKeyCreator) ?? ""
    metadata.genre = firstValue(items, identifierContains: "genre") ?? ""

    if let rawTrack = firstValue(items, identifierContains: "track") {
      let head = rawTrack.split(separator: "/").first ?? Substring(rawTrack)
      metadata.track = Int(head.trimmingCharacters(in: .whitespaces)) ?? 0
    }

    let seconds = CMTimeGetSeconds(asset.duration)
    if seconds.isFinite && seconds > 0 {
      metadata.durationMs = Int64(seconds * 1000)
    }

    return metadata
  }

  private func firstValue(_ items: [AVMetadataItem],
                          key: AVMetadataKey) -> String? {
    for item in items where item.commonKey == key {
      if let value = item.stringValue, !value.isEmpty {
        return value.trimmingCharacters(in: .whitespacesAndNewlines)
      }
    }
    return nil
  }

  private func firstValue(_ items: [AVMetadataItem],
                          identifierContains needle: String) -> String? {
    for item in items {
      guard let identifier = item.identifier?.rawValue.lowercased(),
            identifier.contains(needle) else { continue }
      if let value = item.stringValue, !value.isEmpty {
        return value.trimmingCharacters(in: .whitespacesAndNewlines)
      }
      if let number = item.numberValue {
        return number.stringValue
      }
    }
    return nil
  }

  // MARK: - Serialization

  private func songMap(_ entry: SongEntry) -> [String: Any] {
    [
      "_id": entry.id,
      "_data": entry.file.url.path,
      "_uri": entry.file.url.path,
      "_display_name": entry.file.fileName,
      "_display_name_wo_ext": entry.file.displayName,
      "_size": entry.file.size,
      "album": entry.album.isEmpty ? NSNull() : entry.album,
      "album_id": entry.albumId ?? NSNull(),
      "artist": entry.artist.isEmpty ? NSNull() : entry.artist,
      "artist_id": entry.artistId ?? NSNull(),
      "genre": entry.genre.isEmpty ? NSNull() : entry.genre,
      "genre_id": entry.genreId ?? NSNull(),
      "bookmark": NSNull(),
      "composer": entry.metadata.composer.isEmpty
        ? NSNull() : entry.metadata.composer,
      "date_added": entry.file.dateAdded,
      "date_modified": entry.file.dateModified,
      "duration": entry.metadata.durationMs,
      "title": entry.title,
      "track": entry.metadata.track > 0 ? entry.metadata.track : NSNull(),
      "file_extension": entry.file.fileExtension,
      "is_alarm": false,
      "is_audiobook": false,
      "is_music": true,
      "is_notification": false,
      "is_podcast": false,
      "is_ringtone": false,
    ]
  }

  private func albumMaps() -> [[String: Any]] {
    struct Aggregate {
      var album = ""
      var artist = ""
      var count = 0
    }
    var groups: [Int: Aggregate] = [:]
    var order: [Int] = []
    for entry in entries {
      guard let id = entry.albumId else { continue }
      if groups[id] == nil {
        groups[id] = Aggregate(album: entry.album, artist: entry.artist)
        order.append(id)
      }
      var group = groups[id]!
      group.count += 1
      groups[id] = group
    }

    return order.map { id -> [String: Any] in
      let group = groups[id]!
      return [
        "_id": id,
        "album": group.album,
        "artist": group.artist.isEmpty ? NSNull() : group.artist,
        "artist_id": NSNull(),
        "numsongs": group.count,
      ]
    }
  }

  private func artistMaps() -> [[String: Any]] {
    struct Aggregate {
      var artist = ""
      var albums = Set<Int>()
      var tracks = 0
    }
    var groups: [Int: Aggregate] = [:]
    var order: [Int] = []
    for entry in entries {
      guard let id = entry.artistId else { continue }
      if groups[id] == nil {
        groups[id] = Aggregate(artist: entry.artist)
        order.append(id)
      }
      var group = groups[id]!
      group.tracks += 1
      if let albumId = entry.albumId {
        group.albums.insert(albumId)
      }
      groups[id] = group
    }

    return order.map { id -> [String: Any] in
      let group = groups[id]!
      return [
        "_id": id,
        "artist": group.artist,
        "number_of_albums": group.albums.count,
        "number_of_tracks": group.tracks,
      ]
    }
  }

  private func genreMaps() -> [[String: Any]] {
    var groups: [Int: (name: String, count: Int)] = [:]
    var order: [Int] = []
    for entry in entries {
      guard let id = entry.genreId else { continue }
      if groups[id] == nil {
        groups[id] = (entry.genre, 0)
        order.append(id)
      }
      var group = groups[id]!
      group.count += 1
      groups[id] = group
    }

    return order.map { id -> [String: Any] in
      let group = groups[id]!
      return ["_id": id, "name": group.name, "num_of_songs": group.count]
    }
  }

  private func playlistMaps() -> [[String: Any]] {
    playlists.map { playlist -> [String: Any] in
      [
        "_id": playlist.id,
        "name": playlist.name,
        "_data": playlist.author,
        "date_added": playlist.dateAdded,
        "date_modified": playlist.dateModified,
        "num_of_songs": playlist.audioIds.count,
      ]
    }
  }

  // MARK: - Sorting

  private func sortedSongs(_ songs: [SongEntry],
                           args: [String: Any]) -> [SongEntry] {
    let sortType = args["sortType"] as? Int ?? 0
    let descending = (args["orderType"] as? Int ?? 0) == 1
    let ignoreCase = args["ignoreCase"] as? Bool ?? true

    var sorted = songs
    sorted.sort { lhs, rhs in
      let comparison: Int
      switch sortType {
      case 1:
        comparison = compare(lhs.artist, rhs.artist, ignoreCase: ignoreCase)
      case 2:
        comparison = compare(lhs.album, rhs.album, ignoreCase: ignoreCase)
      case 3:
        comparison = compare(lhs.metadata.durationMs, rhs.metadata.durationMs)
      case 4:
        comparison = compare(lhs.file.dateAdded, rhs.file.dateAdded)
      case 5:
        comparison = compare(lhs.file.size, rhs.file.size)
      case 6:
        comparison = compare(lhs.file.displayName, rhs.file.displayName,
                             ignoreCase: ignoreCase)
      default:
        comparison = compare(lhs.title, rhs.title, ignoreCase: ignoreCase)
      }
      return descending ? comparison > 0 : comparison < 0
    }
    return sorted
  }

  private func sortDatabaseMaps(_ maps: [[String: Any]],
                                args: [String: Any],
                                stringKeys: [Int: String],
                                intKey: String,
                                intKeys: [Int: String]? = nil) -> [[String: Any]] {
    let sortType = args["sortType"] as? Int ?? 0
    let descending = (args["orderType"] as? Int ?? 0) == 1
    let ignoreCase = args["ignoreCase"] as? Bool ?? true

    var sorted = maps
    sorted.sort { lhs, rhs in
      let comparison: Int
      if let intKeys = intKeys, let key = intKeys[sortType] {
        comparison = compare(lhs[key] as? Int ?? 0, rhs[key] as? Int ?? 0)
      } else if sortType == 0, let key = stringKeys[0] {
        comparison = compare(lhs[key] as? String ?? "", rhs[key] as? String ?? "",
                             ignoreCase: ignoreCase)
      } else if let key = stringKeys[sortType] {
        comparison = compare(lhs[key] as? String ?? "", rhs[key] as? String ?? "",
                             ignoreCase: ignoreCase)
      } else {
        comparison = compare(lhs[intKey] as? Int ?? 0, rhs[intKey] as? Int ?? 0)
      }
      return descending ? comparison > 0 : comparison < 0
    }
    return sorted
  }

  private func sortPlaylistMaps(_ maps: [[String: Any]],
                                args: [String: Any]) -> [[String: Any]] {
    let sortType = args["sortType"] as? Int ?? 0
    let descending = (args["orderType"] as? Int ?? 0) == 1
    let ignoreCase = args["ignoreCase"] as? Bool ?? true

    var sorted = maps
    sorted.sort { lhs, rhs in
      let comparison: Int
      if sortType == 1 {
        comparison = compare(lhs["date_added"] as? Int64 ?? 0,
                             rhs["date_added"] as? Int64 ?? 0)
      } else {
        comparison = compare(lhs["name"] as? String ?? "",
                             rhs["name"] as? String ?? "",
                             ignoreCase: ignoreCase)
      }
      return descending ? comparison > 0 : comparison < 0
    }
    return sorted
  }

  private func compare<T: Comparable>(_ lhs: T, _ rhs: T) -> Int {
    if lhs == rhs { return 0 }
    return lhs < rhs ? -1 : 1
  }

  private func compare(_ lhs: String, _ rhs: String, ignoreCase: Bool) -> Int {
    if ignoreCase {
      return compare(lhs.lowercased(), rhs.lowercased())
    }
    return compare(lhs, rhs)
  }

  // MARK: - Queries

  private func queryAudiosFrom(_ args: [String: Any]) -> [SongEntry] {
    let type = args["type"] as? Int ?? 0
    let whereValue = args["where"]

    let songs = ensureLibrary().filter { entry in
      switch type {
      case 0:
        return entry.album.lowercased() == (whereValue as? String ?? "").lowercased()
      case 1:
        return entry.albumId == (whereValue as? Int)
      case 2:
        return entry.artist.lowercased() == (whereValue as? String ?? "").lowercased()
      case 3:
        return entry.artistId == (whereValue as? Int)
      case 4:
        return entry.genre.lowercased() == (whereValue as? String ?? "").lowercased()
      case 5:
        return entry.genreId == (whereValue as? Int)
      case 6:
        guard let playlistId = whereValue as? Int,
              let playlist = playlists.first(where: { $0.id == playlistId })
        else { return false }
        return playlist.audioIds.contains(entry.id)
      default:
        return false
      }
    }
    return sortedSongs(songs, args: args)
  }

  private func queryWithFilters(_ args: [String: Any]) -> [[String: Any]] {
    let withType = args["withType"] as? Int ?? 0
    let argType = args["args"] as? Int ?? 0
    let value = (args["argsVal"] as? String ?? "").lowercased()

    func matches(_ candidate: String) -> Bool {
      value.isEmpty || candidate.lowercased().contains(value)
    }

    switch withType {
    case 0:
      let key: (SongEntry) -> String
      switch argType {
      case 1: key = { $0.file.fileName }
      case 2: key = { $0.album }
      case 3: key = { $0.artist }
      default: key = { $0.title }
      }
      return ensureLibrary().filter { matches(key($0)) }.map(songMap)
    case 1:
      let key = argType == 1 ? "artist" : "album"
      return albumMaps().filter { matches($0[key] as? String ?? "") }
    case 2:
      return playlistMaps().filter { matches($0["name"] as? String ?? "") }
    case 3:
      return artistMaps().filter { matches($0["artist"] as? String ?? "") }
    default:
      return genreMaps().filter { matches($0["name"] as? String ?? "") }
    }
  }

  private func queryArtwork(type: Int, id: Int) -> FlutterStandardTypedData? {
    var path: String?
    ensureLibrary()

    switch type {
    case 0:
      path = idToPath[id]
    case 2:
      if let playlist = playlists.first(where: { $0.id == id }),
         let first = playlist.audioIds.first {
        path = idToPath[first]
      }
    case 3:
      path = entries.first { $0.artistId == id }?.file.url.path
    case 4:
      path = entries.first { $0.genreId == id }?.file.url.path
    default:
      path = entries.first { $0.albumId == id }?.file.url.path
    }

    guard let path = path, let data = readArtwork(URL(fileURLWithPath: path)) else {
      return nil
    }
    return FlutterStandardTypedData(bytes: data)
  }

  private func readArtwork(_ url: URL) -> Data? {
    if let data = readEmbeddedArtwork(url) {
      return data
    }
    return readSidecarArtwork(url)
  }

  private func readEmbeddedArtwork(_ url: URL) -> Data? {
    let items = AVURLAsset(url: url).commonMetadata
    for item in items where item.commonKey == AVMetadataKey.commonKeyArtwork {
      if let data = item.dataValue {
        return data
      }
      if let dictionary = item.value as? [String: Any],
         let data = dictionary["data"] as? Data {
        return data
      }
    }
    return nil
  }

  /// Reads `cover.jpg`, `folder.png` and friends from the audio file's folder.
  private func readSidecarArtwork(_ url: URL) -> Data? {
    let directory = url.deletingLastPathComponent()
    let names = [
      "cover.jpg", "cover.jpeg", "cover.png",
      "folder.jpg", "folder.jpeg", "folder.png",
      "front.jpg", "front.jpeg", "front.png",
      "album.jpg", "album.png", "albumart.jpg", "albumart.png",
    ]
    for name in names {
      let candidate = directory.appendingPathComponent(name)
      if let data = try? Data(contentsOf: candidate), !data.isEmpty {
        return data
      }
    }
    return nil
  }

  // MARK: - Playlists

  private func nowSeconds() -> Int64 {
    Int64(Date().timeIntervalSince1970)
  }

  private func createPlaylist(_ args: [String: Any]) -> Bool {
    guard let name = args["playlistName"] as? String, !name.isEmpty else {
      return false
    }
    if playlists.contains(where: { $0.name.lowercased() == name.lowercased() }) {
      return false
    }
    let now = nowSeconds()
    playlists.append(
      Playlist(
        id: nextPlaylistId,
        name: name,
        author: args["playlistAuthor"] as? String ?? "",
        description: args["playlistDesc"] as? String ?? "",
        dateAdded: now,
        dateModified: now,
        audioIds: []
      )
    )
    nextPlaylistId += 1
    savePlaylists()
    return true
  }

  private func removePlaylist(_ args: [String: Any]) -> Bool {
    guard let id = args["playlistId"] as? Int else { return false }
    guard let index = playlists.firstIndex(where: { $0.id == id }) else {
      return false
    }
    playlists.remove(at: index)
    savePlaylists()
    return true
  }

  private func renamePlaylist(_ args: [String: Any]) -> Bool {
    guard let id = args["playlistId"] as? Int,
          let name = args["newPlName"] as? String, !name.isEmpty,
          let index = playlists.firstIndex(where: { $0.id == id })
    else { return false }
    playlists[index].name = name
    playlists[index].dateModified = nowSeconds()
    savePlaylists()
    return true
  }

  private func addToPlaylist(_ args: [String: Any]) -> Bool {
    ensureLibrary()
    guard let playlistId = args["playlistId"] as? Int,
          let audioId = args["audioId"] as? Int,
          idToPath[audioId] != nil,
          let index = playlists.firstIndex(where: { $0.id == playlistId })
    else { return false }
    if !playlists[index].audioIds.contains(audioId) {
      playlists[index].audioIds.append(audioId)
      playlists[index].dateModified = nowSeconds()
      savePlaylists()
    }
    return true
  }

  private func removeFromPlaylist(_ args: [String: Any]) -> Bool {
    guard let playlistId = args["playlistId"] as? Int,
          let audioId = args["audioId"] as? Int,
          let index = playlists.firstIndex(where: { $0.id == playlistId }),
          let audioIndex = playlists[index].audioIds.firstIndex(of: audioId)
    else { return false }
    playlists[index].audioIds.remove(at: audioIndex)
    playlists[index].dateModified = nowSeconds()
    savePlaylists()
    return true
  }

  private func moveItemTo(_ args: [String: Any]) -> Bool {
    guard let playlistId = args["playlistId"] as? Int,
          let from = args["from"] as? Int,
          let to = args["to"] as? Int,
          let index = playlists.firstIndex(where: { $0.id == playlistId })
    else { return false }
    let length = playlists[index].audioIds.count
    guard from >= 0, to >= 0, from < length, to < length else { return false }
    let value = playlists[index].audioIds.remove(at: from)
    playlists[index].audioIds.insert(value, at: to)
    playlists[index].dateModified = nowSeconds()
    savePlaylists()
    return true
  }

  // MARK: - Playlist persistence

  private func playlistsFilePath() -> URL? {
    guard let base = FileManager.default.urls(
      for: .applicationSupportDirectory,
      in: .userDomainMask
    ).first else { return nil }
    let directory = base.appendingPathComponent(
      "on_audio_query",
      isDirectory: true
    )
    do {
      try FileManager.default.createDirectory(
        at: directory,
        withIntermediateDirectories: true
      )
    } catch {
      return nil
    }
    return directory.appendingPathComponent("playlists.dat")
  }

  private func loadPlaylists() {
    guard let path = playlistsFilePath(),
          let text = try? String(contentsOf: path, encoding: .utf8)
    else { return }

    for line in text.split(whereSeparator: \.isNewline) {
      let fields = line
        .split(separator: "\t", omittingEmptySubsequences: false)
        .map(String.init)
      guard fields.count >= 8, fields[0] == "P",
            let id = Int(fields[1]), id > 0
      else { continue }
      let name = decodeBase64(fields[4])
      guard !name.isEmpty else { continue }
      let dateAdded = Int64(fields[2]) ?? 0
      let dateModified = Int64(fields[3]) ?? dateAdded
      let audioIds = fields[7]
        .split(separator: ",", omittingEmptySubsequences: true)
        .compactMap { Int($0) }
      playlists.append(
        Playlist(
          id: id,
          name: name,
          author: decodeBase64(fields[5]),
          description: decodeBase64(fields[6]),
          dateAdded: dateAdded,
          dateModified: dateModified,
          audioIds: audioIds
        )
      )
      nextPlaylistId = max(nextPlaylistId, id + 1)
    }
  }

  private func savePlaylists() {
    guard let path = playlistsFilePath() else { return }
    var lines = ["ONAQUERY_PLAYLISTS 1"]
    for playlist in playlists {
      let ids = playlist.audioIds.map(String.init).joined(separator: ",")
      lines.append(
        [
          "P",
          String(playlist.id),
          String(playlist.dateAdded),
          String(playlist.dateModified),
          encodeBase64(playlist.name),
          encodeBase64(playlist.author),
          encodeBase64(playlist.description),
          ids,
        ].joined(separator: "\t")
      )
    }
    let contents = lines.joined(separator: "\n") + "\n"
    try? contents.write(to: path, atomically: true, encoding: .utf8)
  }

  private func encodeBase64(_ value: String) -> String {
    Data(value.utf8).base64EncodedString()
  }

  private func decodeBase64(_ value: String) -> String {
    guard let data = Data(base64Encoded: value),
          let text = String(data: data, encoding: .utf8)
    else { return "" }
    return text
  }

  // MARK: - Helpers

  /// FNV-1a over the UTF-8 representation, matching the Windows/Linux side.
  private func stableId(_ seed: String) -> Int {
    var hash: UInt32 = 2_166_136_261
    for byte in seed.utf8 {
      hash ^= UInt32(byte)
      hash = hash &* 16_777_619
    }
    let id = Int(hash & 0x7FFF_FFFF)
    return id == 0 ? 1 : id
  }
}
