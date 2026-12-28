// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Models;

public sealed class ConfigDocument
{
    public ConfigDocument()
    {
    }

    public ConfigDocument(uint version)
    {
        Version = version;
    }

    public uint Version { get; set; }

    public List<ConfigCommand> Commands { get; } = [];
}
