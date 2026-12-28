// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Engine;

public enum PlaybackSelectionResult
{
    NotInQueue,
    ReopenedSameTrack,
    LoadStarted,
    Superseded,
    LoadFailed
}
