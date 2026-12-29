// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using MicaTune.Models;

namespace MicaTune.ViewModels;

internal sealed class AppearanceState
{
    private AppThemeMode _themeMode;
    private bool _transparencyEnabled = true;
    private string? _accentColorHex;

    public AppThemeMode ThemeMode => _themeMode;

    public bool TransparencyEnabled => _transparencyEnabled;

    public string? AccentColorHex => _accentColorHex;

    public string ThemeModeLabel => _themeMode switch
    {
        AppThemeMode.Light => "浅色",
        AppThemeMode.Dark => "深色",
        _ => "跟随系统"
    };

    public void Load(AppPreferences preferences)
    {
        ArgumentNullException.ThrowIfNull(preferences);
        _themeMode = preferences.ThemeMode;
        _transparencyEnabled = preferences.TransparencyEnabled;
        _accentColorHex = AccentColorPalette.NormalizeHex(preferences.AccentColorHex);
    }

    public void ApplyTo(AppPreferences preferences)
    {
        ArgumentNullException.ThrowIfNull(preferences);
        preferences.ThemeMode = _themeMode;
        preferences.TransparencyEnabled = _transparencyEnabled;
        preferences.AccentColorHex = _accentColorHex;
    }

    public bool SetThemeMode(AppThemeMode mode)
    {
        if (_themeMode == mode)
        {
            return false;
        }

        _themeMode = mode;
        return true;
    }

    public bool SetTransparencyEnabled(bool enabled)
    {
        if (_transparencyEnabled == enabled)
        {
            return false;
        }

        _transparencyEnabled = enabled;
        return true;
    }

    public bool SetAccentColor(string? colorHex)
    {
        var normalized = AccentColorPalette.NormalizeHex(colorHex);
        if (string.Equals(_accentColorHex, normalized, StringComparison.Ordinal))
        {
            return false;
        }

        _accentColorHex = normalized;
        return true;
    }
}
