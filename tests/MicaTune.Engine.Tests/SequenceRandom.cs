// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Engine.Tests;

internal sealed class SequenceRandom : Random
{
    private readonly Queue<int> _values = new();

    public int RemainingCount => _values.Count;

    public void Enqueue(params int[] values)
    {
        foreach (var value in values)
        {
            _values.Enqueue(value);
        }
    }

    public override int Next(int maxValue)
    {
        if (maxValue <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(maxValue));
        }

        if (!_values.TryDequeue(out var value))
        {
            throw new InvalidOperationException("No deterministic random value remains.");
        }

        if (value < 0 || value >= maxValue)
        {
            throw new InvalidOperationException(
                $"Random value {value} is outside [0, {maxValue}).");
        }

        return value;
    }
}
