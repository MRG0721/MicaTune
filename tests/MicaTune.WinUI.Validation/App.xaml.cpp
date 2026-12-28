// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

namespace winrt::MicaTune::WinUI::Validation::implementation
{
    App::App()
    {
        InitializeComponent();
    }

    void App::OnLaunched(winrt::Microsoft::UI::Xaml::LaunchActivatedEventArgs const&)
    {
        m_window = winrt::make<MainWindow>();
        m_window.Activate();
    }
}
