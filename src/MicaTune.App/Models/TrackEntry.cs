// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Models;

public sealed class TrackEntry
{
    public ulong Id { get; set; }

    public ulong RootId { get; set; }

    public int Position { get; set; }

    public string RelativePath { get; set; } = string.Empty;

    public string Title { get; set; } = string.Empty;
}
