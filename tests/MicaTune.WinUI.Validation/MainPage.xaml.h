// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "MainPage.g.h"

namespace winrt::MicaTune::WinUI::Validation::implementation
{
    struct MainPage : MainPageT<MainPage>
    {
        MainPage();

        winrt::hstring StatusText() const
        {
            return m_statusText;
        }

        winrt::Windows::Foundation::IAsyncAction AsyncValidationButton_Click(
            winrt::Windows::Foundation::IInspectable const&,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

    private:
        winrt::hstring m_statusText{ L"Binding ready" };
    };
}

namespace winrt::MicaTune::WinUI::Validation::factory_implementation
{
    struct MainPage : MainPageT<MainPage, implementation::MainPage>
    {
    };
}
