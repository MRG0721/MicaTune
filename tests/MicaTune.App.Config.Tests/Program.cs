// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.CompilerServices;
using MicaTune.Controls;
using MicaTune.Engine;
using MicaTune.Models;
using MicaTune.Services;
using MicaTune.ViewModels;

namespace MicaTune.App.Config.Tests;

internal static class Program
{
    private static int _checks;
    private static int _failures;

    private static void Check(
        bool condition,
        string expression,
        [CallerLineNumber] int line = 0)
    {
        _checks++;
        if (condition)
        {
            return;
        }

        _failures++;
        Console.Error.WriteLine($"FAIL line {line}: {expression}");
    }

    private static int Main()
    {
        using var directory = new TemporaryDirectory();
        if (!directory.IsValid)
        {
            Console.Error.WriteLine("FAILED to create temporary test directory");
            return 1;
        }

        TestPreferencesDefaultsAndLegacyJsonIgnored(directory.Path);
        TestPlaybackStateDefaultsAndLegacyJsonIgnored(directory.Path);
        TestLibraryV2MappingAndRoundTrip(directory.Path);
        TestLibraryIdReusePositionsAndCoverCleanup(directory.Path);
        TestFolderInputOrderMatchesPositions(directory.Path);
        TestUnsupportedAudioExtensionsAreExcluded(directory.Path);
        TestCorruptAndUnsupportedCfgAreNotOverwritten(directory.Path);
        TestMapperValidation();
        TestCoverCacheDelete(directory.Path);
        TestLibraryCollectionAndAppearanceState();
        TestVolumeGlyphMapping();

        if (_failures == 0)
        {
            Console.WriteLine($"PASS {_checks} checks");
            return 0;
        }

        Console.Error.WriteLine($"FAILED {_failures} of {_checks} checks");
        return 1;
    }

    private static void TestPreferencesDefaultsAndLegacyJsonIgnored(string root)
    {
        var directory = Path.Combine(root, "preferences");
        Directory.CreateDirectory(directory);
        var cfgPath = Path.Combine(directory, "autoexec.cfg");
        var jsonPath = Path.Combine(directory, "autoexec.json");
        const string legacyJson =
            """
            {
              "repeatMode": "One",
              "shuffle": true,
              "volume": 0.35,
              "isMuted": true,
              "themeMode": "Dark"
            }
            """;
        File.WriteAllText(jsonPath, legacyJson);

        var preferences = new PreferencesService(cfgPath).Load();
        Check(preferences.RepeatMode == RepeatMode.All, nameof(preferences.RepeatMode), 70);
        Check(!preferences.Shuffle, nameof(preferences.Shuffle), 71);
        Check(Math.Abs(preferences.Volume - 0.8) < 0.000001, nameof(preferences.Volume), 72);
        Check(!preferences.IsMuted, nameof(preferences.IsMuted), 73);
        Check(Math.Abs(preferences.VolumeWheelStepPercent - 2) < 0.000001, nameof(preferences.VolumeWheelStepPercent), 74);
        Check(preferences.ThemeMode == AppThemeMode.System, nameof(preferences.ThemeMode), 75);
        Check(preferences.TransparencyEnabled, nameof(preferences.TransparencyEnabled), 76);
        Check(preferences.AccentColorHex is null, nameof(preferences.AccentColorHex), 77);
        Check(File.Exists(cfgPath), "default preferences cfg exists", 78);
        Check(File.ReadAllText(jsonPath) == legacyJson, "legacy preferences json retained unchanged", 79);
        var defaultCfg = File.ReadAllText(cfgPath);
        Check(defaultCfg.Contains("version 1\n", StringComparison.Ordinal), "cfg version header", 80);
        Check(defaultCfg.Contains("repeat_mode All\n", StringComparison.Ordinal), "cfg repeat mode", 81);
        Check(defaultCfg.Contains("volume 0.8\n", StringComparison.Ordinal), "legacy json ignored", 82);
    }

    private static void TestPlaybackStateDefaultsAndLegacyJsonIgnored(string root)
    {
        var directory = Path.Combine(root, "playback");
        Directory.CreateDirectory(directory);
        var cfgPath = Path.Combine(directory, "playback-states.cfg");
        var jsonPath = Path.Combine(directory, "playback-states.json");
        const string legacyJson =
            """
            {
              "currentTrackId": "0123456789abcdef",
              "positionSeconds": 42.75
            }
            """;
        File.WriteAllText(jsonPath, legacyJson);

        var state = new PlaybackStateService(cfgPath).Load();
        Check(state.CurrentTrackId is null, "legacy playback track ignored", 102);
        Check(Math.Abs(state.PositionSeconds) < 0.000001, "legacy playback position ignored", 103);
        Check(File.Exists(cfgPath), "default playback cfg exists", 104);
        Check(File.ReadAllText(jsonPath) == legacyJson, "legacy playback json retained unchanged", 105);

        var savedState = new AppPlaybackState
        {
            CurrentTrackId = ulong.MaxValue,
            PositionSeconds = 42.75
        };
        var document = PlaybackStateConfigMapper.ToDocument(savedState);
        Check(
            ConfigFileTransaction.TryWriteDocument(cfgPath, document, out _),
            "playback cfg write",
            114);
        var reloaded = new PlaybackStateService(cfgPath).Load();
        Check(reloaded.CurrentTrackId == ulong.MaxValue, "playback numeric track id round trip", 117);
        Check(Math.Abs(reloaded.PositionSeconds - 42.75) < 0.000001, "playback position round trip", 118);

        var invalidDocument = new ConfigDocument(1);
        invalidDocument.Commands.Add(Command("current_track_id", ("0123456789abcdef", false)));
        Check(
            !PlaybackStateConfigMapper.TryMap(invalidDocument, out _, out _),
            "legacy non-decimal playback track id rejected",
            125);
    }

    private static void TestLibraryV2MappingAndRoundTrip(string root)
    {
        var directory = Path.Combine(root, "library-v2");
        Directory.CreateDirectory(directory);
        var cfgPath = Path.Combine(directory, "library.cfg");

        var sourceDocument = new ConfigDocument(2);
        sourceDocument.Commands.Add(Command(
            "root",
            (ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture), false),
            (@"C:\Music\Root A", true)));
        sourceDocument.Commands.Add(Command(
            "track",
            ("9", false),
            (ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture), false),
            ("1", false),
            (@"B.wav", true),
            ("B", true)));
        sourceDocument.Commands.Add(Command(
            "track",
            ("10", false),
            (ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture), false),
            ("0", false),
            (@"A.wav", true),
            ("A", true)));

        Check(
            LibraryConfigMapper.TryMap(sourceDocument, out var mapped, out var error),
            $"valid library v2 maps: {error}",
            151);
        Check(mapped.Roots.Count == 1, "mapped root count", 152);
        Check(mapped.Roots[0].Id == ulong.MaxValue, "mapped ulong root id", 153);
        Check(mapped.Tracks.Count == 2, "mapped track count", 154);
        Check(mapped.Tracks[0].Id == 10 && mapped.Tracks[0].Position == 0, "track positions sort independent of line order", 155);
        Check(mapped.Tracks[1].Id == 9 && mapped.Tracks[1].Position == 1, "second track position", 156);

        Check(
            LibraryConfigMapper.TryToDocument(
                mapped,
                out var normalizedDocument,
                out var documentError),
            $"library state converts to v2 document: {documentError}",
            163);
        Check(
            ConfigFileTransaction.TryWriteDocument(cfgPath, normalizedDocument, out _),
            "library v2 cfg write",
            169);
        var cfgText = File.ReadAllText(cfgPath);
        Check(cfgText.StartsWith("version 2\n", StringComparison.Ordinal), "library cfg version 2", 171);
        Check(
            cfgText.Contains(
                $"root {ulong.MaxValue} \"C:\\Music\\Root A\"\n",
                StringComparison.Ordinal),
            "ulong root canonical output",
            176);
        Check(
            cfgText.IndexOf("track 10 ", StringComparison.Ordinal)
                < cfgText.IndexOf("track 9 ", StringComparison.Ordinal),
            "track canonical output sorted by position",
            180);

        Check(
            ConfigFileTransaction.TryReadDocument(
                cfgPath,
                out var reloadedDocument,
                out _,
                out var readError),
            $"library v2 cfg read: {readError}",
            187);
        Check(
            LibraryConfigMapper.TryMap(reloadedDocument, out var reloaded, out var mapError),
            $"library v2 reload map: {mapError}",
            191);
        Check(reloaded.Tracks[0].Position == 0 && reloaded.Tracks[1].Position == 1, "library positions round trip", 193);
        Check(reloaded.Tracks[0].RootId == ulong.MaxValue, "library ulong root reference round trip", 194);
    }

    private static void TestLibraryIdReusePositionsAndCoverCleanup(string root)
    {
        var directory = Path.Combine(root, "library-reuse");
        var musicDirectory = Path.Combine(directory, "music");
        var coversDirectory = Path.Combine(directory, "covers");
        Directory.CreateDirectory(musicDirectory);
        Directory.CreateDirectory(coversDirectory);
        var cfgPath = Path.Combine(directory, "library.cfg");
        var coverCache = new CoverCacheService(coversDirectory);
        var service = new LibraryService(cfgPath, coverCache);

        var songA = CreateAudioFixture(musicDirectory, "A.wav");
        var songB = CreateAudioFixture(musicDirectory, "B.wav");
        var songC = CreateAudioFixture(musicDirectory, "C.wav");
        var songD = CreateAudioFixture(musicDirectory, "D.wav");

        var added = service.AddFiles(new[] { songB, songA, songC });
        Check(added.Count == 3, "three tracks added", 216);
        Check(
            added.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.wav", "B.wav", "C.wav" }),
            "added track order is deterministic",
            220);
        Check(added.Single(track => track.FileName == "A.wav").Id == "0", "first track id 0", 217);
        Check(added.Single(track => track.FileName == "B.wav").Id == "1", "second track id 1", 218);
        Check(added.Single(track => track.FileName == "C.wav").Id == "2", "third track id 2", 219);

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "2"), [0x01]);

        Check(service.RemoveTrack("1"), "remove middle track", 224);
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "removed track cover deleted", 225);
        var afterRemoval = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterRemoval.Count == 2, "two tracks remain after removal", 227);
        Check(afterRemoval[0].Id == "0" && afterRemoval[1].Id == "2", "remaining track order", 228);
        var afterRemovalCfg = File.ReadAllText(cfgPath);
        Check(afterRemovalCfg.Contains("track 0 0 0 ", StringComparison.Ordinal), "position 0 after removal", 230);
        Check(afterRemovalCfg.Contains("track 2 0 1 ", StringComparison.Ordinal), "position 1 after removal", 231);

        var restartedService = new LibraryService(cfgPath, coverCache);
        var readded = restartedService.AddFiles(new[] { songD });
        Check(readded.Count == 1 && readded[0].Id == "1", "smallest free track id reused", 234);
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "reused id has no stale cover", 235);
        var afterReuse = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterReuse.Count == 3, "track count after reuse", 237);
        Check(afterReuse[2].FileName == "D.wav" && afterReuse[2].Id == "1", "reused track is appended", 238);

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "2"), [0x01]);
        restartedService.ClearTracks();
        Check(!File.Exists(Path.Combine(coversDirectory, "0")), "clear deletes cover 0", 243);
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "clear deletes cover 1", 244);
        Check(!File.Exists(Path.Combine(coversDirectory, "2")), "clear deletes cover 2", 245);

        var songE = CreateAudioFixture(musicDirectory, "E.wav");
        var afterClear = restartedService.AddFiles(new[] { songE });
        Check(afterClear.Count == 1 && afterClear[0].Id == "0", "track id resets after clear", 248);
        var afterClearCfg = File.ReadAllText(cfgPath);
        Check(afterClearCfg.Contains("root 0 ", StringComparison.Ordinal), "root id resets after clear", 250);

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.Delete(songE);
        var afterMissingFile = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterMissingFile.Count == 0, "missing source removes track", 255);
        Check(!File.Exists(Path.Combine(coversDirectory, "0")), "missing source removes cover cache", 256);
    }

    private static void TestCorruptAndUnsupportedCfgAreNotOverwritten(string root)
    {
        var directory = Path.Combine(root, "corrupt");
        Directory.CreateDirectory(directory);
        var preferencesPath = Path.Combine(directory, "autoexec.cfg");
        const string corrupt = "version 1\nshuffle\n";
        File.WriteAllText(preferencesPath, corrupt);

        var readResult = ConfigFileTransaction.TryReadDocument(
            preferencesPath,
            out _,
            out _,
            out var error);
        Check(!readResult, "corrupt cfg rejected", 272);
        Check(!string.IsNullOrWhiteSpace(error), "corrupt cfg diagnostic", 273);
        var defaults = new PreferencesService(preferencesPath).Load();
        Check(defaults.RepeatMode == RepeatMode.All, "corrupt cfg falls back to defaults", 275);
        Check(File.ReadAllText(preferencesPath) == corrupt, "corrupt cfg not overwritten", 276);

        var libraryPath = Path.Combine(directory, "library.cfg");
        const string versionOneLibrary =
            """
            version 1
            root a1b2c3d4 "C:\Music"
            track 0123456789abcdef a1b2c3d4 "Song.wav" "Song"
            """;
        File.WriteAllText(libraryPath, versionOneLibrary);
        var restored = new LibraryService(libraryPath).Restore();
        Check(restored.Count == 0, "library v1 is unsupported", 289);
        Check(File.ReadAllText(libraryPath) == versionOneLibrary, "library v1 retained unchanged", 290);

        var legacyDirectory = Path.Combine(directory, "legacy-library");
        Directory.CreateDirectory(legacyDirectory);
        var currentLibraryPath = Path.Combine(legacyDirectory, "library.cfg");
        var legacyLibraryPath = Path.Combine(legacyDirectory, "library.json");
        const string legacyLibrary = """{"roots":[],"tracks":[]}""";
        File.WriteAllText(legacyLibraryPath, legacyLibrary);
        var ignoredRestore = new LibraryService(currentLibraryPath).Restore();
        Check(ignoredRestore.Count == 0, "legacy library json ignored", 300);
        Check(File.ReadAllText(legacyLibraryPath) == legacyLibrary, "legacy library json retained unchanged", 301);
        Check(
            File.ReadAllText(currentLibraryPath).StartsWith("version 2\n", StringComparison.Ordinal),
            "default library v2 created without legacy migration",
            304);
    }

    private static void TestMapperValidation()
    {
        var invalidVersion = new ConfigDocument(1);
        Check(
            !LibraryConfigMapper.TryMap(invalidVersion, out _, out _),
            "library v1 document rejected by mapper",
            298);

        var duplicateRoot = new ConfigDocument(2);
        duplicateRoot.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicateRoot.Commands.Add(Command("root", ("0", false), ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicateRoot, out _, out _),
            "duplicate root id rejected",
            307);

        var duplicateTrack = new ConfigDocument(2);
        duplicateTrack.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicateTrack.Commands.Add(Command("track", ("0", false), ("0", false), ("0", false), ("A.wav", true), ("A", true)));
        duplicateTrack.Commands.Add(Command("track", ("0", false), ("0", false), ("1", false), ("B.wav", true), ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicateTrack, out _, out _),
            "duplicate track id rejected",
            317);

        var missingRoot = new ConfigDocument(2);
        missingRoot.Commands.Add(Command("track", ("0", false), ("4", false), ("0", false), ("A.wav", true), ("A", true)));
        Check(
            !LibraryConfigMapper.TryMap(missingRoot, out _, out _),
            "track missing root rejected",
            324);

        var invalidPositions = new ConfigDocument(2);
        invalidPositions.Commands.Add(Command("root", ("0", false), ("A", true)));
        invalidPositions.Commands.Add(Command("track", ("0", false), ("0", false), ("0", false), ("A.wav", true), ("A", true)));
        invalidPositions.Commands.Add(Command("track", ("1", false), ("0", false), ("2", false), ("B.wav", true), ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(invalidPositions, out _, out _),
            "non-contiguous positions rejected",
            333);

        var duplicatePositions = new ConfigDocument(2);
        duplicatePositions.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicatePositions.Commands.Add(Command("track", ("0", false), ("0", false), ("0", false), ("A.wav", true), ("A", true)));
        duplicatePositions.Commands.Add(Command("track", ("1", false), ("0", false), ("0", false), ("B.wav", true), ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicatePositions, out _, out _),
            "duplicate positions rejected",
            343);

        var overflowId = new ConfigDocument(2);
        overflowId.Commands.Add(Command("root", ("18446744073709551616", false), ("A", true)));
        Check(
            !LibraryConfigMapper.TryMap(overflowId, out _, out _),
            "ulong overflow rejected",
            340);

        var outOfOrder = new ConfigDocument(2);
        outOfOrder.Commands.Add(Command("root", ("3", false), ("A", true)));
        outOfOrder.Commands.Add(Command("track", ("7", false), ("3", false), ("1", false), ("B.wav", true), ("B", true)));
        outOfOrder.Commands.Add(Command("track", ("8", false), ("3", false), ("0", false), ("B.wav", true), ("B", true)));
        Check(
            LibraryConfigMapper.TryMap(outOfOrder, out var mapped, out _),
            "out-of-order positions accepted",
            348);
        Check(mapped.Tracks[0].Id == 8 && mapped.Tracks[1].Id == 7, "positions normalize list order", 350);

        var invalidState = new LibraryState
        {
            Roots =
            [
                new LibraryRoot { Id = 0, Path = "A" }
            ],
            Tracks =
            [
                new TrackEntry
                {
                    Id = 0,
                    RootId = 0,
                    Position = 0,
                    RelativePath = "A.wav",
                    Title = "A"
                },
                new TrackEntry
                {
                    Id = 1,
                    RootId = 0,
                    Position = 0,
                    RelativePath = "B.wav",
                    Title = "B"
                }
            ]
        };
        Check(
            !LibraryConfigMapper.TryToDocument(invalidState, out _, out _),
            "invalid library state rejected before write",
            376);
    }

    private static void TestFolderInputOrderMatchesPositions(string root)
    {
        var directory = Path.Combine(root, "library-folder-order");
        var musicDirectory = Path.Combine(directory, "music");
        Directory.CreateDirectory(musicDirectory);
        var cfgPath = Path.Combine(directory, "library.cfg");
        var service = new LibraryService(cfgPath);
        var songA = CreateAudioFixture(musicDirectory, "A.wav");
        var songB = CreateAudioFixture(musicDirectory, "B.wav");
        var songC = CreateAudioFixture(musicDirectory, "C.wav");

        var added = service.AddScannedFolder(
            musicDirectory,
            new[] { songC, songA, songB });
        Check(
            added.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.wav", "B.wav", "C.wav" }),
            "folder-added tracks use persisted order",
            398);

        var restored = new LibraryService(cfgPath).Restore();
        Check(
            restored.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.wav", "B.wav", "C.wav" }),
            "folder-added track order survives restart",
            404);
        Check(
            restored.Select(track => track.Id)
                .SequenceEqual(new[] { "0", "1", "2" }),
            "folder-added ids follow persisted positions",
            409);
    }

    private static void TestUnsupportedAudioExtensionsAreExcluded(string root)
    {
        Check(
            LibraryService.SupportedExtensions.SequenceEqual(
                new[] { ".mp3", ".flac", ".wav", ".m4a", ".aac" }),
            "supported extension whitelist matches Windows documented formats",
            462);

        var directory = Path.Combine(root, "library-format-gate");
        var scanDirectory = Path.Combine(directory, "scan");
        Directory.CreateDirectory(scanDirectory);

        var allowedAac = CreateAudioFixture(scanDirectory, "A.aac");
        var allowedFlac = CreateAudioFixture(scanDirectory, "A.flac");
        var allowedM4a = CreateAudioFixture(scanDirectory, "A.m4a");
        var allowedMp3 = CreateAudioFixture(scanDirectory, "A.mp3");
        var allowedWav = CreateAudioFixture(scanDirectory, "A.wav");
        var blockedOgg = CreateAudioFixture(scanDirectory, "Blocked.ogg");
        var blockedOggUpper = CreateAudioFixture(scanDirectory, "BlockedUpper.OGG");
        var blockedOpus = CreateAudioFixture(scanDirectory, "Blocked.opus");

        var scanned = LibraryService.ScanFolder(scanDirectory);
        Check(
            scanned.Select(path => Path.GetFileName(path))
                .SequenceEqual(new[] { "A.aac", "A.flac", "A.m4a", "A.mp3", "A.wav" }),
            "folder scan excludes Ogg and Opus",
            477);

        var cfgPath = Path.Combine(directory, "library.cfg");
        var service = new LibraryService(cfgPath);
        var added = service.AddFiles(
            new[]
            {
                blockedOgg,
                blockedOggUpper,
                blockedOpus,
                allowedWav,
                allowedM4a,
                allowedAac,
                allowedFlac,
                allowedMp3
            });
        Check(
            added.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.aac", "A.flac", "A.m4a", "A.mp3", "A.wav" }),
            "file import excludes Ogg and Opus",
            499);
        Check(service.AddFiles(new[] { blockedOgg, blockedOpus }).Count == 0, "blocked formats are not added", 503);
        Check(
            File.Exists(blockedOgg) && File.Exists(blockedOggUpper) && File.Exists(blockedOpus),
            "blocked source files remain untouched",
            506);

        var existingDirectory = Path.Combine(directory, "existing");
        var existingMusic = Path.Combine(existingDirectory, "music");
        var existingCovers = Path.Combine(existingDirectory, "covers");
        Directory.CreateDirectory(existingMusic);
        Directory.CreateDirectory(existingCovers);
        var keep = CreateAudioFixture(existingMusic, "keep.wav");
        var legacyOgg = CreateAudioFixture(existingMusic, "legacy.ogg");
        var legacyOpus = CreateAudioFixture(existingMusic, "legacy.opus");

        var existingDocument = new ConfigDocument(2);
        existingDocument.Commands.Add(Command("root", ("0", false), (existingMusic, true)));
        existingDocument.Commands.Add(Command(
            "track",
            ("1", false),
            ("0", false),
            ("0", false),
            ("legacy.ogg", true),
            ("legacy", true)));
        existingDocument.Commands.Add(Command(
            "track",
            ("2", false),
            ("0", false),
            ("1", false),
            ("legacy.opus", true),
            ("legacy opus", true)));
        existingDocument.Commands.Add(Command(
            "track",
            ("3", false),
            ("0", false),
            ("2", false),
            ("keep.wav", true),
            ("keep", true)));
        var existingCfgPath = Path.Combine(existingDirectory, "library.cfg");
        Check(
            ConfigFileTransaction.TryWriteDocument(existingCfgPath, existingDocument, out _),
            "legacy library fixture writes",
            542);

        var coverCache = new CoverCacheService(existingCovers);
        File.WriteAllBytes(Path.Combine(existingCovers, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(existingCovers, "2"), [0x01]);
        File.WriteAllBytes(Path.Combine(existingCovers, "3"), [0x01]);

        var restored = new LibraryService(existingCfgPath, coverCache).Restore();
        Check(
            restored.Count == 1
                && restored[0].Id == "3"
                && restored[0].FileName == "keep.wav",
            "restore removes blocked formats and normalizes order",
            562);
        Check(
            !File.Exists(Path.Combine(existingCovers, "1"))
                && !File.Exists(Path.Combine(existingCovers, "2"))
                && File.Exists(Path.Combine(existingCovers, "3")),
            "restore removes cover cache for blocked formats",
            568);
        Check(
            File.Exists(keep) && File.Exists(legacyOgg) && File.Exists(legacyOpus),
            "restore does not delete source files",
            572);
        var existingCfg = File.ReadAllText(existingCfgPath);
        Check(
            existingCfg.Contains("track 3 0 0 ", StringComparison.Ordinal)
                && !existingCfg.Contains("legacy.ogg", StringComparison.Ordinal)
                && !existingCfg.Contains("legacy.opus", StringComparison.Ordinal),
            "restore persists only supported format entries",
            579);
    }

    private static void TestCoverCacheDelete(string root)
    {
        var directory = Path.Combine(root, "cover-cache");
        Directory.CreateDirectory(directory);
        var coverPath = Path.Combine(directory, "18446744073709551615");
        File.WriteAllBytes(coverPath, [0x01, 0x02]);

        var service = new CoverCacheService(directory);
        Check(
            service.TryGetExistingPath("18446744073709551615", out var resolved),
            "cover cache path resolves",
            364);
        Check(
            string.Equals(resolved, coverPath, StringComparison.OrdinalIgnoreCase),
            "cover cache resolves expected file",
            368);
        Check(service.Delete("18446744073709551615"), "cover cache delete succeeds", 370);
        Check(!File.Exists(coverPath), "cover cache file removed", 371);
        Check(!service.TryGetExistingPath("18446744073709551615", out _), "deleted cover cache is absent", 372);
        Check(!service.Delete("../outside"), "cover cache traversal rejected", 373);
    }

    private static void TestLibraryCollectionAndAppearanceState()
    {
        var collection = new LibraryTrackCollection();
        var changeCount = 0;
        collection.Changed += () => changeCount++;

        var first = CreateTrackItem(
            "0",
            @"Artist\Album\Alpha.flac",
            "Alpha",
            "Alpha.flac",
            "FLAC");
        var second = CreateTrackItem(
            "2",
            @"Other\Beta.wav",
            "Beta",
            "Beta.wav",
            "WAV");
        var third = CreateTrackItem(
            "1",
            @"Other\Gamma.aac",
            "Gamma",
            "Gamma.aac",
            "AAC");

        collection.ReplaceAll(new[] { first, second });
        Check(collection.TrackCount == 2, "library collection replaces all tracks", 640);
        Check(collection.VisibleTrackCount == 2, "library collection initially shows all tracks", 641);
        Check(collection.Contains(first) && collection.IndexOf(second) == 1, "library collection lookup and order", 642);
        Check(collection.FindById("2") == second && collection.FindById("missing") is null, "library collection find by id", 643);
        Check(changeCount == 1, "library collection replace raises one change", 644);

        collection.ApplySearch("FLAC");
        Check(
            collection.SearchQuery == "FLAC"
                && collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == first,
            "library collection filter matches extension",
            650);
        collection.ApplySearch(@"artist\album");
        Check(
            collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == first,
            "library collection filter matches relative path",
            657);
        collection.ApplySearch("Beta");
        Check(
            collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == second,
            "library collection filter matches file name",
            664);
        collection.ApplySearch("   ");
        Check(
            collection.SearchQuery.Length == 0
                && collection.VisibleTrackCount == 2,
            "library collection clears trimmed search",
            671);

        Check(collection.Add(new[] { third }), "library collection adds tracks", 674);
        Check(collection.TrackCount == 3 && collection.FindById("1") == third, "library collection keeps appended track", 675);
        Check(collection.Remove(second), "library collection removes track", 676);
        Check(collection.TrackCount == 2 && !collection.Contains(second), "library collection removal updates source", 677);
        collection.Clear();
        Check(
            collection.TrackCount == 0
                && collection.VisibleTrackCount == 0
                && !collection.HasTracks,
            "library collection clear resets counts",
            683);

        var appearance = new AppearanceState();
        var preferences = new AppPreferences
        {
            ThemeMode = AppThemeMode.Dark,
            TransparencyEnabled = false,
            AccentColorHex = "#0078d4"
        };
        appearance.Load(preferences);
        Check(appearance.ThemeMode == AppThemeMode.Dark, "appearance state loads theme", 694);
        Check(!appearance.TransparencyEnabled, "appearance state loads transparency", 695);
        Check(appearance.AccentColorHex == "#0078D4", "appearance state normalizes accent", 696);
        Check(appearance.ThemeModeLabel == "深色", "appearance state formats theme label", 697);
        Check(!appearance.SetThemeMode(AppThemeMode.Dark), "appearance state ignores same theme", 698);
        Check(appearance.SetThemeMode(AppThemeMode.Light), "appearance state changes theme", 699);
        Check(appearance.SetTransparencyEnabled(true), "appearance state changes transparency", 700);
        Check(appearance.SetAccentColor("#abcdef"), "appearance state changes accent", 701);
        Check(!appearance.SetAccentColor("#ABCDEF"), "appearance state ignores same normalized accent", 702);

        var savedPreferences = new AppPreferences();
        appearance.ApplyTo(savedPreferences);
        Check(savedPreferences.ThemeMode == AppThemeMode.Light, "appearance state applies theme", 706);
        Check(savedPreferences.TransparencyEnabled, "appearance state applies transparency", 707);
        Check(savedPreferences.AccentColorHex == "#ABCDEF", "appearance state applies accent", 708);
    }

    private static TrackItem CreateTrackItem(
        string id,
        string relativePath,
        string title,
        string fileName,
        string extension)
    {
        return new TrackItem(new TrackData(
            id,
            "0",
            relativePath,
            Path.Combine(@"C:\Music", relativePath),
            title,
            fileName,
            extension));
    }

    private static void TestVolumeGlyphMapping()
    {
        Check(
            PlayerBar.ResolveVolumeGlyph(0, isMuted: false) == "\uE74F",
            "volume glyph maps zero volume to muted");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.7, isMuted: true) == "\uE74F",
            "volume glyph maps mute flag to muted");
        Check(
            PlayerBar.ResolveVolumeGlyph(double.NaN, isMuted: false) == "\uE74F",
            "volume glyph maps non-finite volume to muted");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.1, isMuted: false) == "\uE993",
            "volume glyph maps one-wave volume");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.33, isMuted: false) == "\uE993",
            "volume glyph keeps one-wave glyph below first threshold");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.34, isMuted: false) == "\uE994",
            "volume glyph maps two-wave volume");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.66, isMuted: false) == "\uE994",
            "volume glyph keeps two-wave glyph below second threshold");
        Check(
            PlayerBar.ResolveVolumeGlyph(0.67, isMuted: false) == "\uE995",
            "volume glyph maps three-wave volume");
    }

    private static string CreateAudioFixture(string directory, string fileName)
    {
        var path = Path.Combine(directory, fileName);
        File.WriteAllBytes(path, [0x00, 0x01, 0x02]);
        return path;
    }

    private static ConfigCommand Command(
        string name,
        params (string Value, bool Quoted)[] arguments)
    {
        var command = new ConfigCommand(name);
        foreach (var (value, quoted) in arguments)
        {
            command.Arguments.Add(new ConfigArgument(value, quoted));
        }

        return command;
    }

    private sealed class TemporaryDirectory : IDisposable
    {
        public TemporaryDirectory()
        {
            Path = System.IO.Path.Combine(
                System.IO.Path.GetTempPath(),
                $"MicaTuneAppConfigTests-{Environment.ProcessId}-{Guid.NewGuid():N}");
            Directory.CreateDirectory(Path);
        }

        public string Path { get; }

        public bool IsValid => Directory.Exists(Path);

        public void Dispose()
        {
            try
            {
                Directory.Delete(Path, recursive: true);
            }
            catch
            {
                // Best-effort cleanup for test artifacts.
            }
        }
    }
}
