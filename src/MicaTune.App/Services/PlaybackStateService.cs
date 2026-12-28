// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using MicaTune.Models;

namespace MicaTune.Services;

public sealed class PlaybackStateService
{
    private readonly string _statePath;

    public PlaybackStateService()
        : this(AppPaths.PlaybackStatesPath)
    {
    }

    internal PlaybackStateService(string statePath)
    {
        _statePath = statePath;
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
            var directory = Path.GetDirectoryName(_statePath);
            if (!string.IsNullOrWhiteSpace(directory))
            {
                Directory.CreateDirectory(directory);
            }

            var document = PlaybackStateConfigMapper.ToDocument(state);
            if (!PlaybackStateConfigMapper.TryMap(
                    document,
                    out _,
                    out var validationError))
            {
                LogFailure(
                    "Failed to validate playback cache state before save.",
                    validationError);
                return;
            }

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
