// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Models;

public sealed class ConfigArgument
{
    public ConfigArgument()
    {
    }

    public ConfigArgument(string value, bool quoted)
    {
        Value = value ?? string.Empty;
        Quoted = quoted;
    }

    public string Value { get; set; } = string.Empty;

    public bool Quoted { get; set; }
}
