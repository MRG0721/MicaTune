// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Text.Json;
using System.Text.Json.Serialization;
using MPlayer.Models;

namespace MPlayer.Services;

public sealed class PreferencesService
{
    private static readonly JsonSerializerOptions _legacyJsonOptions =
        new(JsonSerializerDefaults.Web)
    {
        WriteIndented = true,
        Converters =
        {
            new JsonStringEnumConverter()
        }
    };

    private readonly string _statePath;
    private readonly string _legacyJsonPath;

    public PreferencesService()
        : this(AppPaths.AutoExecPath, AppPaths.LegacyAutoExecPath)
    {
    }

    internal PreferencesService(string statePath, string legacyJsonPath)
    {
        _statePath = statePath;
        _legacyJsonPath = legacyJsonPath;
    }

    public AppPreferences Load()
    {
        try
        {
            if (File.Exists(_statePath))
            {
                if (!ConfigFileTransaction.TryReadDocument(
                    _statePath,
                    out var document,
                    out _,
                    out var readError))
                {
                    LogFailure("Failed to read user preferences.", readError);
                    return new AppPreferences();
                }

                if (!AppPreferencesConfigMapper.TryMap(
                    document,
                    out var mappedPreferences,
                    out var mapError))
                {
                    LogFailure("Failed to map user preferences.", mapError);
                    return new AppPreferences();
                }

                return mappedPreferences;
            }

            if (File.Exists(_legacyJsonPath))
            {
                var json = File.ReadAllText(_legacyJsonPath);
                var preferences = JsonSerializer.Deserialize<AppPreferences>(
                    json,
                    _legacyJsonOptions);
                if (preferences is null)
                {
                    return new AppPreferences();
                }

                Save(preferences);
                return preferences;
            }

            var defaultPreferences = new AppPreferences();
            Save(defaultPreferences);
            return defaultPreferences;
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to load user preferences.", exception);
            return new AppPreferences();
        }
    }

    public void Save(AppPreferences preferences)
    {
        try
        {
            Directory.CreateDirectory(AppPaths.ConfigDirectory);
            var document = AppPreferencesConfigMapper.ToDocument(preferences);
            if (!ConfigFileTransaction.TryWriteDocument(
                _statePath,
                document,
                out var error))
            {
                LogFailure("Failed to save user preferences.", error);
            }
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to save user preferences.", exception);
        }
    }

    private static void LogFailure(string message, string error)
    {
        AppLog.Error(message, new InvalidOperationException(error));
    }
}
