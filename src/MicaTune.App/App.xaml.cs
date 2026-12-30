// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Microsoft.UI.Xaml;
using Microsoft.Windows.AppLifecycle;
using MicaTune.Services;

namespace MicaTune;

public partial class App : Application
{
    private const string SingleInstanceKey = "MicaTune.Main";

    private readonly object _activationGate = new();
    private AppInstance? _mainInstance;
    private string? _pendingFilePath;

    public static MicaTune.MainWindow? MainWindow { get; private set; }

    public App()
    {
        InitializeComponent();
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        AppLog.EnsureLogFile();

        var activationArguments = GetCurrentActivationArguments();
        _mainInstance = AppInstance.FindOrRegisterForKey(SingleInstanceKey);
        if (!_mainInstance.IsCurrent)
        {
            _ = RedirectToMainInstanceAsync(activationArguments);
            return;
        }

        _mainInstance.Activated += MainInstance_Activated;

        var initialFilePath = ActivationFileResolver.TryGetFilePath(args.Arguments)
            ?? ActivationFileResolver.TryGetFilePath(activationArguments)
            ?? ActivationFileResolver.TryGetFilePathFromCommandLine(
                Environment.GetCommandLineArgs().Skip(1));

        MainWindow = new MainWindow();
        MainWindow.Activate();

        if (initialFilePath is not null)
        {
            MainWindow.RequestOpenFile(initialFilePath);
        }

        string? pendingFilePath;
        lock (_activationGate)
        {
            pendingFilePath = _pendingFilePath;
            _pendingFilePath = null;
        }

        if (pendingFilePath is not null)
        {
            MainWindow.RequestOpenFile(pendingFilePath);
        }
    }

    private static AppActivationArguments? GetCurrentActivationArguments()
    {
        try
        {
            return AppInstance.GetCurrent().GetActivatedEventArgs();
        }
        catch (Exception exception)
        {
            AppLog.Error("Unable to read current app activation arguments.", exception);
            return null;
        }
    }

    private void MainInstance_Activated(
        object? sender,
        AppActivationArguments args)
    {
        var filePath = ActivationFileResolver.TryGetFilePath(args);
        if (filePath is null)
        {
            return;
        }

        var window = MainWindow;
        if (window is null)
        {
            lock (_activationGate)
            {
                _pendingFilePath = filePath;
            }

            return;
        }

        window.DispatcherQueue.TryEnqueue(() =>
        {
            window.Activate();
            window.RequestOpenFile(filePath);
        });
    }

    private async Task RedirectToMainInstanceAsync(
        AppActivationArguments? activationArguments)
    {
        try
        {
            if (_mainInstance is not null && activationArguments is not null)
            {
                await _mainInstance.RedirectActivationToAsync(activationArguments);
            }
        }
        catch (Exception exception)
        {
            AppLog.Error("Unable to redirect activation to the running instance.", exception);
        }
        finally
        {
            Exit();
        }
    }
}
