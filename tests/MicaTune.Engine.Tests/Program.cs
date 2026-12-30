// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.CompilerServices;
using MicaTune.Engine;

namespace MicaTune.Engine.Tests;

internal static class Program
{
    private static int _checks;
    private static int _failures;

    private static void Check(
        bool condition,
        string expression,
        [CallerLineNumber] int line = 0)
    {
        _checks++;
        if (condition)
        {
            return;
        }

        _failures++;
        Console.Error.WriteLine($"FAIL line {line}: {expression}");
    }

    private static async Task<int> Main()
    {
        try
        {
            await TestQueueAndEmptyOperations();
            await TestSelectionOpenReopenAndPendingSeek();
            await TestLoadingRaceAndFailures();
            await TestTogglePlayPauseAndEndReset();
            await TestLinearNavigationAndPreviousThreshold();
            await TestRepeatModesAndWrap();
            await TestShuffleHistoryAndReset();
            await TestMediaEndedBehavior();
            await TestSeekPositionAndDuration();
            await TestPlaybackStateAndPreferences();
            await TestMediaFailureAndQueueMutation();
            await TestSystemTransportAndDispose();
        }
        catch (Exception exception)
        {
            Console.Error.WriteLine(exception);
            return 1;
        }

        if (_failures == 0)
        {
            Console.WriteLine($"PASS {_checks} checks");
            return 0;
        }

        Console.Error.WriteLine($"FAILED {_failures} of {_checks} checks");
        return 1;
    }

    private static async Task TestQueueAndEmptyOperations()
    {
        var backend = new FakePlaybackBackend();
        using var engine = new PlaybackEngine(
            backend,
            2,
            isMuted: true,
            shuffle: true,
            RepeatMode.One);

        Check(Math.Abs(engine.Volume - 1) < 0.000001, "constructor clamps volume");
        Check(Math.Abs(backend.Volume - 1) < 0.000001, "constructor applies volume to backend");
        Check(engine.IsMuted && backend.IsMuted, "constructor applies mute state");
        Check(engine.Shuffle, "constructor applies shuffle state");
        Check(engine.RepeatMode == RepeatMode.One, "constructor applies repeat mode");
        Check(!engine.HasTracks && engine.TrackCount == 0, "new engine has empty queue");
        Check(Math.Abs(engine.ProgressValue) < 0.000001, "empty engine has zero progress");

        var first = Track("A");
        var second = Track("B");
        var third = Track("C");
        engine.SetQueue([first, second, third]);
        Check(engine.HasTracks && engine.TrackCount == 3, "queue count is updated");
        Check(engine.Tracks.SequenceEqual(new[] { first, second, third }), "queue order is preserved");

        var notInQueue = await engine.SelectTrackAsync(Track("Z"), autoplay: true, TimeSpan.Zero);
        Check(notInQueue == PlaybackSelectionResult.NotInQueue, "unknown track is rejected");
        Check(backend.SetSourceCalls.Count == 0, "unknown track does not touch backend");
        Check(engine.CurrentTrack is null, "unknown track does not become current");

        var nextSelected = await engine.NextAsync();
        Check(nextSelected, "next without current selects first track");
        Check(engine.CurrentTrack == first, "next without current uses queue head");
        Check(backend.SetSourceCalls.SequenceEqual(new[] { first.FilePath }), "next loads first source");

        engine.ClearQueue();
        Check(!engine.HasTracks && engine.TrackCount == 0, "clear queue empties tracks");
        Check(engine.CurrentTrack is null, "clear queue clears current track");
        Check(backend.ClearSourceCalls == 1, "clear queue clears backend source");
        Check(backend.TransportStatusUpdates.LastOrDefault() is false, "clear queue updates transport");

        await engine.TogglePlayPauseAsync();
        await engine.PlayAllAsync();
        Check(!await engine.NextAsync(), "empty queue next returns false");
        Check(backend.SetSourceCalls.Count == 1, "empty queue operations do not load sources");
    }

    private static async Task TestSelectionOpenReopenAndPendingSeek()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(120)
        };
        using var engine = CreateEngine(backend);
        var first = Track("A");
        var second = Track("B");
        engine.SetQueue([first, second]);

        var stateChanges = 0;
        var playingChanges = new List<bool>();
        var openedTracks = new List<(TrackData Track, TimeSpan Duration)>();
        engine.StateChanged += () => stateChanges++;
        engine.PlayingChanged += playing => playingChanges.Add(playing);
        engine.TrackOpened += (track, duration) => openedTracks.Add((track, duration));

        await engine.PlayAllAsync();
        Check(engine.IsBusy, "play all starts asynchronous load");
        Check(engine.CurrentTrack == first, "play all selects queue head");
        Check(backend.SetSourceCalls.SequenceEqual(new[] { first.FilePath }), "play all loads first path");
        Check(backend.PauseCalls == 1, "new selection pauses backend");
        Check(backend.PlayCalls == 0, "play all does not play before media opens");
        Check(openedTracks.Count == 0, "media open event is required before playback");
        Check(stateChanges > 0, "selection raises state changes");

        backend.RaiseMediaOpened();
        Check(!engine.IsBusy, "media opened clears busy state");
        Check(engine.Duration == TimeSpan.FromSeconds(120), "media opened captures duration");
        Check(Math.Abs(engine.Position.TotalMilliseconds) < 0.000001, "new track starts at zero");
        Check(backend.MetadataUpdates.SequenceEqual(new[] { first }), "media opened updates metadata");
        Check(openedTracks.Count == 1, "track opened event fires once");
        Check(openedTracks[0].Track == first, "track opened reports current track");
        Check(openedTracks[0].Duration == TimeSpan.FromSeconds(120), "track opened reports duration");
        Check(backend.PlayCalls == 1, "pending autoplay starts backend");
        Check(engine.IsPlaying, "engine reports playing after backend state event");
        Check(playingChanges.SequenceEqual(new[] { true }), "playing event reports true");
        Check(backend.TransportStatusUpdates.LastOrDefault(), "transport status reports playing");

        var sourceCalls = backend.SetSourceCalls.Count;
        var saves = 0;
        engine.StateSaveRequested += () => saves++;
        var reopened = await engine.SelectTrackAsync(
            first,
            autoplay: false,
            TimeSpan.FromSeconds(25));
        Check(reopened == PlaybackSelectionResult.ReopenedSameTrack, "same source is reopened");
        Check(backend.SetSourceCalls.Count == sourceCalls, "reopen does not reload source");
        Check(engine.Position == TimeSpan.FromSeconds(25), "reopen seeks to requested position");
        Check(backend.PositionRequests.Last() == TimeSpan.FromSeconds(25), "reopen forwards seek to backend");
        Check(saves == 1, "reopen requests state save");

        var clamped = await engine.SelectTrackAsync(
            first,
            autoplay: false,
            TimeSpan.FromSeconds(300));
        Check(clamped == PlaybackSelectionResult.ReopenedSameTrack, "clamped reopen reuses source");
        Check(engine.Position == TimeSpan.FromSeconds(120), "reopen clamps position to duration");
        Check(backend.PositionRequests.Last() == TimeSpan.FromSeconds(120), "clamped reopen forwards clamp");

        var selectSecond = await engine.SelectTrackAsync(
            second,
            autoplay: false,
            TimeSpan.FromSeconds(300));
        Check(selectSecond == PlaybackSelectionResult.LoadStarted, "second track starts loading");
        Check(engine.CurrentTrack == second, "second track becomes current");
        Check(engine.IsBusy, "second track is busy before open");
        Check(engine.Position == TimeSpan.Zero && engine.Duration == TimeSpan.Zero, "new load resets timing");
        Check(backend.SetSourceCalls.Last() == second.FilePath, "second track path is loaded");
        Check(backend.PlayCalls == 1, "paused selection does not autoplay");

        backend.RaiseMediaOpened();
        var endClamp = TimeSpan.FromSeconds(120) - TimeSpan.FromMilliseconds(50);
        Check(!engine.IsBusy, "second track open clears busy state");
        Check(engine.Position == endClamp, "pending seek falls back before media end");
        Check(backend.PositionRequests.Last() == endClamp, "pending end clamp reaches backend");
        Check(backend.PlayCalls == 1, "paused selection stays paused after open");
        Check(backend.MetadataUpdates.Last() == second, "second metadata update uses second track");
    }

    private static async Task TestLoadingRaceAndFailures()
    {
        var raceBackend = new FakePlaybackBackend
        {
            HoldSetSource = true,
            Duration = TimeSpan.FromSeconds(10)
        };
        using var raceEngine = CreateEngine(raceBackend);
        var first = Track("A");
        var second = Track("B");
        raceEngine.SetQueue([first, second]);

        var openFailures = 0;
        raceEngine.OpenFailed += (_, _) => openFailures++;
        var loadFirst = raceEngine.SelectTrackAsync(first, autoplay: true, TimeSpan.Zero);
        var loadSecond = raceEngine.SelectTrackAsync(second, autoplay: true, TimeSpan.Zero);
        Check(raceBackend.PendingSourceCompletions.Count == 2, "both source loads are held");
        Check(raceEngine.CurrentTrack == second, "latest selection becomes current");

        raceBackend.CompletePendingSource(0);
        var firstResult = await loadFirst;
        Check(firstResult == PlaybackSelectionResult.Superseded, "older load reports superseded");
        Check(openFailures == 0, "superseded load does not report open failure");
        raceBackend.RaiseMediaOpened();
        Check(raceEngine.IsBusy, "stale media open is ignored");
        Check(raceBackend.MetadataUpdates.Count == 0, "stale media open does not update metadata");

        raceBackend.CompletePendingSource(1);
        var secondResult = await loadSecond;
        Check(secondResult == PlaybackSelectionResult.LoadStarted, "latest load reports started");
        Check(raceEngine.IsBusy, "latest load remains busy until open");
        raceBackend.RaiseMediaOpened();
        Check(!raceEngine.IsBusy, "latest media open completes load");
        Check(raceEngine.CurrentTrack == second, "latest selection remains current");
        Check(raceBackend.MetadataUpdates.SequenceEqual(new[] { second }), "latest metadata is applied");
        Check(raceBackend.PlayCalls == 1, "latest autoplay starts once");

        var outOfOrderBackend = new FakePlaybackBackend
        {
            HoldSetSource = true,
            Duration = TimeSpan.FromSeconds(10)
        };
        using var outOfOrderEngine = CreateEngine(outOfOrderBackend);
        outOfOrderEngine.SetQueue([first, second]);
        var outOfOrderFirst = outOfOrderEngine.SelectTrackAsync(
            first,
            autoplay: true,
            TimeSpan.Zero);
        var outOfOrderSecond = outOfOrderEngine.SelectTrackAsync(
            second,
            autoplay: true,
            TimeSpan.Zero);
        var firstSourceVersion = outOfOrderBackend.SetSourceVersions[0];
        var secondSourceVersion = outOfOrderBackend.SetSourceVersions[1];
        Check(
            firstSourceVersion != secondSourceVersion,
            "each source load receives a distinct version");

        outOfOrderBackend.CompletePendingSource(1);
        Check(
            await outOfOrderSecond == PlaybackSelectionResult.LoadStarted,
            "newer load completes first");
        Check(
            outOfOrderBackend.CurrentSourcePath == second.FilePath
                && outOfOrderBackend.ActiveSourceVersion == secondSourceVersion,
            "newer source becomes backend active source");

        outOfOrderBackend.CompletePendingSource(0);
        Check(
            await outOfOrderFirst == PlaybackSelectionResult.Superseded,
            "older load remains superseded after newer completion");
        Check(
            outOfOrderBackend.CurrentSourcePath == second.FilePath
                && outOfOrderBackend.ActiveSourceVersion == secondSourceVersion,
            "stale completion does not overwrite newer backend source");

        outOfOrderBackend.RaiseMediaOpenedForVersion(firstSourceVersion);
        Check(
            outOfOrderEngine.IsBusy,
            "late media-open event from older source is ignored");
        Check(
            outOfOrderBackend.MetadataUpdates.Count == 0,
            "late older media-open event does not update metadata");

        outOfOrderBackend.RaiseMediaOpened();
        Check(!outOfOrderEngine.IsBusy, "newer tagged media-open completes load");
        Check(
            outOfOrderEngine.CurrentTrack == second,
            "newer tagged media-open keeps latest track current");
        Check(
            outOfOrderBackend.MetadataUpdates.SequenceEqual(new[] { second }),
            "newer tagged media-open applies latest metadata");
        Check(outOfOrderBackend.PlayCalls == 1, "newer tagged media-open autoplays once");

        var failure = new IOException("source not found");
        var failingBackend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10),
            SetSourceException = failure
        };
        using var failingEngine = CreateEngine(failingBackend);
        failingEngine.SetQueue([first]);
        TrackData? failedTrack = null;
        Exception? observedFailure = null;
        var failureStateChanges = 0;
        failingEngine.OpenFailed += (track, exception) =>
        {
            failedTrack = track;
            observedFailure = exception;
        };
        failingEngine.StateChanged += () => failureStateChanges++;

        var failedResult = await failingEngine.SelectTrackAsync(
            first,
            autoplay: true,
            TimeSpan.FromSeconds(3));
        Check(failedResult == PlaybackSelectionResult.LoadFailed, "source exception reports load failed");
        Check(!failingEngine.IsBusy, "load failure clears busy state");
        Check(failedTrack == first, "load failure reports track");
        Check(ReferenceEquals(observedFailure, failure), "load failure reports exception");
        Check(failureStateChanges > 0, "load failure raises state change");
        Check(failingBackend.SetSourceCalls.Count == 1, "load failure calls backend once");

        failingBackend.SetSourceException = null;
        await failingEngine.TogglePlayPauseAsync();
        Check(
            failingBackend.SetSourceCalls.Count == 2,
            "toggle after load failure reloads current source");
        Check(
            failingEngine.IsBusy,
            "toggle after load failure marks retry as busy");
        Check(
            failingEngine.CurrentTrack == first,
            "toggle after load failure keeps current track");
        Check(
            failingBackend.PlayCalls == 0,
            "retry waits for media open before autoplay");

        failingBackend.RaiseMediaOpened();
        Check(
            failingEngine.Position == TimeSpan.FromSeconds(3),
            "retry preserves pending start position");
        Check(
            failingBackend.PlayCalls == 1,
            "retry autoplays after media open");
        Check(
            failingEngine.IsPlaying,
            "retry reports playing after media open");

        var preOpenFailureBackend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var preOpenFailureEngine = CreateEngine(preOpenFailureBackend);
        preOpenFailureEngine.SetQueue([first]);
        Check(
            await preOpenFailureEngine.SelectTrackAsync(first, true, TimeSpan.Zero)
                == PlaybackSelectionResult.LoadStarted,
            "pre-open failure fixture starts loading");
        Check(preOpenFailureEngine.IsBusy, "pre-open failure fixture is busy");

        preOpenFailureBackend.RaiseMediaFailed("open failed");
        Check(!preOpenFailureEngine.IsBusy, "pre-open media failure clears busy state");

        await preOpenFailureEngine.TogglePlayPauseAsync();
        Check(
            preOpenFailureBackend.SetSourceCalls.Count == 2,
            "toggle after pre-open media failure reloads current source");
        Check(preOpenFailureEngine.IsBusy, "pre-open failure retry becomes busy");
        Check(
            preOpenFailureBackend.PlayCalls == 0,
            "pre-open failure retry waits for media open");
        preOpenFailureBackend.RaiseMediaOpened();
        Check(
            preOpenFailureBackend.PlayCalls == 1 && preOpenFailureEngine.IsPlaying,
            "pre-open failure retry autoplays after media open");

        var raceFailureBackend = new FakePlaybackBackend
        {
            HoldSetSource = true
        };
        using var raceFailureEngine = CreateEngine(raceFailureBackend);
        raceFailureEngine.SetQueue([first, second]);
        var supersededFailures = 0;
        raceFailureEngine.OpenFailed += (_, _) => supersededFailures++;
        var supersededLoad = raceFailureEngine.SelectTrackAsync(first, true, TimeSpan.Zero);
        var winnerLoad = raceFailureEngine.SelectTrackAsync(second, true, TimeSpan.Zero);
        raceFailureBackend.CompletePendingSource(0, new IOException("stale failure"));
        Check(
            await supersededLoad == PlaybackSelectionResult.Superseded,
            "stale exception reports superseded");
        Check(supersededFailures == 0, "stale exception does not report failure");
        raceFailureBackend.CompletePendingSource(1);
        Check(await winnerLoad == PlaybackSelectionResult.LoadStarted, "winner loads after stale exception");

        var disposeBackend = new FakePlaybackBackend
        {
            HoldSetSource = true
        };
        var disposeEngine = CreateEngine(disposeBackend);
        disposeEngine.SetQueue([first]);
        var pendingLoad = disposeEngine.SelectTrackAsync(first, true, TimeSpan.Zero);
        disposeEngine.Dispose();
        disposeBackend.CompletePendingSource(0);
        Check(await pendingLoad == PlaybackSelectionResult.Superseded, "dispose supersedes pending load");
        Check(disposeBackend.CurrentSourcePath is null, "dispose prevents stale source completion");
        Check(disposeBackend.DisposeCalls == 1, "dispose releases backend");
        Check(
            await disposeEngine.SelectTrackAsync(first, true, TimeSpan.Zero)
                == PlaybackSelectionResult.Superseded,
            "disposed engine rejects selections");
        Check(disposeBackend.SetSourceCalls.Count == 1, "disposed engine does not touch backend");

        var clearBackend = new FakePlaybackBackend
        {
            HoldSetSource = true
        };
        using var clearEngine = CreateEngine(clearBackend);
        clearEngine.SetQueue([first]);
        var pendingClearLoad = clearEngine.SelectTrackAsync(
            first,
            autoplay: true,
            TimeSpan.Zero);
        clearEngine.ClearQueue();
        clearBackend.CompletePendingSource(0);
        Check(
            await pendingClearLoad == PlaybackSelectionResult.Superseded,
            "clearing queue supersedes pending source load");
        Check(
            clearBackend.CurrentSourcePath is null,
            "clearing queue prevents stale source completion");
    }

    private static async Task TestTogglePlayPauseAndEndReset()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(100)
        };
        using var engine = CreateEngine(backend);
        engine.SetQueue([Track("A"), Track("B")]);
        var playingChanges = new List<bool>();
        engine.PlayingChanged += playing => playingChanges.Add(playing);

        await engine.TogglePlayPauseAsync();
        Check(engine.IsBusy, "toggle without current selects first track");
        Check(backend.SetSourceCalls.Count == 1, "toggle loads first source");
        Check(backend.PlayCalls == 0, "toggle waits for media open");

        await engine.TogglePlayPauseAsync();
        Check(backend.SetSourceCalls.Count == 1, "toggle before open does not reload source");
        Check(backend.PlayCalls == 0, "toggle before open only marks pending autoplay");

        backend.RaiseMediaOpened();
        Check(backend.PlayCalls == 1, "pending autoplay starts after open");
        Check(engine.IsPlaying, "engine is playing after open");
        Check(playingChanges.SequenceEqual(new[] { true }), "playing event fires on start");

        var pauses = backend.PauseCalls;
        await engine.TogglePlayPauseAsync();
        Check(backend.PauseCalls == pauses + 1, "toggle playing track pauses backend");
        Check(!engine.IsPlaying, "pause state reaches engine");
        Check(playingChanges.SequenceEqual(new[] { true, false }), "playing event fires on pause");
        Check(backend.TransportStatusUpdates.LastOrDefault() is false, "pause updates transport status");

        backend.RaisePosition(TimeSpan.FromMilliseconds(99_950));
        var plays = backend.PlayCalls;
        await engine.TogglePlayPauseAsync();
        Check(backend.PositionRequests.Last() == TimeSpan.Zero, "near-end play resets position");
        Check(engine.Position == TimeSpan.Zero, "near-end play updates engine position");
        Check(backend.PlayCalls == plays + 1, "near-end play resumes backend");
        Check(engine.IsPlaying, "near-end play reports playing");
    }

    private static async Task TestLinearNavigationAndPreviousThreshold()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var engine = CreateEngine(backend, RepeatMode.Off);
        var first = Track("A");
        var second = Track("B");
        var third = Track("C");
        engine.SetQueue([first, second, third]);

        await SelectAndOpenAsync(engine, backend, first);
        Check(engine.CurrentTrack == first && !engine.IsPlaying, "paused initial selection");
        Check(await engine.NextAsync(), "next moves to second track");
        Check(engine.CurrentTrack == second, "second track selected");
        Check(backend.SetSourceCalls.Last() == second.FilePath, "second source requested");
        backend.RaiseMediaOpened();
        Check(engine.IsPlaying, "next autoplays second track");

        Check(await engine.NextAsync(), "next moves to third track");
        Check(engine.CurrentTrack == third, "third track selected");
        backend.RaiseMediaOpened();

        var sourceCalls = backend.SetSourceCalls.Count;
        Check(!await engine.NextAsync(), "next at end stops in repeat off");
        Check(engine.CurrentTrack == third, "end navigation keeps current track");
        Check(backend.SetSourceCalls.Count == sourceCalls, "end navigation does not load source");

        await engine.PreviousAsync();
        Check(engine.CurrentTrack == second, "previous moves to second track");
        Check(backend.SetSourceCalls.Last() == second.FilePath, "previous requests second source");
        backend.RaiseMediaOpened();

        backend.RaisePosition(TimeSpan.FromSeconds(3.5));
        var saves = 0;
        var stateChanges = 0;
        engine.StateSaveRequested += () => saves++;
        engine.StateChanged += () => stateChanges++;
        sourceCalls = backend.SetSourceCalls.Count;
        await engine.PreviousAsync();
        Check(engine.CurrentTrack == second, "previous after three seconds stays on track");
        Check(engine.Position == TimeSpan.Zero, "previous after three seconds rewinds");
        Check(backend.PositionRequests.Last() == TimeSpan.Zero, "rewind forwards zero position");
        Check(backend.SetSourceCalls.Count == sourceCalls, "rewind does not reload source");
        Check(saves == 1, "rewind requests state save");
        Check(stateChanges > 0, "rewind raises state change");

        await engine.PreviousAsync();
        Check(engine.CurrentTrack == first, "previous at start moves to first track");
        backend.RaiseMediaOpened();

        sourceCalls = backend.SetSourceCalls.Count;
        saves = 0;
        await engine.PreviousAsync();
        Check(engine.CurrentTrack == first, "previous at queue start stays on first track");
        Check(engine.Position == TimeSpan.Zero, "previous at queue start stays at zero");
        Check(backend.SetSourceCalls.Count == sourceCalls, "queue start previous does not reload");
        Check(saves == 0, "queue start previous does not request save");
    }

    private static async Task TestRepeatModesAndWrap()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var engine = CreateEngine(backend, RepeatMode.All);
        var first = Track("A");
        var second = Track("B");
        var third = Track("C");
        engine.SetQueue([first, second, third]);

        await SelectAndOpenAsync(engine, backend, third, autoplay: true);
        Check(await engine.NextAsync(), "repeat all wraps at end");
        Check(engine.CurrentTrack == first, "repeat all wraps to first track");
        backend.RaiseMediaOpened();

        engine.CycleRepeatMode();
        Check(engine.RepeatMode == RepeatMode.One, "repeat cycle all to one");
        Check(await engine.NextAsync(), "manual next still advances in repeat one");
        Check(engine.CurrentTrack == second, "repeat one manual next selects second");
        backend.RaiseMediaOpened();

        engine.CycleRepeatMode();
        Check(engine.RepeatMode == RepeatMode.Off, "repeat cycle one to off");
        await SelectAndOpenAsync(engine, backend, third, autoplay: true);
        var sourceCalls = backend.SetSourceCalls.Count;
        Check(!await engine.NextAsync(), "repeat off stops at queue end");
        Check(engine.CurrentTrack == third, "repeat off keeps final track");
        Check(backend.SetSourceCalls.Count == sourceCalls, "repeat off end does not reload");

        engine.CycleRepeatMode();
        Check(engine.RepeatMode == RepeatMode.All, "repeat cycle off to all");
        Check(await engine.NextAsync(), "repeat all resumes wrapping");
        Check(engine.CurrentTrack == first, "repeat all returns to queue head");
    }

    private static async Task TestShuffleHistoryAndReset()
    {
        var random = new SequenceRandom();
        random.Enqueue(2, 0, 0, 0, 0);
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var engine = CreateEngine(
            backend,
            RepeatMode.Off,
            shuffle: true,
            random: random);
        var first = Track("A");
        var second = Track("B");
        var third = Track("C");
        var fourth = Track("D");
        engine.SetQueue([first, second, third, fourth]);

        await SelectAndOpenAsync(engine, backend, first);
        Check(await engine.NextAsync(), "shuffle first next succeeds");
        Check(engine.CurrentTrack == fourth, "shuffle obeys deterministic first candidate");
        backend.RaiseMediaOpened();

        Check(await engine.NextAsync(), "shuffle second next succeeds");
        Check(engine.CurrentTrack == second, "shuffle excludes visited tracks");
        backend.RaiseMediaOpened();

        Check(await engine.NextAsync(), "shuffle third next succeeds");
        Check(engine.CurrentTrack == third, "shuffle reaches final remaining candidate");
        backend.RaiseMediaOpened();

        var sourceCalls = backend.SetSourceCalls.Count;
        Check(!await engine.NextAsync(), "shuffle repeat off stops when history is exhausted");
        Check(engine.CurrentTrack == third, "exhausted shuffle keeps current track");
        Check(backend.SetSourceCalls.Count == sourceCalls, "exhausted shuffle does not reload");

        await engine.PreviousAsync();
        Check(engine.CurrentTrack == second, "previous ignores shuffle order");
        backend.RaiseMediaOpened();
        Check(await engine.NextAsync(), "shuffle can revisit previous track");
        Check(engine.CurrentTrack == third, "removed history entry becomes candidate");
        backend.RaiseMediaOpened();

        engine.CycleRepeatMode();
        Check(engine.RepeatMode == RepeatMode.All, "shuffle repeat mode switched to all");
        Check(await engine.NextAsync(), "shuffle repeat all resets history");
        Check(engine.CurrentTrack == first, "shuffle reset chooses deterministic candidate");
        Check(random.RemainingCount == 0, "all deterministic random values were consumed");

        engine.ToggleShuffle();
        Check(!engine.Shuffle, "shuffle toggles off");
        engine.ToggleShuffle();
        Check(engine.Shuffle, "shuffle toggles back on");
    }

    private static async Task TestMediaEndedBehavior()
    {
        var oneBackend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using (var oneEngine = CreateEngine(oneBackend, RepeatMode.One))
        {
            var first = Track("A");
            oneEngine.SetQueue([first, Track("B")]);
            await SelectAndOpenAsync(oneEngine, oneBackend, first, autoplay: true);
            oneBackend.RaisePosition(TimeSpan.FromSeconds(9));
            oneBackend.RaiseMediaEnded();
            Check(oneEngine.CurrentTrack == first, "repeat one keeps current track");
            Check(oneEngine.Position == TimeSpan.Zero, "repeat one rewinds position");
            Check(oneBackend.PlayCalls == 2, "repeat one replays backend");
        }

        var allBackend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using (var allEngine = CreateEngine(allBackend, RepeatMode.All))
        {
            var first = Track("A");
            var second = Track("B");
            var third = Track("C");
            allEngine.SetQueue([first, second, third]);
            await SelectAndOpenAsync(allEngine, allBackend, third, autoplay: true);
            allBackend.RaiseMediaEnded();
            Check(allEngine.CurrentTrack == first, "repeat all advances from end to head");
            Check(allBackend.SetSourceCalls.Count == 2, "repeat all loads next source");
            Check(allEngine.IsBusy, "repeat all waits for next media open");
            allBackend.RaiseMediaOpened();
            Check(allBackend.PlayCalls == 2, "repeat all autoplays next track");
            Check(allEngine.IsPlaying, "repeat all reports playing after open");
        }

        var offBackend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using (var offEngine = CreateEngine(offBackend, RepeatMode.Off))
        {
            var first = Track("A");
            var second = Track("B");
            offEngine.SetQueue([first, second]);
            await SelectAndOpenAsync(offEngine, offBackend, second, autoplay: true);
            var saves = 0;
            var stateChanges = 0;
            offEngine.StateSaveRequested += () => saves++;
            offEngine.StateChanged += () => stateChanges++;
            offBackend.RaisePosition(TimeSpan.FromSeconds(9));
            offBackend.RaiseMediaEnded();
            Check(offEngine.CurrentTrack == second, "repeat off keeps final track");
            Check(offEngine.Position == TimeSpan.Zero, "repeat off resets position at end");
            Check(!offEngine.IsPlaying, "repeat off reports stopped at end");
            Check(offBackend.PlayCalls == 1, "repeat off does not replay at end");
            Check(offBackend.TransportStatusUpdates.LastOrDefault() is false, "repeat off clears transport");
            Check(saves == 1, "repeat off requests final state save");
            Check(stateChanges > 0, "repeat off raises final state change");
        }
    }

    private static async Task TestSeekPositionAndDuration()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(120)
        };
        using var engine = CreateEngine(backend);
        var first = Track("A");
        engine.SetQueue([first]);
        var selectResult = await engine.SelectTrackAsync(
            first,
            autoplay: false,
            TimeSpan.FromSeconds(5));
        Check(selectResult == PlaybackSelectionResult.LoadStarted, "seek fixture starts load");
        Check(!engine.SeekToFraction(0.5), "fraction seek is unavailable before open");
        Check(!engine.SeekBy(TimeSpan.FromSeconds(5)), "relative seek is unavailable before open");

        backend.RaiseMediaOpened();
        Check(engine.Position == TimeSpan.FromSeconds(5), "pending initial seek is applied");
        Check(backend.PositionRequests.Last() == TimeSpan.FromSeconds(5), "initial seek reaches backend");
        Check(engine.SeekToFraction(0.25), "fraction seek succeeds after open");
        Check(engine.Position == TimeSpan.FromSeconds(30), "fraction seek maps to duration");
        Check(engine.SeekToFraction(-1), "negative fraction seek is clamped");
        Check(engine.Position == TimeSpan.Zero, "negative fraction maps to zero");
        Check(engine.SeekToFraction(2), "fraction above one is clamped");
        Check(engine.Position == TimeSpan.FromSeconds(120), "fraction above one maps to duration");
        Check(engine.SeekBy(TimeSpan.FromSeconds(5)), "positive relative seek succeeds");
        Check(engine.Position == TimeSpan.FromSeconds(120), "positive relative seek clamps to duration");
        Check(engine.SeekBy(TimeSpan.FromSeconds(-20)), "negative relative seek succeeds");
        Check(engine.Position == TimeSpan.FromSeconds(100), "negative relative seek subtracts");
        Check(engine.SeekBy(TimeSpan.FromSeconds(-200)), "large negative seek is clamped");
        Check(engine.Position == TimeSpan.Zero, "large negative seek maps to zero");

        backend.TrySetPositionSucceeds = false;
        Check(engine.SeekBy(TimeSpan.FromSeconds(10)), "seek reports attempted backend call");
        Check(engine.Position == TimeSpan.Zero, "failed backend seek keeps engine position");
        backend.TrySetPositionSucceeds = true;

        var positionEvents = new List<TimeSpan>();
        var durationEvents = new List<(TrackData Track, TimeSpan Duration)>();
        engine.PositionUpdated += position => positionEvents.Add(position);
        engine.DurationUpdated += (track, duration) => durationEvents.Add((track, duration));
        backend.RaisePosition(TimeSpan.FromSeconds(-5));
        Check(engine.Position == TimeSpan.Zero, "negative backend position clamps to zero");
        Check(positionEvents.Last() == TimeSpan.Zero, "position event is clamped");
        backend.RaisePosition(TimeSpan.FromSeconds(150));
        Check(engine.Position == TimeSpan.FromSeconds(120), "backend position clamps to duration");
        Check(positionEvents.Last() == TimeSpan.FromSeconds(120), "position event clamps to duration");

        backend.Duration = TimeSpan.FromSeconds(180);
        backend.RaiseDuration(TimeSpan.FromSeconds(180));
        Check(engine.Duration == TimeSpan.FromSeconds(180), "duration update is applied");
        Check(durationEvents.Last().Duration == TimeSpan.FromSeconds(180), "duration event reports new value");
        backend.RaiseDuration(TimeSpan.Zero);
        Check(engine.Duration == TimeSpan.FromSeconds(180), "zero duration update is ignored");
        backend.RaiseDuration(TimeSpan.MaxValue);
        Check(engine.Duration == TimeSpan.FromSeconds(180), "max duration update is ignored");
        backend.RaisePosition(TimeSpan.FromSeconds(90));
        Check(Math.Abs(engine.ProgressValue - 500) < 0.000001, "progress maps position to 0..1000");
    }

    private static async Task TestPlaybackStateAndPreferences()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var engine = new PlaybackEngine(
            backend,
            0.5,
            isMuted: true,
            shuffle: false,
            RepeatMode.All);
        var first = Track("A");
        engine.SetQueue([first]);
        await SelectAndOpenAsync(engine, backend, first);

        var playingChanges = new List<bool>();
        var stateChanges = 0;
        var transportUpdates = backend.TransportStatusUpdates.Count;
        engine.PlayingChanged += playing => playingChanges.Add(playing);
        engine.StateChanged += () => stateChanges++;

        backend.RaisePlaybackState(PlaybackBackendState.Playing);
        Check(engine.IsPlaying, "playing state reaches engine");
        Check(playingChanges.SequenceEqual(new[] { true }), "playing change reports start");
        Check(backend.TransportStatusUpdates.Count == transportUpdates + 1, "playing updates transport once");
        var changesAfterPlay = stateChanges;
        backend.RaisePlaybackState(PlaybackBackendState.Playing);
        Check(stateChanges == changesAfterPlay, "duplicate playing state is ignored");
        Check(playingChanges.Count == 1, "duplicate playing state does not fire event");

        backend.RaisePlaybackState(PlaybackBackendState.Paused);
        Check(!engine.IsPlaying, "paused state reaches engine");
        Check(playingChanges.SequenceEqual(new[] { true, false }), "playing change reports pause");
        backend.RaisePlaybackState(PlaybackBackendState.None);
        Check(!engine.IsPlaying, "none state keeps engine paused");
        Check(playingChanges.Count == 2, "none state does not duplicate pause event");

        engine.SetVolume(-1);
        Check(engine.Volume == 0 && backend.Volume == 0, "set volume clamps to zero");
        Check(!engine.IsMuted && !backend.IsMuted, "set volume clears mute");
        engine.ToggleMute();
        Check(engine.IsMuted && backend.IsMuted, "mute toggles on");
        engine.SetVolume(0.35);
        Check(Math.Abs(engine.Volume - 0.35) < 0.000001, "set volume stores value");
        Check(Math.Abs(backend.Volume - 0.35) < 0.000001, "set volume applies to backend");
        Check(!engine.IsMuted && !backend.IsMuted, "volume change unmutes backend");

        engine.ToggleShuffle();
        Check(engine.Shuffle, "shuffle toggles on");
        engine.ToggleShuffle();
        Check(!engine.Shuffle, "shuffle toggles off");
    }

    private static async Task TestMediaFailureAndQueueMutation()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        using var engine = CreateEngine(backend);
        var first = Track("A");
        var second = Track("B");
        engine.SetQueue([first, second]);
        await SelectAndOpenAsync(engine, backend, first, autoplay: true);

        string? failureMessage = null;
        TrackData? failureTrack = null;
        var stateChanges = 0;
        engine.PlaybackFailed += (message, track) =>
        {
            failureMessage = message;
            failureTrack = track;
        };
        engine.StateChanged += () => stateChanges++;
        backend.RaiseMediaFailed("decode failed");
        Check(!engine.IsPlaying, "media failure stops playback state");
        Check(!engine.IsBusy, "media failure clears busy state");
        Check(failureMessage == "decode failed", "media failure forwards message");
        Check(failureTrack == first, "media failure reports current track");
        Check(stateChanges > 0, "media failure raises state change");

        var clearCalls = backend.ClearSourceCalls;
        engine.SetQueue([second]);
        Check(engine.TrackCount == 1 && engine.Tracks[0] == second, "queue replacement keeps new track");
        Check(engine.CurrentTrack is null, "removing current track clears current");
        Check(backend.ClearSourceCalls == clearCalls + 1, "removing current track clears backend");
        Check(engine.Position == TimeSpan.Zero && engine.Duration == TimeSpan.Zero, "removing current resets timing");
        Check(!engine.IsBusy, "removing current clears busy state");

        await SelectAndOpenAsync(engine, backend, second);
        engine.SetQueue([second]);
        Check(engine.CurrentTrack == second, "keeping current track in queue preserves it");
        engine.ClearQueue();
        Check(engine.TrackCount == 0 && engine.CurrentTrack is null, "clear queue resets library state");
        Check(backend.ClearSourceCalls == clearCalls + 2, "clear queue clears backend source");
    }

    private static async Task TestSystemTransportAndDispose()
    {
        var backend = new FakePlaybackBackend
        {
            Duration = TimeSpan.FromSeconds(10)
        };
        var engine = CreateEngine(backend);
        var first = Track("A");
        var second = Track("B");
        engine.SetQueue([first, second]);
        await SelectAndOpenAsync(engine, backend, first, autoplay: true);

        backend.RequestNext();
        await Task.Yield();
        Check(engine.CurrentTrack == second, "system next selects next track");
        Check(backend.SetSourceCalls.Last() == second.FilePath, "system next loads next source");
        backend.RaiseMediaOpened();
        Check(engine.IsPlaying, "system next autoplays after open");

        backend.RequestPrevious();
        await Task.Yield();
        Check(engine.CurrentTrack == first, "system previous selects previous track");
        Check(backend.SetSourceCalls.Last() == first.FilePath, "system previous loads previous source");
        backend.RaiseMediaOpened();

        var stateChanges = 0;
        engine.StateChanged += () => stateChanges++;
        engine.Dispose();
        engine.Dispose();
        Check(backend.DisposeCalls == 1, "engine dispose releases backend once");

        backend.RaisePlaybackState(PlaybackBackendState.Paused);
        backend.RaisePosition(TimeSpan.FromSeconds(5));
        backend.RaiseDuration(TimeSpan.FromSeconds(2));
        backend.RaiseMediaFailed("late failure");
        backend.RaiseMediaEnded();
        await Task.Yield();
        Check(stateChanges == 0, "disposed engine ignores backend events");

        var sourceCalls = backend.SetSourceCalls.Count;
        Check(
            await engine.SelectTrackAsync(first, autoplay: true, TimeSpan.Zero)
                == PlaybackSelectionResult.Superseded,
            "disposed engine rejects selection");
        Check(backend.SetSourceCalls.Count == sourceCalls, "disposed selection does not load source");
    }

    private static PlaybackEngine CreateEngine(
        FakePlaybackBackend backend,
        RepeatMode repeatMode = RepeatMode.All,
        bool shuffle = false,
        Random? random = null)
    {
        return new PlaybackEngine(
            backend,
            volume: 0.8,
            isMuted: false,
            shuffle,
            repeatMode,
            random);
    }

    private static async Task<PlaybackSelectionResult> SelectAndOpenAsync(
        PlaybackEngine engine,
        FakePlaybackBackend backend,
        TrackData track,
        bool autoplay = false,
        TimeSpan? startAt = null)
    {
        var result = await engine.SelectTrackAsync(
            track,
            autoplay,
            startAt ?? TimeSpan.Zero);
        if (result == PlaybackSelectionResult.LoadStarted)
        {
            backend.RaiseMediaOpened();
        }

        return result;
    }

    private static TrackData Track(string id)
    {
        return new TrackData(
            id,
            "0",
            $"{id}.wav",
            $@"C:\Music\{id}.wav",
            $"Track {id}",
            $"{id}.wav",
            ".WAV");
    }
}
