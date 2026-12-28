// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "pch.h"
#include "MainPage.xaml.h"

#if __has_include("MainPage.g.cpp")
#include "MainPage.g.cpp"
#endif

namespace winrt::MicaTune::WinUI::Validation::implementation
{
    MainPage::MainPage()
    {
        InitializeComponent();
    }

    winrt::Windows::Foundation::IAsyncAction MainPage::AsyncValidationButton_Click(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::RoutedEventArgs const&)
    {
        auto lifetime = get_strong();
        auto weak = get_weak();
        auto dispatcher = DispatcherQueue();
        AsyncValidationButton().IsEnabled(false);
        StatusTextBlock().Text(L"Async event running");
        co_await winrt::resume_after(std::chrono::milliseconds(350));
        dispatcher.TryEnqueue([weak]()
        {
            if (auto self = weak.get())
            {
                self->m_statusText = L"Async event completed";
                self->StatusTextBlock().Text(self->m_statusText);
                self->AsyncValidationButton().IsEnabled(true);
            }
        });
    }
}
