// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Models;

public sealed class ConfigCommand
{
    public ConfigCommand()
    {
    }

    public ConfigCommand(string name)
    {
        Name = name ?? string.Empty;
    }

    public string Name { get; set; } = string.Empty;

    public List<ConfigArgument> Arguments { get; } = [];
}
