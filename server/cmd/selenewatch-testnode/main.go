// SeleneWatchTestNode is a standalone local test-node tool that connects to a
// real SeleneWatchServer over HTTP/JSON (/v1), runs standard per-mode behaviour
// (follow, compare, or recover) with configurable randomness, accepts live
// coordinated sky-flash & outage commands on stdin, and emits JSON status lines
// on stdout for the SeleneWatch Collaboration GUI Test Lab.
package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"math"
	"math/rand"
	"net/http"
	"os"
	"os/signal"
	"strconv"
	"sync"
	"syscall"
	"time"
)

type nodeConfig struct {
	serverURL     string
	inviteCode    string
	stationToken  string
	stationID     string
	nickname      string
	siteGroup     string
	role          string
	apertureMm    int
	exposureMs    float64
	timeBasis     string
	latencyMs     int
	solveMinMs    int
	solveMaxMs    int
	randomRateSec float64
	seed          int64
}

type stdinCommand struct {
	Cmd          string  `json:"cmd"` // "sky_flash", "pause_network", "resume_network", "random_mode", "quit"
	TruthID      string  `json:"truth_id,omitempty"`
	LatDeg       float64 `json:"lat_deg,omitempty"`
	LonDeg       float64 `json:"lon_deg,omitempty"`
	FluxSigma    float64 `json:"flux_sigma,omitempty"` // reference sigma for 200 mm scope
	SiteFilter   string  `json:"site_filter,omitempty"`
	Immediate    bool    `json:"immediate,omitempty"`
	FailSolve    bool    `json:"fail_solve,omitempty"`
	RandomEnable bool    `json:"random_enable,omitempty"`
}

type scratchHold struct {
	startUTC  time.Time
	endUTC    time.Time
	expiresAt time.Time
	owners    map[string]struct{}
}

type skyMemory struct {
	utc        time.Time
	latDeg     float64
	lonDeg     float64
	fluxSigma  float64
	siteFilter string
}

type testNode struct {
	cfg    nodeConfig
	client *http.Client
	rng    *rand.Rand

	mu             sync.Mutex
	connState      string
	obsState       string
	netPaused      bool
	randomEnabled  bool
	cursor         int64
	obsCounter     int
	reportsSent    int
	checksSent     int
	noticesSent    int
	nextHoldSeq    uint64
	holds          map[string]*scratchHold
	checkedEvents  map[string]struct{}
	ownEventIDs    map[string]struct{}
	pendingSolves  map[string]time.Time // obsID -> captureUTC
	deferredChecks []deferredCheck
	skyTruth       []skyMemory
	lastNote       string
}

type deferredCheck struct {
	eventID    string
	senderID   string
	obsID      string
	captureUTC time.Time
	latDeg     float64
	lonDeg     float64
	timeBasis  string
}

func (n *testNode) emitStatusLocked(eventType, note string) {
	if note != "" {
		n.lastNote = note
	}
	payload := map[string]any{
		"event":         eventType,
		"t_utc":         time.Now().UTC().Format("2006-01-02T15:04:05.000Z"),
		"station_id":    n.cfg.stationID,
		"nickname":      n.cfg.nickname,
		"site_group":    n.cfg.siteGroup,
		"role":          n.cfg.role,
		"aperture_mm":   n.cfg.apertureMm,
		"conn_state":    n.connState,
		"obs_state":     n.obsState,
		"net_paused":    n.netPaused,
		"cursor":        n.cursor,
		"holds":         len(n.holds),
		"reports_sent":  n.reportsSent,
		"checks_sent":   n.checksSent,
		"notices_sent":  n.noticesSent,
		"pending_solve": len(n.pendingSolves),
		"note":          n.lastNote,
	}
	b, _ := json.Marshal(payload)
	fmt.Println(string(b))
}

func (n *testNode) doJSON(ctx context.Context, method, path, token string, body any) (int, []byte, error) {
	n.mu.Lock()
	paused := n.netPaused
	n.mu.Unlock()
	if paused {
		return 0, nil, fmt.Errorf("network paused")
	}
	var r io.Reader
	if body != nil {
		b, _ := json.Marshal(body)
		r = bytes.NewReader(b)
	}
	req, err := http.NewRequestWithContext(ctx, method, n.cfg.serverURL+path, r)
	if err != nil {
		return 0, nil, err
	}
	if body != nil {
		req.Header.Set("Content-Type", "application/json")
	}
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	resp, err := n.client.Do(req)
	if err != nil {
		return 0, nil, err
	}
	defer resp.Body.Close()
	out, _ := io.ReadAll(resp.Body)
	return resp.StatusCode, out, nil
}

func (n *testNode) joinIfNeeded(ctx context.Context) error {
	if n.cfg.stationToken != "" {
		return nil
	}
	n.mu.Lock()
	n.connState = "JOINING_PENDING"
	n.emitStatusLocked("state", "submitting join request")
	n.mu.Unlock()

	code, body, err := n.doJSON(ctx, "POST", "/v1/joins", "", map[string]any{
		"invite_code": n.cfg.inviteCode,
		"nickname":    n.cfg.nickname,
		"site_group":  n.cfg.siteGroup,
		"role":        n.cfg.role,
		"aperture_mm": n.cfg.apertureMm,
	})
	if err != nil || code != 200 {
		return fmt.Errorf("POST /v1/joins failed: status=%d err=%v body=%s", code, err, string(body))
	}
	var sub struct {
		JoinID           string `json:"join_id"`
		VerificationCode string `json:"verification_code"`
		PendingToken     string `json:"pending_token"`
	}
	_ = json.Unmarshal(body, &sub)

	n.mu.Lock()
	n.emitStatusLocked("join_pending", fmt.Sprintf("code %s awaiting approval", sub.VerificationCode))
	n.mu.Unlock()

	ticker := time.NewTicker(400 * time.Millisecond)
	defer ticker.Stop()
	for {
		select {
		case <-ctx.Done():
			return ctx.Err()
		case <-ticker.C:
			c, b, err := n.doJSON(ctx, "GET", "/v1/join", sub.PendingToken, nil)
			if err != nil || c != 200 {
				continue
			}
			var st struct {
				Status       string `json:"status"`
				StationID    string `json:"station_id"`
				StationToken string `json:"station_token"`
				Role         string `json:"role"`
			}
			_ = json.Unmarshal(b, &st)
			if st.Status == "approved" {
				n.mu.Lock()
				n.cfg.stationID = st.StationID
				n.cfg.stationToken = st.StationToken
				if st.Role != "" {
					n.cfg.role = st.Role
				}
				n.connState = "ONLINE_POLLING"
				n.emitStatusLocked("approved", "joined as "+st.StationID)
				n.mu.Unlock()
				return nil
			}
			if st.Status == "rejected" {
				return fmt.Errorf("join request rejected by host")
			}
		}
	}
}

func (n *testNode) loadSnapshot(ctx context.Context) error {
	n.mu.Lock()
	n.connState = "RESYNC_SNAPSHOT"
	n.emitStatusLocked("state", "loading snapshot")
	n.mu.Unlock()

	code, body, err := n.doJSON(ctx, "GET", "/v1/snapshot", n.cfg.stationToken, nil)
	if err != nil {
		return err
	}
	if code == 403 {
		n.mu.Lock()
		n.connState = "REVOKED"
		n.emitStatusLocked("revoked", "station revoked by host")
		n.mu.Unlock()
		return fmt.Errorf("revoked")
	}
	if code != 200 {
		return fmt.Errorf("snapshot status %d", code)
	}
	var snap struct {
		Cursor int64 `json:"cursor"`
		Events []struct {
			EventID string `json:"event_id"`
		} `json:"events"`
	}
	_ = json.Unmarshal(body, &snap)
	n.mu.Lock()
	n.cursor = snap.Cursor
	// Rule 5: mark historical snapshot events without local frames as skipped (do not spam unable_to_check).
	for _, ev := range snap.Events {
		n.checkedEvents[ev.EventID] = struct{}{}
	}
	n.connState = "ONLINE_POLLING"
	n.emitStatusLocked("snapshot", fmt.Sprintf("synced cursor %d", snap.Cursor))
	n.mu.Unlock()
	return nil
}

func (n *testNode) pollLoop(ctx context.Context) {
	backoff := 500 * time.Millisecond
	for {
		if ctx.Err() != nil {
			return
		}
		n.mu.Lock()
		paused := n.netPaused
		cur := n.cursor
		if paused {
			if n.connState != "OUTAGE_OFFLINE" {
				n.connState = "OUTAGE_OFFLINE"
				n.emitStatusLocked("state", "network paused (simulated outage)")
			}
			n.mu.Unlock()
			time.Sleep(300 * time.Millisecond)
			continue
		}
		n.connState = "LONG_POLL_WAITING"
		n.mu.Unlock()

		code, body, err := n.doJSON(ctx, "GET", "/v1/updates?after="+strconv.FormatInt(cur, 10), n.cfg.stationToken, nil)
		if err != nil {
			n.mu.Lock()
			if !n.netPaused {
				n.connState = "RECONNECTING_BACKOFF"
				n.emitStatusLocked("state", "reconnecting after poll error")
			}
			n.mu.Unlock()
			select {
			case <-ctx.Done():
				return
			case <-time.After(backoff):
			}
			if backoff < 5*time.Second {
				backoff = time.Duration(float64(backoff) * 1.6)
			}
			continue
		}
		backoff = 500 * time.Millisecond
		if code == 403 {
			n.mu.Lock()
			n.connState = "REVOKED"
			n.emitStatusLocked("revoked", "access revoked by host")
			n.mu.Unlock()
			return
		}
		if code == 410 {
			n.mu.Lock()
			n.emitStatusLocked("state", "cursor expired (410), reloading snapshot")
			n.mu.Unlock()
			_ = n.loadSnapshot(ctx)
			continue
		}
		if code != 200 {
			time.Sleep(backoff)
			continue
		}
		var batch struct {
			Updates []struct {
				Cursor          int64           `json:"cursor"`
				StationID       string          `json:"station_id"`
				EventID         string          `json:"event_id"`
				RelatedEventIDs []string        `json:"related_event_ids"`
				Message         json.RawMessage `json:"message"`
			} `json:"updates"`
			NextCursor int64 `json:"next_cursor"`
		}
		_ = json.Unmarshal(body, &batch)
		n.mu.Lock()
		n.connState = "ONLINE_POLLING"
		n.cursor = batch.NextCursor
		n.mu.Unlock()

		for _, u := range batch.Updates {
			n.handleUpdate(ctx, u.StationID, u.EventID, u.RelatedEventIDs, u.Message)
		}
	}
}

const maxHoldSpan = 15 * time.Second

func (n *testNode) applyNoticeLocked(owner string, capT, expT, now time.Time) bool {
	reqStart := capT.Add(-2 * time.Second)
	reqEnd := capT.Add(2 * time.Second)
	ramFloor := now.Add(-9 * time.Second)

	// Fix #1: merge into an existing hold whose interval overlaps [reqStart, reqEnd]
	// and extend endUTC/startUTC up to maxHoldSpan instead of truncating the tail.
	for _, h := range n.holds {
		if !reqEnd.Before(h.startUTC) && !reqStart.After(h.endUTC) {
			mergedStart := h.startUTC
			if reqStart.Before(mergedStart) {
				if reqStart.Before(ramFloor) {
					if ramFloor.Before(mergedStart) {
						mergedStart = ramFloor
					}
				} else {
					mergedStart = reqStart
				}
			}
			mergedEnd := h.endUTC
			if reqEnd.After(mergedEnd) {
				mergedEnd = reqEnd
			}
			if mergedEnd.Sub(mergedStart) <= maxHoldSpan {
				h.startUTC = mergedStart
				h.endUTC = mergedEnd
				h.owners[owner] = struct{}{}
				if expT.After(h.expiresAt) {
					h.expiresAt = expT
				}
				return false
			}
		}
	}
	if now.Sub(capT) <= 9*time.Second {
		n.nextHoldSeq++
		hid := fmt.Sprintf("h-%d", n.nextHoldSeq)
		n.holds[hid] = &scratchHold{
			startUTC:  reqStart,
			endUTC:    reqEnd,
			expiresAt: expT,
			owners:    map[string]struct{}{owner: {}},
		}
		return true
	}
	return false
}

func (n *testNode) applyNoticeCancelLocked(owner string) {
	// Remove owner from every hold and delete immediately once empty (frees scratch disk right away).
	for hid, h := range n.holds {
		delete(h.owners, owner)
		if len(h.owners) == 0 {
			delete(n.holds, hid)
		}
	}
}

func (n *testNode) consumeHoldForCheckLocked(owner string, captureUTC time.Time, halfWinSec float64) bool {
	reqStart := captureUTC.Add(-time.Duration(halfWinSec * float64(time.Second)))
	reqEnd := captureUTC.Add(time.Duration(halfWinSec * float64(time.Second)))
	grace := captureUTC.Add(35 * time.Second)

	var best *scratchHold
	bestFull := false
	var bestOverlap time.Duration

	// Fix #3: release owner across ALL holds (never break early) and deterministically pick
	// the hold with best coverage of [reqStart, reqEnd].
	for _, h := range n.holds {
		if _, had := h.owners[owner]; had {
			delete(h.owners, owner)
			if len(h.owners) == 0 && grace.Before(h.expiresAt) {
				h.expiresAt = grace
			}
		}
		if !captureUTC.Before(h.startUTC) && !captureUTC.After(h.endUTC) {
			full := !reqStart.Before(h.startUTC) && !reqEnd.After(h.endUTC)
			ovStart := reqStart
			if h.startUTC.After(ovStart) {
				ovStart = h.startUTC
			}
			ovEnd := reqEnd
			if h.endUTC.Before(ovEnd) {
				ovEnd = h.endUTC
			}
			ov := ovEnd.Sub(ovStart)
			if best == nil || (full && !bestFull) || (full == bestFull && ov > bestOverlap) {
				best = h
				bestFull = full
				bestOverlap = ov
			}
		}
	}
	return best != nil
}

func (n *testNode) handleUpdate(ctx context.Context, sender, eventID string, related []string, raw json.RawMessage) {
	var hdr struct {
		Type          string  `json:"type"`
		ObservationID string  `json:"observation_id"`
		CaptureUTC    string  `json:"capture_utc"`
		ExpiresUTC    string  `json:"expires_utc"`
		TimeBasis     string  `json:"time_basis"`
		LatitudeDeg   float64 `json:"latitude_deg"`
		LongitudeDeg  float64 `json:"longitude_deg"`
	}
	if err := json.Unmarshal(raw, &hdr); err != nil {
		return
	}
	if sender == n.cfg.stationID {
		return
	}
	switch hdr.Type {
	case "notice":
		if n.cfg.role != "recover" {
			return
		}
		capT, err := time.Parse(time.RFC3339Nano, hdr.CaptureUTC)
		if err != nil {
			return
		}
		now := time.Now().UTC()
		expT, err := time.Parse(time.RFC3339Nano, hdr.ExpiresUTC)
		if err != nil {
			expT = now.Add(120 * time.Second)
		}
		maxExp := now.Add(120 * time.Second)
		if expT.After(maxExp) {
			expT = maxExp
		}
		owner := sender + ":" + hdr.ObservationID
		n.mu.Lock()
		if n.applyNoticeLocked(owner, capT, expT, now) {
			n.emitStatusLocked("notice_hold", "spilled scratch hold for "+sender)
		}
		n.mu.Unlock()

	case "notice_cancel":
		owner := sender + ":" + hdr.ObservationID
		n.mu.Lock()
		n.applyNoticeCancelLocked(owner)
		n.mu.Unlock()

	case "report":
		if n.cfg.role != "recover" || eventID == "" {
			return
		}
		capT, err := time.Parse(time.RFC3339Nano, hdr.CaptureUTC)
		if err != nil {
			return
		}
		n.scheduleRecoveryCheck(ctx, deferredCheck{
			eventID:    eventID,
			senderID:   sender,
			obsID:      hdr.ObservationID,
			captureUTC: capT,
			latDeg:     hdr.LatitudeDeg,
			lonDeg:     hdr.LongitudeDeg,
			timeBasis:  hdr.TimeBasis,
		}, related)
	}
}

func (n *testNode) scheduleRecoveryCheck(ctx context.Context, dc deferredCheck, related []string) {
	n.mu.Lock()
	if _, ok := n.checkedEvents[dc.eventID]; ok {
		n.mu.Unlock()
		return
	}
	if _, ok := n.ownEventIDs[dc.eventID]; ok {
		n.mu.Unlock()
		return
	}
	// Rule 2: skip duplicate check on already-checked related event.
	for _, r := range related {
		if _, ok := n.checkedEvents[r]; ok {
			n.checkedEvents[dc.eventID] = struct{}{}
			n.mu.Unlock()
			return
		}
		if _, ok := n.ownEventIDs[r]; ok {
			n.checkedEvents[dc.eventID] = struct{}{}
			n.mu.Unlock()
			return
		}
	}
	// Rule 7: wait for trailing search + control window on immediate reports (~2.3-3.2 s).
	halfWin := 1.0
	if n.cfg.timeBasis != "host_arrival_estimated" && dc.timeBasis != "host_arrival_estimated" {
		halfWin = 0.25
	}
	reqEnd := dc.captureUTC.Add(time.Duration((halfWin + 1.5) * float64(time.Second)))
	pad := time.Duration(math.Max(500, float64(n.cfg.latencyMs))) * time.Millisecond
	readyAt := reqEnd.Add(pad)
	if wait := time.Until(readyAt); wait > 50*time.Millisecond {
		n.mu.Unlock()
		time.AfterFunc(wait, func() {
			n.scheduleRecoveryCheck(ctx, dc, related)
		})
		return
	}
	// Rule 3: defer while a local solve covering the same UTC is in progress.
	for _, localCap := range n.pendingSolves {
		if math.Abs(localCap.Sub(dc.captureUTC).Seconds()) <= 1.5 {
			n.deferredChecks = append(n.deferredChecks, dc)
			n.mu.Unlock()
			return
		}
	}
	n.checkedEvents[dc.eventID] = struct{}{}

	// Evaluate simulated recovery photometry from skyTruth memory + aperture scaling.
	inRAM := time.Since(dc.captureUTC) <= 9*time.Second
	owner := dc.senderID + ":" + dc.obsID
	hasHold := n.consumeHoldForCheckLocked(owner, dc.captureUTC, halfWin)

	var checkMsg map[string]any
	if !inRAM && !hasHold {
		checkMsg = map[string]any{
			"type":     "check",
			"event_id": dc.eventID,
			"result":   "unable_to_check",
			"reason":   "frames_expired_before_report",
		}
	} else {
		// Find matching simulated sky truth if any.
		signalSigma := 1.6 + n.rng.Float64()*1.2
		for _, sm := range n.skyTruth {
			if math.Abs(sm.utc.Sub(dc.captureUTC).Seconds()) <= 1.8 &&
				math.Hypot(sm.latDeg-dc.latDeg, sm.lonDeg-dc.lonDeg) <= 3.0 {
				if sm.siteFilter == "" || sm.siteFilter == n.cfg.siteGroup {
					scaled := sm.fluxSigma*(float64(n.cfg.apertureMm)/200.0) + n.rng.NormFloat64()*0.35
					if scaled > signalSigma {
						signalSigma = scaled
					}
				}
			}
		}
		limitSigma := 4.3
		controlMax := 2.1 + n.rng.Float64()*0.7
		resKind := "checked_negative"
		if signalSigma >= limitSigma && signalSigma >= 1.3*controlMax {
			resKind = "supporting_signal"
		}
		checkMsg = map[string]any{
			"type":                     "check",
			"event_id":                 dc.eventID,
			"result":                   resKind,
			"checked_start_utc":        dc.captureUTC.Add(-time.Duration(halfWin * float64(time.Second))).Format("2006-01-02T15:04:05.000Z"),
			"checked_end_utc":          dc.captureUTC.Add(time.Duration(halfWin * float64(time.Second))).Format("2006-01-02T15:04:05.000Z"),
			"valid_frames":             int(math.Round(2 * halfWin * 1000 / math.Max(10, n.cfg.exposureMs))),
			"dropped_frames_in_window": 0,
			"exposure_ms":              n.cfg.exposureMs,
			"search_radius_km":         10.0,
			"trials_tested":            960,
			"peak_sigma":               math.Round(signalSigma*100) / 100,
			"limit_sigma":              limitSigma,
			"control_max_sigma":        math.Round(controlMax*100) / 100,
			"aperture_mm":              n.cfg.apertureMm,
		}
		if resKind == "supporting_signal" {
			checkMsg["peak_utc"] = dc.captureUTC.Format("2006-01-02T15:04:05.000Z")
			checkMsg["offset_km"] = math.Round((1.0+n.rng.Float64()*4.0)*10) / 10
		}
	}
	n.mu.Unlock()

	code, _, err := n.doJSON(ctx, "POST", "/v1/messages", n.cfg.stationToken, checkMsg)
	if err == nil && code == 200 {
		n.mu.Lock()
		n.checksSent++
		n.emitStatusLocked("check_sent", fmt.Sprintf("ev#%s -> %s", dc.eventID, checkMsg["result"]))
		n.mu.Unlock()
	}
}

func (n *testNode) handleSkyFlash(ctx context.Context, cmd stdinCommand) {
	now := time.Now().UTC()
	n.mu.Lock()
	n.skyTruth = append(n.skyTruth, skyMemory{
		utc:        now,
		latDeg:     cmd.LatDeg,
		lonDeg:     cmd.LonDeg,
		fluxSigma:  cmd.FluxSigma,
		siteFilter: cmd.SiteFilter,
	})
	if len(n.skyTruth) > 64 {
		n.skyTruth = n.skyTruth[len(n.skyTruth)-64:]
	}
	if n.cfg.role == "follow" {
		n.mu.Unlock()
		return
	}
	if cmd.SiteFilter != "" && cmd.SiteFilter != n.cfg.siteGroup {
		n.mu.Unlock()
		return
	}
	scaled := cmd.FluxSigma*(float64(n.cfg.apertureMm)/200.0) + n.rng.NormFloat64()*0.4
	if scaled < 6.0 {
		n.mu.Unlock()
		return // Below blind trigger threshold; recover stations may still pick it up via check!
	}
	n.obsCounter++
	obsID := fmt.Sprintf("%s-%d", n.cfg.stationID, n.obsCounter)
	capT := now.Add(time.Duration(n.cfg.latencyMs) * time.Millisecond)
	n.pendingSolves[obsID] = capT
	n.obsState = "LOCAL_TRIGGER_SOLVING"
	latNoise := n.rng.NormFloat64() * 0.08
	lonNoise := n.rng.NormFloat64() * 0.08
	solveDelay := time.Duration(350+n.rng.Intn(250)) * time.Millisecond
	if !cmd.Immediate {
		span := n.cfg.solveMaxMs - n.cfg.solveMinMs
		if span < 200 {
			span = 200
		}
		solveDelay = time.Duration(n.cfg.solveMinMs+n.rng.Intn(span)) * time.Millisecond
	}
	n.emitStatusLocked("local_trigger", fmt.Sprintf("%s %.1fσ solving in %.1fs", obsID, scaled, solveDelay.Seconds()))
	n.mu.Unlock()

	if !cmd.Immediate {
		notice := map[string]any{
			"type":           "notice",
			"observation_id": obsID,
			"capture_utc":    capT.Format("2006-01-02T15:04:05.000Z"),
			"exposure_ms":    n.cfg.exposureMs,
			"time_error_ms":  50.0,
			"expires_utc":    now.Add(120 * time.Second).Format("2006-01-02T15:04:05.000Z"),
		}
		if code, _, err := n.doJSON(ctx, "POST", "/v1/messages", n.cfg.stationToken, notice); err == nil && code == 200 {
			n.mu.Lock()
			n.noticesSent++
			n.mu.Unlock()
		}
	}

	time.AfterFunc(solveDelay, func() {
		if ctx.Err() != nil {
			return
		}
		n.mu.Lock()
		delete(n.pendingSolves, obsID)
		if len(n.pendingSolves) == 0 {
			n.obsState = "IDLE_MONITORING"
		}
		deferred := n.deferredChecks
		n.deferredChecks = nil
		n.mu.Unlock()

		if cmd.FailSolve {
			_, _, _ = n.doJSON(ctx, "POST", "/v1/messages", n.cfg.stationToken, map[string]any{
				"type":           "notice_cancel",
				"observation_id": obsID,
				"reason":         "solve_failed",
			})
			n.mu.Lock()
			n.emitStatusLocked("solve_failed", obsID+" cancelled")
			n.mu.Unlock()
			for _, dc := range deferred {
				n.scheduleRecoveryCheck(ctx, dc, nil)
			}
			return
		}

		rep := map[string]any{
			"type":              "report",
			"observation_id":    obsID,
			"capture_utc":       capT.Format("2006-01-02T15:04:05.000Z"),
			"time_basis":        n.cfg.timeBasis,
			"exposure_ms":       n.cfg.exposureMs,
			"duration_ms":       math.Max(40, n.cfg.exposureMs*2),
			"frame_count":       2,
			"time_error_ms":     50.0,
			"latitude_deg":      math.Round((cmd.LatDeg+latNoise)*1000) / 1000,
			"longitude_deg":     math.Round((cmd.LonDeg+lonNoise)*1000) / 1000,
			"position_error_km": 8.0,
			"peak_sigma":        math.Round(scaled*100) / 100,
		}
		// Retry until delivered (or cancelled) across transient pauses.
		for attempt := 0; attempt < 15 && ctx.Err() == nil; attempt++ {
			code, body, err := n.doJSON(ctx, "POST", "/v1/messages", n.cfg.stationToken, rep)
			if err == nil && code == 200 {
				var ack struct {
					EventID string `json:"event_id"`
				}
				_ = json.Unmarshal(body, &ack)
				n.mu.Lock()
				n.reportsSent++
				if ack.EventID != "" {
					n.ownEventIDs[ack.EventID] = struct{}{}
				}
				n.emitStatusLocked("report_sent", fmt.Sprintf("%s -> ev#%s", obsID, ack.EventID))
				n.mu.Unlock()
				for _, dc := range deferred {
					n.scheduleRecoveryCheck(ctx, dc, nil)
				}
				return
			}
			if code == 403 || code == 409 {
				return
			}
			time.Sleep(1500 * time.Millisecond)
		}
	})
}

// readCommands carries out the JSON commands of the window, one in each line.
// The node stops when they end, because the window has gone or wants it to.
func (n *testNode) readCommands(ctx context.Context, stop func(), commands io.Reader) {
	defer stop()
	sc := bufio.NewScanner(commands)
	for sc.Scan() {
		line := bytes.TrimSpace(sc.Bytes())
		if len(line) == 0 {
			continue
		}
		var cmd stdinCommand
		if err := json.Unmarshal(line, &cmd); err != nil {
			continue
		}
		switch cmd.Cmd {
		case "sky_flash":
			n.mu.Lock()
			joined := n.cfg.stationToken != ""
			n.mu.Unlock()
			if joined { // Nobody observes before the host has approved.
				go n.handleSkyFlash(ctx, cmd)
			}
		case "pause_network":
			n.mu.Lock()
			n.netPaused = true
			n.connState = "OUTAGE_OFFLINE"
			n.emitStatusLocked("state", "network paused")
			n.mu.Unlock()
		case "resume_network":
			n.mu.Lock()
			n.netPaused = false
			n.connState = "RECONNECTING_BACKOFF"
			n.emitStatusLocked("state", "network resumed")
			n.mu.Unlock()
		case "random_mode":
			n.mu.Lock()
			n.randomEnabled = cmd.RandomEnable
			n.emitStatusLocked("state", fmt.Sprintf("random=%v", cmd.RandomEnable))
			n.mu.Unlock()
		case "quit":
			return
		}
	}
}

func main() {
	var cfg nodeConfig
	flag.StringVar(&cfg.serverURL, "server", "http://127.0.0.1:8787", "Collaboration server base URL")
	flag.StringVar(&cfg.inviteCode, "invite", "", "Single-use invite code")
	flag.StringVar(&cfg.stationToken, "token", "", "Pre-approved station bearer token")
	flag.StringVar(&cfg.stationID, "station-id", "", "Pre-approved station ID")
	flag.StringVar(&cfg.nickname, "name", "TestNode", "Station nickname")
	flag.StringVar(&cfg.siteGroup, "site", "site-sim-1", "Coarse site_group tag")
	flag.StringVar(&cfg.role, "role", "recover", "Role: follow, compare, or recover")
	flag.IntVar(&cfg.apertureMm, "aperture", 200, "Telescope aperture in mm")
	flag.Float64Var(&cfg.exposureMs, "exposure-ms", 33, "Exposure in ms")
	flag.StringVar(&cfg.timeBasis, "time-basis", "host_arrival_estimated", "Time basis")
	flag.IntVar(&cfg.latencyMs, "latency-ms", 120, "Simulated readout latency in ms")
	flag.IntVar(&cfg.solveMinMs, "solve-min-ms", 1500, "Minimum solve delay in ms")
	flag.IntVar(&cfg.solveMaxMs, "solve-max-ms", 4500, "Maximum solve delay in ms")
	flag.Float64Var(&cfg.randomRateSec, "random-sec", 0, "Optional mean seconds between random solo detections (0=off)")
	flag.Int64Var(&cfg.seed, "seed", time.Now().UnixNano(), "RNG seed")
	flag.Parse()

	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	node := &testNode{
		cfg:           cfg,
		client:        &http.Client{Timeout: 35 * time.Second},
		rng:           rand.New(rand.NewSource(cfg.seed)),
		connState:     "STARTING",
		obsState:      "IDLE_MONITORING",
		randomEnabled: cfg.randomRateSec > 0,
		holds:         make(map[string]*scratchHold),
		checkedEvents: make(map[string]struct{}),
		ownEventIDs:   make(map[string]struct{}),
		pendingSolves: make(map[string]time.Time),
	}
	if cfg.role == "follow" {
		node.obsState = "FOLLOWING"
	}

	// From the start: SeleneWatch can also end a node that waits for approval.
	go node.readCommands(ctx, stop, os.Stdin)

	if err := node.joinIfNeeded(ctx); err != nil {
		if ctx.Err() != nil {
			return
		}
		fmt.Fprintf(os.Stderr, "SeleneWatchTestNode: %v\n", err)
		os.Exit(1)
	}
	if err := node.loadSnapshot(ctx); err != nil {
		fmt.Fprintf(os.Stderr, "SeleneWatchTestNode: %v\n", err)
		os.Exit(1)
	}

	// Presence heartbeat + scratch hold expiry loop.
	go func() {
		pres := time.NewTicker(15 * time.Second)
		sweep := time.NewTicker(2 * time.Second)
		defer pres.Stop()
		defer sweep.Stop()
		for {
			select {
			case <-ctx.Done():
				return
			case <-pres.C:
				_, _, _ = node.doJSON(ctx, "PUT", "/v1/presence", node.cfg.stationToken, map[string]any{
					"status":          "monitoring",
					"accepts_notices": node.cfg.role == "recover",
					"aperture_mm":     node.cfg.apertureMm,
				})
			case <-sweep.C:
				now := time.Now().UTC()
				node.mu.Lock()
				for hid, h := range node.holds {
					if now.After(h.expiresAt) {
						delete(node.holds, hid)
					}
				}
				node.mu.Unlock()
			}
		}
	}()

	// Optional random solo detection generator (cosmic rays / false alarms / random flashes).
	go func() {
		for {
			node.mu.Lock()
			rate := node.cfg.randomRateSec
			if rate <= 0 {
				rate = 25
			}
			wait := time.Duration((0.5+node.rng.Float64())*rate*1000) * time.Millisecond
			node.mu.Unlock()
			select {
			case <-ctx.Done():
				return
			case <-time.After(wait):
			}
			node.mu.Lock()
			if !node.randomEnabled || node.cfg.role == "follow" || node.connState == "REVOKED" {
				node.mu.Unlock()
				continue
			}
			lat := -55 + node.rng.Float64()*110
			lon := -60 + node.rng.Float64()*120
			fluxSigma := 8.5 + node.rng.Float64()*3.0
			failSolve := node.rng.Float64() < 0.15
			node.mu.Unlock()
			node.handleSkyFlash(ctx, stdinCommand{
				Cmd:        "sky_flash",
				LatDeg:     lat,
				LonDeg:     lon,
				FluxSigma:  fluxSigma,
				SiteFilter: node.cfg.siteGroup,
				FailSolve:  failSolve,
			})
		}
	}()

	node.pollLoop(ctx)
}
