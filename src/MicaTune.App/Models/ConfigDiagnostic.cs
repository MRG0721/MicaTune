// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Models;

public sealed record ConfigDiagnostic(
    int Code,
    int Severity,
    ulong Offset,
    ulong Length,
    uint Line,
    uint Column,
    string Message);
