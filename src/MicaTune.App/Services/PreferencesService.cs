// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using MicaTune.Models;

namespace MicaTune.Services;

public sealed class PreferencesService
{
    private readonly string _statePath;

    public PreferencesService()
        : this(AppPaths.AutoExecPath)
    {
    }

    internal PreferencesService(string statePath)
    {
        _statePath = statePath;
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
            var directory = Path.GetDirectoryName(_statePath);
            if (!string.IsNullOrWhiteSpace(directory))
            {
                Directory.CreateDirectory(directory);
            }

            var document = AppPreferencesConfigMapper.ToDocument(preferences);
            if (!AppPreferencesConfigMapper.TryMap(
                    document,
                    out _,
                    out var validationError))
            {
                LogFailure(
                    "Failed to validate user preferences before save.",
                    validationError);
                return;
            }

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
