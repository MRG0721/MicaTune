// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "pch.h"
#include "MainWindow.xaml.h"

#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

namespace winrt::MicaTune::WinUI::Validation::implementation
{
    MainWindow::MainWindow()
    {
        InitializeComponent();
    }
}
