// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using MicaTune.Models;
using MicaTune.Services;
using Windows.Foundation;
using Windows.UI.ViewManagement;

namespace MicaTune.Views;

public sealed partial class LicensesPage : UserControl
{
    private const double LicenseDocumentSlideDistance = 20;

    private readonly UISettings _uiSettings;

    public LicensesPage()
    {
        InitializeComponent();
        _uiSettings = new UISettings();
        LicenseList.ItemsSource = LicenseRegistry.Documents;
        LicenseList.SelectedIndex = 0;
        UpdateLicenseDocument(animate: false);
    }

    public event Action? BackRequested;

    public void PrepareForDisplay()
    {
        if (LicenseList.SelectedIndex < 0)
        {
            LicenseList.SelectedIndex = 0;
        }

        if (LicenseDocumentContent.Content is null)
        {
            UpdateLicenseDocument(animate: false);
        }
    }

    private void LicensesPage_Loaded(object sender, RoutedEventArgs e)
    {
        UpdateClip(LicensesBody, LicensesBody.ActualWidth, LicensesBody.ActualHeight);
        UpdateClip(
            LicenseDocumentViewport,
            LicenseDocumentViewport.ActualWidth,
            LicenseDocumentViewport.ActualHeight);
    }

    private void LicensesBackButton_Click(object sender, RoutedEventArgs e)
    {
        BackRequested?.Invoke();
    }

    private void LicenseList_SelectionChanged(
        object sender,
        SelectionChangedEventArgs e)
    {
        UpdateLicenseDocument(
            animate: LicenseDocumentViewport.IsLoaded && AnimationsEnabled());
    }

    private void LicensesBody_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        UpdateClip(LicensesBody, e.NewSize.Width, e.NewSize.Height);
    }

    private void LicenseDocumentViewport_SizeChanged(
        object sender,
        SizeChangedEventArgs e)
    {
        UpdateClip(LicenseDocumentViewport, e.NewSize.Width, e.NewSize.Height);
    }

    private void UpdateLicenseDocument(bool animate)
    {
        if (LicenseList.SelectedItem is not LicenseDocument document)
        {
            return;
        }

        var title = $"{document.Title} · {document.Subtitle}";
        string text;
        try
        {
            text = LicenseRegistry.LoadText(document);
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to load embedded license: {document.Id}", exception);
            text = "无法加载该内嵌许可证文档。";
        }

        var transitions = new TransitionCollection();
        if (animate)
        {
            transitions.Add(new ContentThemeTransition
            {
                VerticalOffset = LicenseDocumentSlideDistance
            });
        }

        LicenseDocumentContent.ContentTransitions = transitions;
        LicenseDocumentContent.Content = new LicenseDocumentView(title, text);
    }

    private bool AnimationsEnabled()
    {
        try
        {
            return _uiSettings.AnimationsEnabled;
        }
        catch
        {
            return true;
        }
    }

    private static void UpdateClip(UIElement element, double width, double height)
    {
        element.Clip = width > 0 && height > 0
            ? new RectangleGeometry
            {
                Rect = new Rect(0, 0, width, height)
            }
            : null;
    }
}
