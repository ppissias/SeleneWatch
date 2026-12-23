package main

import (
	"context"
	"io"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"
)

func newTestHoldNode() *testNode {
	return &testNode{
		holds: make(map[string]*scratchHold),
	}
}

func TestHoldMergeExtendsEndUTCAndCapsSpan(t *testing.T) {
	n := newTestHoldNode()
	base := time.Date(2026, 12, 22, 12, 0, 0, 0, time.UTC)

	// First notice at t=0 -> [-2s, +2s]
	if !n.applyNoticeLocked("A:1", base, base.Add(90*time.Second), base) {
		t.Fatalf("expected first notice to create hold")
	}
	// Second notice at t=+1.8s -> merges and extends endUTC to +3.8s
	if n.applyNoticeLocked("B:1", base.Add(1800*time.Millisecond), base.Add(95*time.Second), base.Add(2*time.Second)) {
		t.Fatalf("expected overlapping notice at +1.8s to reuse existing hold")
	}
	// Third notice at t=+2.5s -> interval [+0.5s, +4.5s] overlaps [-2s, +3.8s], merges & extends to +4.5s
	if n.applyNoticeLocked("C:1", base.Add(2500*time.Millisecond), base.Add(100*time.Second), base.Add(3*time.Second)) {
		t.Fatalf("expected overlapping notice at +2.5s to reuse existing hold")
	}
	if len(n.holds) != 1 {
		t.Fatalf("expected 1 merged hold, got %d", len(n.holds))
	}
	for _, h := range n.holds {
		wantEnd := base.Add(4500 * time.Millisecond)
		if !h.endUTC.Equal(wantEnd) {
			t.Fatalf("expected extended endUTC=%v, got %v", wantEnd, h.endUTC)
		}
		if len(h.owners) != 3 {
			t.Fatalf("expected 3 owners, got %d", len(h.owners))
		}
	}

	// Late check for B:1 at t=+2.2s (outside original +2s, inside extended +4.5s) MUST find hold!
	if !n.consumeHoldForCheckLocked("B:1", base.Add(2200*time.Millisecond), 1.0) {
		t.Fatalf("expected extended hold to cover t=+2.2s")
	}

	// Chain notices forward past maxHoldSpan (15 s) -> must roll over cleanly into a 2nd hold.
	// Current hold spans [-2s, +4.5s] (6.5 s). Adding notices at +6s (+8s end, 10s span),
	// +9.5s (+11.5s end, 13.5s span), then +12s (+14s end -> 16s > 15s cap) rolls over!
	n.applyNoticeLocked("D:1", base.Add(6*time.Second), base.Add(110*time.Second), base.Add(6*time.Second))
	n.applyNoticeLocked("E:1", base.Add(9500*time.Millisecond), base.Add(115*time.Second), base.Add(10*time.Second))
	if len(n.holds) != 1 {
		t.Fatalf("expected still 1 hold below 15s cap, got %d", len(n.holds))
	}
	if !n.applyNoticeLocked("F:1", base.Add(12*time.Second), base.Add(120*time.Second), base.Add(12*time.Second)) {
		t.Fatalf("expected notice exceeding 15s maxHoldSpan to roll over to a 2nd hold")
	}
	if len(n.holds) != 2 {
		t.Fatalf("expected 2 holds after cap rollover, got %d", len(n.holds))
	}
}

func TestNoticeCancelDeletesImmediatelyWhenLastOwnerLeaves(t *testing.T) {
	n := newTestHoldNode()
	base := time.Date(2026, 12, 22, 12, 0, 0, 0, time.UTC)

	n.applyNoticeLocked("A:1", base, base.Add(90*time.Second), base)
	n.applyNoticeLocked("B:1", base.Add(200*time.Millisecond), base.Add(90*time.Second), base)
	if len(n.holds) != 1 {
		t.Fatalf("expected 1 hold, got %d", len(n.holds))
	}
	n.applyNoticeCancelLocked("A:1")
	if len(n.holds) != 1 {
		t.Fatalf("hold must stay alive while B:1 still owns it")
	}
	n.applyNoticeCancelLocked("B:1")
	if len(n.holds) != 0 {
		t.Fatalf("expected hold to be deleted immediately once last owner cancelled, got %d", len(n.holds))
	}
}

func TestConsumeHoldReleasesOwnerAcrossOverlappingHolds(t *testing.T) {
	n := newTestHoldNode()
	base := time.Date(2026, 12, 22, 12, 0, 0, 0, time.UTC)

	// Explicitly construct two overlapping holds (as occurs after cap rollover or closed-file rollover).
	n.holds["h-1"] = &scratchHold{
		startUTC:  base.Add(-2 * time.Second),
		endUTC:    base.Add(2 * time.Second),
		expiresAt: base.Add(90 * time.Second),
		owners:    map[string]struct{}{"A:1": {}},
	}
	n.holds["h-2"] = &scratchHold{
		startUTC:  base.Add(500 * time.Millisecond),
		endUTC:    base.Add(4500 * time.Millisecond),
		expiresAt: base.Add(90 * time.Second),
		owners:    map[string]struct{}{"C:1": {}},
	}

	// Check for C:1 at t=+1.5s (covered by both holds, fully covered by h-2).
	if !n.consumeHoldForCheckLocked("C:1", base.Add(1500*time.Millisecond), 1.0) {
		t.Fatalf("expected matching hold for C:1")
	}
	if _, leaked := n.holds["h-2"].owners["C:1"]; leaked {
		t.Fatalf("owner C:1 leaked in h-2 after check")
	}
	if len(n.holds["h-1"].owners) != 1 {
		t.Fatalf("A:1 lease in h-1 should remain untouched")
	}
}

// SeleneWatch ends a node by closing its input, also when SeleneWatch crashes.
func TestAWaitingNodeStopsWithItsWindow(t *testing.T) {
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, _ *http.Request) {
		_, _ = io.WriteString(w, `{"status":"pending","pending_token":"p"}`)
	}))
	defer server.Close()
	ctx, stop := context.WithCancel(context.Background())
	defer stop()
	n := &testNode{cfg: nodeConfig{serverURL: server.URL}, client: server.Client()}
	commands, window := io.Pipe()
	go n.readCommands(ctx, stop, commands)
	joined := make(chan error, 1)
	go func() { joined <- n.joinIfNeeded(ctx) }()

	// Nobody has approved the node, so it sees no flash.
	_, _ = io.WriteString(window, `{"cmd":"sky_flash","flux_sigma":20}`+"\n")
	select {
	case err := <-joined:
		t.Fatalf("stopped too early: %v", err)
	case <-time.After(600 * time.Millisecond):
	}
	_ = window.Close()
	select {
	case <-joined:
	case <-time.After(time.Second):
		t.Fatal("still waiting for approval after the window has gone")
	}
	n.mu.Lock()
	defer n.mu.Unlock()
	if len(n.skyTruth) != 0 {
		t.Fatal("a node that was not approved has observed")
	}
}
