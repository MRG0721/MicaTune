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
        TestLibraryRootPathContainment();
        TestPlaybackStateDefaultsAndLegacyJsonIgnored(directory.Path);
        TestLibraryV2MappingAndRoundTrip(directory.Path);
        TestLibraryIdReusePositionsAndCoverCleanup(directory.Path);
        TestFolderInputOrderMatchesPositions(directory.Path);
        TestUnsupportedAudioExtensionsAreExcluded(directory.Path);
        TestCorruptAndUnsupportedCfgAreNotOverwritten(directory.Path);
        TestMapperValidation();
        TestCoverCacheDelete(directory.Path);
        TestActivationFileResolver(directory.Path);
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
        Check(preferences.RepeatMode == RepeatMode.All, nameof(preferences.RepeatMode));
        Check(!preferences.Shuffle, nameof(preferences.Shuffle));
        Check(Math.Abs(preferences.Volume - 0.8) < 0.000001, nameof(preferences.Volume));
        Check(!preferences.IsMuted, nameof(preferences.IsMuted));
        Check(Math.Abs(preferences.VolumeWheelStepPercent - 2) < 0.000001, nameof(preferences.VolumeWheelStepPercent));
        Check(preferences.ThemeMode == AppThemeMode.System, nameof(preferences.ThemeMode));
        Check(preferences.TransparencyEnabled, nameof(preferences.TransparencyEnabled));
        Check(preferences.AccentColorHex is null, nameof(preferences.AccentColorHex));
        Check(File.Exists(cfgPath), "default preferences cfg exists");
        Check(File.ReadAllText(jsonPath) == legacyJson, "legacy preferences json retained unchanged");
        var defaultCfg = File.ReadAllText(cfgPath);
        Check(defaultCfg.Contains("version 1\n", StringComparison.Ordinal), "cfg version header");
        Check(defaultCfg.Contains("repeat_mode All\n", StringComparison.Ordinal), "cfg repeat mode");
        Check(defaultCfg.Contains("volume 0.8\n", StringComparison.Ordinal), "legacy json ignored");
    }

    private static void TestLibraryRootPathContainment()
    {
        var driveRoot = Path.GetPathRoot(Environment.SystemDirectory)
            ?? Path.GetPathRoot(Path.GetTempPath())
            ?? throw new InvalidOperationException("Unable to determine a drive root.");
        var musicRoot = Path.Combine(driveRoot, "MicaTunePathTests", "Music");
        var nestedFile = Path.Combine(musicRoot, "Album", "Song.mp3");

        Check(
            PathContainment.TryGetRelativePath(
                musicRoot,
                nestedFile,
                out var relativePath),
            "nested file is contained by root");
        Check(
            relativePath == Path.Combine("Album", "Song.mp3"),
            "nested file produces expected relative path");

        var driveRootFile = Path.Combine(driveRoot, "Music", "Song.mp3");
        Check(
            PathContainment.TryGetRelativePath(
                driveRoot,
                driveRootFile,
                out relativePath),
            "drive root contains child file");
        Check(
            relativePath == Path.Combine("Music", "Song.mp3"),
            "drive root produces expected relative path");

        var siblingRootFile = Path.Combine(
            driveRoot,
            "MicaTunePathTests",
            "Music2",
            "Song.mp3");
        Check(
            !PathContainment.TryGetRelativePath(
                musicRoot,
                siblingRootFile,
                out _),
            "sibling path with shared prefix is rejected");

        var differentDrive = driveRoot[0] == 'Z' ? 'Y' : 'Z';
        var otherDriveFile = $"{differentDrive}:\\Music\\Song.mp3";
        Check(
            !PathContainment.TryGetRelativePath(
                driveRoot,
                otherDriveFile,
                out _),
            "different drive is rejected");

        const string uncShareRoot = @"\\server\share\";
        const string uncFile = @"\\server\share\Music\Song.mp3";
        Check(
            PathContainment.TryGetRelativePath(
                uncShareRoot,
                uncFile,
                out relativePath),
            "UNC share root contains child file");
        Check(
            relativePath == Path.Combine("Music", "Song.mp3"),
            "UNC share root produces expected relative path");

        Check(
            !PathContainment.TryGetRelativePath(
                @"\\server\share",
                @"\\server\share2\Song.mp3",
                out _),
            "UNC share with shared prefix is rejected");
        Check(
            !PathContainment.TryGetRelativePath(
                musicRoot,
                musicRoot,
                out _),
            "root itself is rejected");

        var dotPrefixedName = Path.Combine(musicRoot, "..Song.mp3");
        Check(
            PathContainment.TryGetRelativePath(
                musicRoot,
                dotPrefixedName,
                out relativePath)
                && relativePath == "..Song.mp3",
            "file name beginning with two dots is accepted");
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
        Check(state.CurrentTrackId is null, "legacy playback track ignored");
        Check(Math.Abs(state.PositionSeconds) < 0.000001, "legacy playback position ignored");
        Check(File.Exists(cfgPath), "default playback cfg exists");
        Check(File.ReadAllText(jsonPath) == legacyJson, "legacy playback json retained unchanged");

        var savedState = new AppPlaybackState
        {
            CurrentTrackId = ulong.MaxValue,
            PositionSeconds = 42.75
        };
        var document = PlaybackStateConfigMapper.ToDocument(savedState);
        Check(
            ConfigFileTransaction.TryWriteDocument(cfgPath, document, out _),
            "playback cfg write");
        var reloaded = new PlaybackStateService(cfgPath).Load();
        Check(reloaded.CurrentTrackId == ulong.MaxValue, "playback numeric track id round trip");
        Check(Math.Abs(reloaded.PositionSeconds - 42.75) < 0.000001, "playback position round trip");

        var invalidDocument = new ConfigDocument(1);
        invalidDocument.Commands.Add(Command("current_track_id", ("0123456789abcdef", false)));
        Check(
            !PlaybackStateConfigMapper.TryMap(invalidDocument, out _, out _),
            "legacy non-decimal playback track id rejected");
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
            $"valid library v2 maps: {error}");
        Check(mapped.Roots.Count == 1, "mapped root count");
        Check(mapped.Roots[0].Id == ulong.MaxValue, "mapped ulong root id");
        Check(mapped.Tracks.Count == 2, "mapped track count");
        Check(
            mapped.Tracks[0].Id == 10 && mapped.Tracks[0].Position == 0,
            "track positions sort independent of line order");
        Check(mapped.Tracks[1].Id == 9 && mapped.Tracks[1].Position == 1, "second track position");

        Check(
            LibraryConfigMapper.TryToDocument(
                mapped,
                out var normalizedDocument,
                out var documentError),
            $"library state converts to v2 document: {documentError}");
        Check(
            ConfigFileTransaction.TryWriteDocument(cfgPath, normalizedDocument, out _),
            "library v2 cfg write");
        var cfgText = File.ReadAllText(cfgPath);
        Check(cfgText.StartsWith("version 2\n", StringComparison.Ordinal), "library cfg version 2");
        Check(
            cfgText.Contains(
                $"root {ulong.MaxValue} \"C:\\Music\\Root A\"\n",
                StringComparison.Ordinal),
            "ulong root canonical output");
        Check(
            cfgText.IndexOf("track 10 ", StringComparison.Ordinal)
                < cfgText.IndexOf("track 9 ", StringComparison.Ordinal),
            "track canonical output sorted by position");

        Check(
            ConfigFileTransaction.TryReadDocument(
                cfgPath,
                out var reloadedDocument,
                out _,
                out var readError),
            $"library v2 cfg read: {readError}");
        Check(
            LibraryConfigMapper.TryMap(reloadedDocument, out var reloaded, out var mapError),
            $"library v2 reload map: {mapError}");
        Check(reloaded.Tracks[0].Position == 0 && reloaded.Tracks[1].Position == 1, "library positions round trip");
        Check(reloaded.Tracks[0].RootId == ulong.MaxValue, "library ulong root reference round trip");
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
        Check(added.Count == 3, "three tracks added");
        Check(
            added.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.wav", "B.wav", "C.wav" }),
            "added track order is deterministic");
        Check(added.Single(track => track.FileName == "A.wav").Id == "0", "first track id 0");
        Check(added.Single(track => track.FileName == "B.wav").Id == "1", "second track id 1");
        Check(added.Single(track => track.FileName == "C.wav").Id == "2", "third track id 2");

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "2"), [0x01]);

        Check(service.RemoveTrack("1"), "remove middle track");
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "removed track cover deleted");
        var afterRemoval = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterRemoval.Count == 2, "two tracks remain after removal");
        Check(afterRemoval[0].Id == "0" && afterRemoval[1].Id == "2", "remaining track order");
        var afterRemovalCfg = File.ReadAllText(cfgPath);
        Check(afterRemovalCfg.Contains("track 0 0 0 ", StringComparison.Ordinal), "position 0 after removal");
        Check(afterRemovalCfg.Contains("track 2 0 1 ", StringComparison.Ordinal), "position 1 after removal");

        var restartedService = new LibraryService(cfgPath, coverCache);
        var readded = restartedService.AddFiles(new[] { songD });
        Check(readded.Count == 1 && readded[0].Id == "1", "smallest free track id reused");
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "reused id has no stale cover");
        var afterReuse = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterReuse.Count == 3, "track count after reuse");
        Check(afterReuse[2].FileName == "D.wav" && afterReuse[2].Id == "1", "reused track is appended");

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(coversDirectory, "2"), [0x01]);
        restartedService.ClearTracks();
        Check(!File.Exists(Path.Combine(coversDirectory, "0")), "clear deletes cover 0");
        Check(!File.Exists(Path.Combine(coversDirectory, "1")), "clear deletes cover 1");
        Check(!File.Exists(Path.Combine(coversDirectory, "2")), "clear deletes cover 2");

        var songE = CreateAudioFixture(musicDirectory, "E.wav");
        var afterClear = restartedService.AddFiles(new[] { songE });
        Check(afterClear.Count == 1 && afterClear[0].Id == "0", "track id resets after clear");
        var afterClearCfg = File.ReadAllText(cfgPath);
        Check(afterClearCfg.Contains("root 0 ", StringComparison.Ordinal), "root id resets after clear");

        File.WriteAllBytes(Path.Combine(coversDirectory, "0"), [0x01]);
        File.Delete(songE);
        var afterMissingFile = new LibraryService(cfgPath, coverCache).Restore();
        Check(afterMissingFile.Count == 0, "missing source removes track");
        Check(!File.Exists(Path.Combine(coversDirectory, "0")), "missing source removes cover cache");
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
        Check(!readResult, "corrupt cfg rejected");
        Check(!string.IsNullOrWhiteSpace(error), "corrupt cfg diagnostic");
        var defaults = new PreferencesService(preferencesPath).Load();
        Check(defaults.RepeatMode == RepeatMode.All, "corrupt cfg falls back to defaults");
        Check(File.ReadAllText(preferencesPath) == corrupt, "corrupt cfg not overwritten");

        var libraryPath = Path.Combine(directory, "library.cfg");
        const string versionOneLibrary =
            """
            version 1
            root a1b2c3d4 "C:\Music"
            track 0123456789abcdef a1b2c3d4 "Song.wav" "Song"
            """;
        File.WriteAllText(libraryPath, versionOneLibrary);
        var restored = new LibraryService(libraryPath).Restore();
        Check(restored.Count == 0, "library v1 is unsupported");
        Check(File.ReadAllText(libraryPath) == versionOneLibrary, "library v1 retained unchanged");

        var legacyDirectory = Path.Combine(directory, "legacy-library");
        Directory.CreateDirectory(legacyDirectory);
        var currentLibraryPath = Path.Combine(legacyDirectory, "library.cfg");
        var legacyLibraryPath = Path.Combine(legacyDirectory, "library.json");
        const string legacyLibrary = """{"roots":[],"tracks":[]}""";
        File.WriteAllText(legacyLibraryPath, legacyLibrary);
        var ignoredRestore = new LibraryService(currentLibraryPath).Restore();
        Check(ignoredRestore.Count == 0, "legacy library json ignored");
        Check(File.ReadAllText(legacyLibraryPath) == legacyLibrary, "legacy library json retained unchanged");
        Check(
            File.ReadAllText(currentLibraryPath).StartsWith("version 2\n", StringComparison.Ordinal),
            "default library v2 created without legacy migration");
    }

    private static void TestMapperValidation()
    {
        var invalidVersion = new ConfigDocument(1);
        Check(
            !LibraryConfigMapper.TryMap(invalidVersion, out _, out _),
            "library v1 document rejected by mapper");

        var duplicateRoot = new ConfigDocument(2);
        duplicateRoot.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicateRoot.Commands.Add(Command("root", ("0", false), ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicateRoot, out _, out _),
            "duplicate root id rejected");

        var duplicateTrack = new ConfigDocument(2);
        duplicateTrack.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicateTrack.Commands.Add(Command(
            "track",
            ("0", false),
            ("0", false),
            ("0", false),
            ("A.wav", true),
            ("A", true)));
        duplicateTrack.Commands.Add(Command(
            "track",
            ("0", false),
            ("0", false),
            ("1", false),
            ("B.wav", true),
            ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicateTrack, out _, out _),
            "duplicate track id rejected");

        var missingRoot = new ConfigDocument(2);
        missingRoot.Commands.Add(Command(
            "track",
            ("0", false),
            ("4", false),
            ("0", false),
            ("A.wav", true),
            ("A", true)));
        Check(
            !LibraryConfigMapper.TryMap(missingRoot, out _, out _),
            "track missing root rejected");

        var invalidPositions = new ConfigDocument(2);
        invalidPositions.Commands.Add(Command("root", ("0", false), ("A", true)));
        invalidPositions.Commands.Add(Command(
            "track",
            ("0", false),
            ("0", false),
            ("0", false),
            ("A.wav", true),
            ("A", true)));
        invalidPositions.Commands.Add(Command(
            "track",
            ("1", false),
            ("0", false),
            ("2", false),
            ("B.wav", true),
            ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(invalidPositions, out _, out _),
            "non-contiguous positions rejected");

        var duplicatePositions = new ConfigDocument(2);
        duplicatePositions.Commands.Add(Command("root", ("0", false), ("A", true)));
        duplicatePositions.Commands.Add(Command(
            "track",
            ("0", false),
            ("0", false),
            ("0", false),
            ("A.wav", true),
            ("A", true)));
        duplicatePositions.Commands.Add(Command(
            "track",
            ("1", false),
            ("0", false),
            ("0", false),
            ("B.wav", true),
            ("B", true)));
        Check(
            !LibraryConfigMapper.TryMap(duplicatePositions, out _, out _),
            "duplicate positions rejected");

        var overflowId = new ConfigDocument(2);
        overflowId.Commands.Add(Command("root", ("18446744073709551616", false), ("A", true)));
        Check(
            !LibraryConfigMapper.TryMap(overflowId, out _, out _),
            "ulong overflow rejected");

        var outOfOrder = new ConfigDocument(2);
        outOfOrder.Commands.Add(Command("root", ("3", false), ("A", true)));
        outOfOrder.Commands.Add(Command(
            "track",
            ("7", false),
            ("3", false),
            ("1", false),
            ("B.wav", true),
            ("B", true)));
        outOfOrder.Commands.Add(Command(
            "track",
            ("8", false),
            ("3", false),
            ("0", false),
            ("B.wav", true),
            ("B", true)));
        Check(
            LibraryConfigMapper.TryMap(outOfOrder, out var mapped, out _),
            "out-of-order positions accepted");
        Check(mapped.Tracks[0].Id == 8 && mapped.Tracks[1].Id == 7, "positions normalize list order");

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
            "invalid library state rejected before write");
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
            "folder-added tracks use persisted order");

        var restored = new LibraryService(cfgPath).Restore();
        Check(
            restored.Select(track => track.FileName)
                .SequenceEqual(new[] { "A.wav", "B.wav", "C.wav" }),
            "folder-added track order survives restart");
        Check(
            restored.Select(track => track.Id)
                .SequenceEqual(new[] { "0", "1", "2" }),
            "folder-added ids follow persisted positions");
    }

    private static void TestUnsupportedAudioExtensionsAreExcluded(string root)
    {
        Check(
            LibraryService.SupportedExtensions.SequenceEqual(
                new[] { ".mp3", ".flac", ".wav", ".m4a", ".aac" }),
            "supported extension whitelist matches Windows documented formats");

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
            "folder scan excludes Ogg and Opus");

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
            "file import excludes Ogg and Opus");
        Check(service.AddFiles(new[] { blockedOgg, blockedOpus }).Count == 0, "blocked formats are not added");
        Check(
            File.Exists(blockedOgg) && File.Exists(blockedOggUpper) && File.Exists(blockedOpus),
            "blocked source files remain untouched");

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
            "legacy library fixture writes");

        var coverCache = new CoverCacheService(existingCovers);
        File.WriteAllBytes(Path.Combine(existingCovers, "1"), [0x01]);
        File.WriteAllBytes(Path.Combine(existingCovers, "2"), [0x01]);
        File.WriteAllBytes(Path.Combine(existingCovers, "3"), [0x01]);

        var restored = new LibraryService(existingCfgPath, coverCache).Restore();
        Check(
            restored.Count == 1
                && restored[0].Id == "3"
                && restored[0].FileName == "keep.wav",
            "restore removes blocked formats and normalizes order");
        Check(
            !File.Exists(Path.Combine(existingCovers, "1"))
                && !File.Exists(Path.Combine(existingCovers, "2"))
                && File.Exists(Path.Combine(existingCovers, "3")),
            "restore removes cover cache for blocked formats");
        Check(
            File.Exists(keep) && File.Exists(legacyOgg) && File.Exists(legacyOpus),
            "restore does not delete source files");
        var existingCfg = File.ReadAllText(existingCfgPath);
        Check(
            existingCfg.Contains("track 3 0 0 ", StringComparison.Ordinal)
                && !existingCfg.Contains("legacy.ogg", StringComparison.Ordinal)
                && !existingCfg.Contains("legacy.opus", StringComparison.Ordinal),
            "restore persists only supported format entries");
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
            "cover cache path resolves");
        Check(
            string.Equals(resolved, coverPath, StringComparison.OrdinalIgnoreCase),
            "cover cache resolves expected file");
        Check(service.Delete("18446744073709551615"), "cover cache delete succeeds");
        Check(!File.Exists(coverPath), "cover cache file removed");
        Check(!service.TryGetExistingPath("18446744073709551615", out _), "deleted cover cache is absent");
        Check(!service.Delete("../outside"), "cover cache traversal rejected");
    }

    private static void TestActivationFileResolver(string root)
    {
        var directory = Path.Combine(root, "activation");
        Directory.CreateDirectory(directory);
        var supported = CreateAudioFixture(directory, "Activation Song.wav");
        var blocked = CreateAudioFixture(directory, "Blocked.ogg");
        var missing = Path.Combine(directory, "Missing.mp3");

        Check(
            ActivationFileResolver.TryGetFilePath($"\"{supported}\"") == supported,
            "activation resolver accepts quoted supported path");
        Check(
            ActivationFileResolver.TryGetFilePathFromCommandLine(
                new[] { "--flag", supported }) == supported,
            "activation resolver finds supported command-line path");
        Check(
            ActivationFileResolver.TryGetFilePath(
                $"\"{supported}\" \"{blocked}\"") == supported,
            "activation resolver extracts first quoted path");
        Check(
            ActivationFileResolver.TryGetFilePath(blocked) is null,
            "activation resolver rejects unsupported extension");
        Check(
            ActivationFileResolver.TryGetFilePath(missing) is null,
            "activation resolver rejects missing file");
        Check(
            ActivationFileResolver.TryGetFilePath("   ") is null,
            "activation resolver ignores empty arguments");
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
        Check(collection.TrackCount == 2, "library collection replaces all tracks");
        Check(collection.VisibleTrackCount == 2, "library collection initially shows all tracks");
        Check(collection.Contains(first) && collection.IndexOf(second) == 1, "library collection lookup and order");
        Check(
            collection.FindById("2") == second
                && collection.FindById("missing") is null,
            "library collection find by id");
        Check(changeCount == 1, "library collection replace raises one change");

        collection.ApplySearch("FLAC");
        Check(
            collection.SearchQuery == "FLAC"
                && collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == first,
            "library collection filter matches extension");
        collection.ApplySearch(@"artist\album");
        Check(
            collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == first,
            "library collection filter matches relative path");
        collection.ApplySearch("Beta");
        Check(
            collection.VisibleTrackCount == 1
                && collection.FilteredTracks[0] == second,
            "library collection filter matches file name");
        collection.ApplySearch("   ");
        Check(
            collection.SearchQuery.Length == 0
                && collection.VisibleTrackCount == 2,
            "library collection clears trimmed search");

        Check(collection.Add(new[] { third }), "library collection adds tracks");
        Check(
            collection.TrackCount == 3
                && collection.FindById("1") == third,
            "library collection keeps appended track");
        Check(collection.Remove(second), "library collection removes track");
        Check(collection.TrackCount == 2 && !collection.Contains(second), "library collection removal updates source");
        collection.Clear();
        Check(
            collection.TrackCount == 0
                && collection.VisibleTrackCount == 0
                && !collection.HasTracks,
            "library collection clear resets counts");

        var appearance = new AppearanceState();
        var preferences = new AppPreferences
        {
            ThemeMode = AppThemeMode.Dark,
            TransparencyEnabled = false,
            AccentColorHex = "#0078d4"
        };
        appearance.Load(preferences);
        Check(appearance.ThemeMode == AppThemeMode.Dark, "appearance state loads theme");
        Check(!appearance.TransparencyEnabled, "appearance state loads transparency");
        Check(appearance.AccentColorHex == "#0078D4", "appearance state normalizes accent");
        Check(appearance.ThemeModeLabel == "深色", "appearance state formats theme label");
        Check(!appearance.SetThemeMode(AppThemeMode.Dark), "appearance state ignores same theme");
        Check(appearance.SetThemeMode(AppThemeMode.Light), "appearance state changes theme");
        Check(appearance.SetTransparencyEnabled(true), "appearance state changes transparency");
        Check(appearance.SetAccentColor("#abcdef"), "appearance state changes accent");
        Check(!appearance.SetAccentColor("#ABCDEF"), "appearance state ignores same normalized accent");

        var savedPreferences = new AppPreferences();
        appearance.ApplyTo(savedPreferences);
        Check(savedPreferences.ThemeMode == AppThemeMode.Light, "appearance state applies theme");
        Check(savedPreferences.TransparencyEnabled, "appearance state applies transparency");
        Check(savedPreferences.AccentColorHex == "#ABCDEF", "appearance state applies accent");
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
