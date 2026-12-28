// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "MainWindow.g.h"

namespace winrt::MicaTune::WinUI::Validation::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
    };
}

namespace winrt::MicaTune::WinUI::Validation::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
