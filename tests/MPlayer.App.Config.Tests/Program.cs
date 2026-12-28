// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Text.Json;
using MPlayer.Engine;
using MPlayer.Models;
using MPlayer.Services;

namespace MPlayer.App.Config.Tests;

internal static class Program
{
    private static int _checks;
    private static int _failures;

    private static void Check(bool condition, string expression, int line)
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

        TestPreferencesDefaultsAndMigration(directory.Path);
        TestPlaybackStateDefaultsAndMigration(directory.Path);
        TestLibraryMigrationAndPrecedence(directory.Path);
        TestCorruptCfgIsNotOverwritten(directory.Path);
        TestMapperValidation();

        if (_failures == 0)
        {
            Console.WriteLine($"PASS {_checks} checks");
            return 0;
        }

        Console.Error.WriteLine($"FAILED {_failures} of {_checks} checks");
        return 1;
    }

    private static void TestPreferencesDefaultsAndMigration(string root)
    {
        var defaultsDirectory = Path.Combine(root, "preferences-defaults");
        Directory.CreateDirectory(defaultsDirectory);
        var cfgPath = Path.Combine(defaultsDirectory, "autoexec.cfg");
        var jsonPath = Path.Combine(defaultsDirectory, "autoexec.json");

        var defaultsService = new PreferencesService(cfgPath, jsonPath);
        var defaults = defaultsService.Load();
        Check(defaults.RepeatMode == RepeatMode.All, nameof(defaults.RepeatMode), 63);
        Check(!defaults.Shuffle, nameof(defaults.Shuffle), 64);
        Check(Math.Abs(defaults.Volume - 0.8) < 0.000001, nameof(defaults.Volume), 65);
        Check(!defaults.IsMuted, nameof(defaults.IsMuted), 66);
        Check(Math.Abs(defaults.VolumeWheelStepPercent - 2) < 0.000001, nameof(defaults.VolumeWheelStepPercent), 67);
        Check(defaults.ThemeMode == AppThemeMode.System, nameof(defaults.ThemeMode), 68);
        Check(defaults.TransparencyEnabled, nameof(defaults.TransparencyEnabled), 69);
        Check(defaults.AccentColorHex is null, nameof(defaults.AccentColorHex), 70);
        Check(File.Exists(cfgPath), "default preferences cfg exists", 71);
        Check(!File.Exists(jsonPath), "default preferences json not created", 72);
        var defaultCfg = File.ReadAllText(cfgPath);
        Check(defaultCfg.Contains("version 1\n", StringComparison.Ordinal), "cfg version header", 74);
        Check(defaultCfg.Contains("repeat_mode All\n", StringComparison.Ordinal), "cfg repeat mode", 75);
        Check(defaultCfg.Contains("accent_color \"\"\n", StringComparison.Ordinal), "cfg empty accent", 76);

        var migrationDirectory = Path.Combine(root, "preferences-migration");
        Directory.CreateDirectory(migrationDirectory);
        var migrationCfg = Path.Combine(migrationDirectory, "autoexec.cfg");
        var migrationJson = Path.Combine(migrationDirectory, "autoexec.json");
        const string legacyJson =
            """
            {
              "repeatMode": "One",
              "shuffle": true,
              "volume": 0.35,
              "isMuted": true,
              "volumeWheelStepPercent": 5,
              "themeMode": "Dark",
              "transparencyEnabled": false,
              "accentColorHex": "#0078D4"
            }
            """;
        File.WriteAllText(migrationJson, legacyJson);

        var migrationService = new PreferencesService(migrationCfg, migrationJson);
        var migrated = migrationService.Load();
        Check(migrated.RepeatMode == RepeatMode.One, "migrated repeat mode", 99);
        Check(migrated.Shuffle, "migrated shuffle", 100);
        Check(Math.Abs(migrated.Volume - 0.35) < 0.000001, "migrated volume", 101);
        Check(migrated.IsMuted, "migrated muted", 102);
        Check(Math.Abs(migrated.VolumeWheelStepPercent - 5) < 0.000001, "migrated wheel step", 103);
        Check(migrated.ThemeMode == AppThemeMode.Dark, "migrated theme", 104);
        Check(!migrated.TransparencyEnabled, "migrated transparency", 105);
        Check(migrated.AccentColorHex == "#0078D4", "migrated accent", 106);
        Check(File.Exists(migrationCfg), "migrated cfg exists", 107);
        Check(File.Exists(migrationJson), "legacy json retained", 108);
        Check(File.ReadAllText(migrationJson) == legacyJson, "legacy json unchanged", 109);

        File.WriteAllText(migrationJson, "{\"volume\":0.1}");
        var reloaded = new PreferencesService(migrationCfg, migrationJson).Load();
        Check(Math.Abs(reloaded.Volume - 0.35) < 0.000001, "cfg takes precedence over legacy json", 113);
    }

    private static void TestPlaybackStateDefaultsAndMigration(string root)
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

        var state = new PlaybackStateService(cfgPath, jsonPath).Load();
        Check(state.CurrentTrackId == "0123456789abcdef", "migrated current track", 137);
        Check(Math.Abs(state.PositionSeconds - 42.75) < 0.000001, "migrated position", 138);
        Check(File.Exists(cfgPath), "playback cfg exists", 139);
        Check(File.Exists(jsonPath), "playback legacy json retained", 140);

        var defaultDirectory = Path.Combine(root, "playback-default");
        Directory.CreateDirectory(defaultDirectory);
        var defaultCfg = Path.Combine(defaultDirectory, "playback-states.cfg");
        var defaultJson = Path.Combine(defaultDirectory, "playback-states.json");
        var defaultState = new PlaybackStateService(defaultCfg, defaultJson).Load();
        Check(defaultState.CurrentTrackId is null, "default current track", 147);
        Check(defaultState.PositionSeconds == 0, "default position", 148);
        Check(File.Exists(defaultCfg), "default playback cfg exists", 149);
    }

    private static void TestLibraryMigrationAndPrecedence(string root)
    {
        var directory = Path.Combine(root, "library");
        var libraryRoot = Path.Combine(directory, "music");
        Directory.CreateDirectory(libraryRoot);
        var audioPath = Path.Combine(libraryRoot, "Song One.wav");
        File.WriteAllBytes(audioPath, [0x00, 0x01, 0x02]);

        var cfgPath = Path.Combine(directory, "library.cfg");
        var jsonPath = Path.Combine(directory, "library.json");
        var legacyState = new LibraryState
        {
            Roots =
            [
                new LibraryRoot
                {
                    Id = "a1b2c3d4",
                    Path = libraryRoot
                }
            ],
            Tracks =
            [
                new TrackEntry
                {
                    Id = "0123456789abcdef",
                    RootId = "a1b2c3d4",
                    RelativePath = "Song One.wav",
                    Title = "夜曲 One"
                }
            ]
        };
        File.WriteAllText(
            jsonPath,
            JsonSerializer.Serialize(
                legacyState,
                new JsonSerializerOptions(JsonSerializerDefaults.Web)
                {
                    WriteIndented = true
                }));

        var service = new LibraryService(cfgPath, jsonPath);
        var restored = service.Restore();
        Check(restored.Count == 1, "migrated library track count", 197);
        Check(restored[0].Id == "0123456789abcdef", "migrated track id", 198);
        Check(restored[0].Title == "夜曲 One", "migrated track title", 199);
        Check(File.Exists(cfgPath), "library cfg exists", 200);
        Check(File.Exists(jsonPath), "library legacy json retained", 201);
        var cfgText = File.ReadAllText(cfgPath);
        Check(cfgText.Contains("root a1b2c3d4 \"", StringComparison.Ordinal), "library root cfg", 203);
        Check(cfgText.Contains("track 0123456789abcdef a1b2c3d4 \"Song One.wav\" \"夜曲 One\"", StringComparison.Ordinal), "library track cfg", 204);

        service.ClearTracks();
        var reloaded = new LibraryService(cfgPath, jsonPath).Restore();
        Check(reloaded.Count == 0, "cfg takes precedence over library json", 207);
    }

    private static void TestCorruptCfgIsNotOverwritten(string root)
    {
        var directory = Path.Combine(root, "corrupt");
        Directory.CreateDirectory(directory);
        var path = Path.Combine(directory, "autoexec.cfg");
        const string corrupt = "version 1\nshuffle\n";
        File.WriteAllText(path, corrupt);

        var readResult = ConfigFileTransaction.TryReadDocument(
            path,
            out _,
            out _,
            out var error);
        Check(!readResult, "corrupt cfg rejected", 221);
        Check(!string.IsNullOrWhiteSpace(error), "corrupt cfg diagnostic", 222);
        Check(File.ReadAllText(path) == corrupt, "corrupt cfg not overwritten", 223);
    }

    private static void TestMapperValidation()
    {
        var document = new ConfigDocument(1);
        var command = new ConfigCommand("repeat_mode");
        command.Arguments.Add(new ConfigArgument("Off", quoted: false));
        document.Commands.Add(command);
        Check(
            AppPreferencesConfigMapper.TryMap(
                document,
                out var preferences,
                out _),
            "valid preference mapper",
            237);
        Check(preferences.RepeatMode == RepeatMode.Off, "mapped repeat mode", 238);

        var invalidDocument = new ConfigDocument(2);
        Check(
            !AppPreferencesConfigMapper.TryMap(
                invalidDocument,
                out _,
                out _),
            "unsupported preference version rejected",
            245);
    }

    private sealed class TemporaryDirectory : IDisposable
    {
        public TemporaryDirectory()
        {
            Path = System.IO.Path.Combine(
                System.IO.Path.GetTempPath(),
                $"MPlayerAppConfigTests-{Environment.ProcessId}-{Guid.NewGuid():N}");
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

