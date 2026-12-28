// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Text.Json;
using System.Text.Json.Serialization;
using MPlayer.Models;

namespace MPlayer.Services;

public sealed class PlaybackStateService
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

    public PlaybackStateService()
        : this(AppPaths.PlaybackStatesPath, AppPaths.LegacyPlaybackStatesPath)
    {
    }

    internal PlaybackStateService(string statePath, string legacyJsonPath)
    {
        _statePath = statePath;
        _legacyJsonPath = legacyJsonPath;
    }

    public AppPlaybackState Load()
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
                    LogFailure("Failed to read playback cache state.", readError);
                    return new AppPlaybackState();
                }

                if (!PlaybackStateConfigMapper.TryMap(
                    document,
                    out var mappedState,
                    out var mapError))
                {
                    LogFailure("Failed to map playback cache state.", mapError);
                    return new AppPlaybackState();
                }

                return mappedState;
            }

            if (File.Exists(_legacyJsonPath))
            {
                var json = File.ReadAllText(_legacyJsonPath);
                var state = JsonSerializer.Deserialize<AppPlaybackState>(
                    json,
                    _legacyJsonOptions);
                if (state is null)
                {
                    return new AppPlaybackState();
                }

                Save(state);
                return state;
            }

            var defaultState = new AppPlaybackState();
            Save(defaultState);
            return defaultState;
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to load playback cache state.", exception);
            return new AppPlaybackState();
        }
    }

    public void Save(AppPlaybackState state)
    {
        try
        {
            Directory.CreateDirectory(AppPaths.CacheDirectory);
            var document = PlaybackStateConfigMapper.ToDocument(state);
            if (!ConfigFileTransaction.TryWriteDocument(
                _statePath,
                document,
                out var error))
            {
                LogFailure("Failed to save playback cache state.", error);
            }
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to save playback cache state.", exception);
        }
    }

    private static void LogFailure(string message, string error)
    {
        AppLog.Error(message, new InvalidOperationException(error));
    }
}
