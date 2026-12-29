// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Collections.ObjectModel;
using MicaTune.Models;

namespace MicaTune.ViewModels;

internal sealed class LibraryTrackCollection
{
    private readonly ObservableCollection<TrackItem> _tracks = [];
    private readonly ObservableCollection<TrackItem> _filteredTracks = [];
    private string _searchQuery = string.Empty;

    public event Action? Changed;

    public ObservableCollection<TrackItem> FilteredTracks => _filteredTracks;

    public IReadOnlyList<TrackItem> Tracks => _tracks;

    public bool HasTracks => _tracks.Count > 0;

    public bool HasVisibleTracks => _filteredTracks.Count > 0;

    public int TrackCount => _tracks.Count;

    public int VisibleTrackCount => _filteredTracks.Count;

    public string SearchQuery => _searchQuery;

    public void ReplaceAll(IEnumerable<TrackItem> tracks)
    {
        _tracks.Clear();
        foreach (var track in tracks)
        {
            _tracks.Add(track);
        }

        RebuildFilteredTracks();
        Changed?.Invoke();
    }

    public bool Add(IEnumerable<TrackItem> tracks)
    {
        var added = false;
        foreach (var track in tracks)
        {
            _tracks.Add(track);
            added = true;
        }

        if (!added)
        {
            return false;
        }

        RebuildFilteredTracks();
        Changed?.Invoke();
        return true;
    }

    public bool Remove(TrackItem track)
    {
        if (!_tracks.Remove(track))
        {
            return false;
        }

        RebuildFilteredTracks();
        Changed?.Invoke();
        return true;
    }

    public void Clear()
    {
        _tracks.Clear();
        _filteredTracks.Clear();
        Changed?.Invoke();
    }

    public void ApplySearch(string? query)
    {
        query ??= string.Empty;
        _searchQuery = query.Trim();
        RebuildFilteredTracks();
        Changed?.Invoke();
    }

    public bool Contains(TrackItem track) => _tracks.Contains(track);

    public int IndexOf(TrackItem track) => _tracks.IndexOf(track);

    public TrackItem? FindById(string? trackId)
    {
        if (string.IsNullOrEmpty(trackId))
        {
            return null;
        }

        return _tracks.FirstOrDefault(track =>
            string.Equals(track.Id, trackId, StringComparison.Ordinal));
    }

    private void RebuildFilteredTracks()
    {
        IEnumerable<TrackItem> matches = _tracks;
        if (!string.IsNullOrWhiteSpace(_searchQuery))
        {
            matches = matches.Where(track =>
                track.Title.Contains(_searchQuery, StringComparison.OrdinalIgnoreCase)
                || track.FileName.Contains(_searchQuery, StringComparison.OrdinalIgnoreCase)
                || track.RelativePath.Contains(_searchQuery, StringComparison.OrdinalIgnoreCase)
                || track.Extension.Contains(_searchQuery, StringComparison.OrdinalIgnoreCase));
        }

        _filteredTracks.Clear();
        foreach (var track in matches)
        {
            _filteredTracks.Add(track);
        }
    }
}
