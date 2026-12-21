package httpapi_test

import (
	"bytes"
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"
	"time"

	"github.com/ppissias/SeleneWatch/server/internal/httpapi"
	"github.com/ppissias/SeleneWatch/server/internal/store"
)

type testClock struct {
	now time.Time
}

func (c *testClock) Now() time.Time { return c.now }

type conformanceFile struct {
	SchemaVersion string `json:"schema_version"`
	Vectors       []struct {
		ID       string            `json:"id"`
		Category string            `json:"category"`
		Reports  []json.RawMessage `json:"reports"`
		Expected map[string]any    `json:"expected"`
	} `json:"vectors"`
}

func loadVectors(t *testing.T) conformanceFile {
	t.Helper()
	raw, err := os.ReadFile(filepath.Join("..", "..", "testdata", "vectors", "v1_conformance.json"))
	if err != nil {
		t.Fatalf("read vectors: %v", err)
	}
	var cf conformanceFile
	if err := json.Unmarshal(raw, &cf); err != nil {
		t.Fatalf("parse vectors: %v", err)
	}
	if len(cf.Vectors) != 12 {
		t.Fatalf("expected 12 conformance vectors, got %d", len(cf.Vectors))
	}
	return cf
}

type testEnv struct {
	t         *testing.T
	clock     *testClock
	st        *store.Store
	ts        *httptest.Server
	groupID   string
	hostToken string
	tokens    map[string]string
	stationID map[string]string
}

func newTestEnv(t *testing.T, cursorLimit int) *testEnv {
	t.Helper()
	clk := &testClock{now: time.Date(2026, 12, 21, 21, 30, 0, 0, time.UTC)}
	opts := store.DefaultOptions()
	opts.Now = clk.Now
	if cursorLimit > 0 {
		opts.CursorRetentionUpdates = cursorLimit
	}
	st, err := store.Open(":memory:", opts)
	if err != nil {
		t.Fatalf("open store: %v", err)
	}
	api := httpapi.New(st, 300*time.Millisecond)
	ts := httptest.NewServer(api)
	t.Cleanup(func() {
		ts.Close()
		_ = st.Close()
	})
	env := &testEnv{
		t:         t,
		clock:     clk,
		st:        st,
		ts:        ts,
		tokens:    make(map[string]string),
		stationID: make(map[string]string),
	}
	// Create group via HTTP
	code, body := env.do("POST", "/v1/groups", "", map[string]any{
		"name":       "Test Night",
		"closes_utc": clk.now.Add(4 * time.Hour).Format(time.RFC3339),
	})
	if code != 200 {
		t.Fatalf("create group status=%d body=%s", code, body)
	}
	var cg store.CreateGroupResult
	_ = json.Unmarshal(body, &cg)
	env.groupID = cg.GroupID
	env.hostToken = cg.HostToken
	return env
}

func (e *testEnv) do(method, path, token string, payload any) (int, []byte) {
	e.t.Helper()
	var r io.Reader
	if payload != nil {
		switch v := payload.(type) {
		case []byte:
			r = bytes.NewReader(v)
		case json.RawMessage:
			r = bytes.NewReader(v)
		default:
			b, _ := json.Marshal(v)
			r = bytes.NewReader(b)
		}
	}
	req, err := http.NewRequest(method, e.ts.URL+path, r)
	if err != nil {
		e.t.Fatalf("new request: %v", err)
	}
	if payload != nil {
		req.Header.Set("Content-Type", "application/json")
	}
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	resp, err := e.ts.Client().Do(req)
	if err != nil {
		e.t.Fatalf("%s %s failed: %v", method, path, err)
	}
	defer resp.Body.Close()
	body, _ := io.ReadAll(resp.Body)
	return resp.StatusCode, body
}

func (e *testEnv) addStation(name, siteGroup, role string, aperture int) string {
	e.t.Helper()
	code, body := e.do("POST", "/v1/groups/"+e.groupID+"/invites", e.hostToken, map[string]any{"expires_minutes": 60})
	if code != 200 {
		e.t.Fatalf("invite failed: %d %s", code, body)
	}
	var inv store.InviteResult
	_ = json.Unmarshal(body, &inv)

	code, body = e.do("POST", "/v1/joins", "", map[string]any{
		"invite_code": inv.InviteCode,
		"nickname":    name,
		"site_group":  siteGroup,
		"role":        role,
		"aperture_mm": aperture,
	})
	if code != 200 {
		e.t.Fatalf("join failed: %d %s", code, body)
	}
	var js store.JoinSubmitted
	_ = json.Unmarshal(body, &js)

	code, body = e.do("POST", "/v1/joins/"+js.JoinID+"/approve", e.hostToken, map[string]any{
		"approved": true,
		"role":     role,
	})
	if code != 200 {
		e.t.Fatalf("approve failed: %d %s", code, body)
	}

	code, body = e.do("GET", "/v1/join", js.PendingToken, nil)
	if code != 200 {
		e.t.Fatalf("poll join failed: %d %s", code, body)
	}
	var st store.JoinStatus
	_ = json.Unmarshal(body, &st)
	if st.Status != "approved" || st.StationToken == "" {
		e.t.Fatalf("expected approved token, got %+v", st)
	}
	e.tokens[name] = st.StationToken
	e.stationID[name] = st.StationID
	return st.StationToken
}

func TestGoldenConformanceVectors(t *testing.T) {
	cf := loadVectors(t)
	for _, vec := range cf.Vectors {
		vec := vec
		switch vec.ID {
		case "bright_5station_single_event",
			"simultaneous_dual_flashes_separate",
			"nontransitive_clique_and_event_link",
			"uncalibrated_latency_match",
			"clock_jump_no_match",
			"idempotent_report_retry",
			"conflicting_observation_id_409":
			t.Run(vec.ID, func(t *testing.T) {
				env := newTestEnv(t, 500)
				// Pre-register any station referenced in reports.
				var lastCode int
				var firstEventID, secondEventID string
				for i, raw := range vec.Reports {
					var m map[string]any
					_ = json.Unmarshal(raw, &m)
					stName := m["station"].(string)
					siteGroup := m["site_group"].(string)
					if _, ok := env.tokens[stName]; !ok {
						env.addStation(stName, siteGroup, "recover", 200)
					}
					m["type"] = "report"
					delete(m, "station")
					delete(m, "site_group")
					code, body := env.do("POST", "/v1/messages", env.tokens[stName], m)
					lastCode = code
					if code == 200 {
						var ack store.PostMessageAck
						_ = json.Unmarshal(body, &ack)
						if i == 0 {
							firstEventID = ack.EventID
						} else if i == 1 {
							secondEventID = ack.EventID
						}
					} else if i == 0 {
						t.Fatalf("first report failed: %d %s", code, body)
					}
				}
				code, body := env.do("GET", "/v1/snapshot", env.hostToken, nil)
				if code != 200 {
					t.Fatalf("snapshot failed: %d %s", code, body)
				}
				var snap store.Snapshot
				_ = json.Unmarshal(body, &snap)

				if expEv, ok := vec.Expected["event_count"].(float64); ok {
					if len(snap.Events) != int(expEv) {
						t.Fatalf("expected %d events, got %d", int(expEv), len(snap.Events))
					}
				}
				if expRep, ok := vec.Expected["report_count"].(float64); ok {
					if len(snap.Events[0].Reports) != int(expRep) {
						t.Fatalf("expected %d reports, got %d", int(expRep), len(snap.Events[0].Reports))
					}
				}
				if expSites, ok := vec.Expected["distinct_site_groups"].(float64); ok {
					sites := make(map[string]struct{})
					for _, r := range snap.Events[0].Reports {
						sites[r.SiteGroup] = struct{}{}
					}
					if len(sites) != int(expSites) {
						t.Fatalf("expected %d distinct site groups, got %d", int(expSites), len(sites))
					}
				}
				if expCode, ok := vec.Expected["second_status"].(float64); ok {
					if lastCode != int(expCode) {
						t.Fatalf("expected second_status=%d, got %d", int(expCode), lastCode)
					}
				}
				if same, ok := vec.Expected["same_event_id"].(bool); ok && same {
					if firstEventID != secondEventID || firstEventID == "" {
						t.Fatalf("expected same event_id on retry, got %q vs %q", firstEventID, secondEventID)
					}
				}
				if allAmb, ok := vec.Expected["all_ambiguous"].(bool); ok && allAmb {
					for _, ev := range snap.Events {
						if !ev.Ambiguous || len(ev.RelatedEventIDs) == 0 {
							t.Fatalf("expected event %s ambiguous with links, got %+v", ev.EventID, ev)
						}
					}
				}
				if emitLink, ok := vec.Expected["emits_event_link_for_first_event"].(bool); ok && emitLink {
					uCode, uBody := env.do("GET", "/v1/updates?after=0", env.hostToken, nil)
					if uCode != 200 {
						t.Fatalf("updates failed: %d %s", uCode, uBody)
					}
					var batch store.UpdatesBatch
					_ = json.Unmarshal(uBody, &batch)
					foundLink := false
					for _, u := range batch.Updates {
						var hdr struct {
							Type    string `json:"type"`
							EventID string `json:"event_id"`
						}
						_ = json.Unmarshal(u.Message, &hdr)
						if hdr.Type == "event_link" && hdr.EventID == firstEventID {
							foundLink = true
						}
					}
					if !foundLink {
						t.Fatalf("expected event_link update for first event %s", firstEventID)
					}
				}
			})
		}
	}
}

func TestStaleNoticeTTLClampRateLimit410AndRevocation(t *testing.T) {
	env := newTestEnv(t, 5)
	tokA := env.addStation("A", "site-athens", "recover", 280)
	tokB := env.addStation("B", "site-thess", "recover", 203)
	tokFollow := env.addStation("G", "site-viewer", "follow", 0)

	// Follow-only cannot publish.
	code, _ := env.do("POST", "/v1/messages", tokFollow, map[string]any{
		"type": "notice", "observation_id": "g-1",
		"capture_utc": env.clock.now.Format(time.RFC3339Nano),
		"exposure_ms": 20, "time_error_ms": 50,
		"expires_utc": env.clock.now.Add(60 * time.Second).Format(time.RFC3339Nano),
	})
	if code != 403 {
		t.Fatalf("expected 403 for follow-only publish, got %d", code)
	}

	// Rule 4: stale notice (>12 s old) returns 200 ignored and does NOT broadcast.
	_, snapRaw := env.do("GET", "/v1/snapshot", tokB, nil)
	var before store.Snapshot
	_ = json.Unmarshal(snapRaw, &before)

	code, body := env.do("POST", "/v1/messages", tokA, map[string]any{
		"type":           "notice",
		"observation_id": "a-stale",
		"capture_utc":    env.clock.now.Add(-30 * time.Second).Format(time.RFC3339Nano),
		"exposure_ms":    20,
		"time_error_ms":  50,
		"expires_utc":    env.clock.now.Add(60 * time.Second).Format(time.RFC3339Nano),
	})
	if code != 200 {
		t.Fatalf("expected 200 on stale notice, got %d %s", code, body)
	}
	var staleAck store.PostMessageAck
	_ = json.Unmarshal(body, &staleAck)
	if staleAck.Ignored != "capture_too_old_for_ram_ring" {
		t.Fatalf("expected ignored reason, got %+v", staleAck)
	}
	_, snapAfterRaw := env.do("GET", "/v1/snapshot", tokB, nil)
	var after store.Snapshot
	_ = json.Unmarshal(snapAfterRaw, &after)
	if after.Cursor != before.Cursor {
		t.Fatalf("stale notice should not advance cursor (%d -> %d)", before.Cursor, after.Cursor)
	}

	// Rule 4: fresh notice with bogus 10 h TTL gets clamped <= 120 s.
	code, body = env.do("POST", "/v1/messages", tokA, map[string]any{
		"type":           "notice",
		"observation_id": "a-ttl",
		"capture_utc":    env.clock.now.Format(time.RFC3339Nano),
		"exposure_ms":    20,
		"time_error_ms":  50,
		"expires_utc":    env.clock.now.Add(10 * time.Hour).Format(time.RFC3339Nano),
	})
	if code != 200 {
		t.Fatalf("fresh notice failed: %d %s", code, body)
	}
	_, snapAfterRaw = env.do("GET", "/v1/snapshot", tokB, nil)
	_ = json.Unmarshal(snapAfterRaw, &after)
	if len(after.ActiveNotices) != 1 {
		t.Fatalf("expected 1 active notice, got %d", len(after.ActiveNotices))
	}
	exp, _ := time.Parse(time.RFC3339Nano, after.ActiveNotices[0].ExpiresUTC)
	if exp.Sub(env.clock.now) > 121*time.Second {
		t.Fatalf("expected clamped TTL <= 120 s, got %v", exp.Sub(env.clock.now))
	}

	// Rate limit 429 after 12 notices in 60 s (already sent 2: a-stale + a-ttl -> 10 more succeed, 13th hits 429).
	for i := 0; i < 10; i++ {
		c, b := env.do("POST", "/v1/messages", tokA, map[string]any{
			"type": "notice", "observation_id": "a-rl-" + string(rune('a'+i)),
			"capture_utc": env.clock.now.Format(time.RFC3339Nano),
			"exposure_ms": 20, "time_error_ms": 50,
			"expires_utc": env.clock.now.Add(60 * time.Second).Format(time.RFC3339Nano),
		})
		if c != 200 {
			t.Fatalf("expected 200 before rate limit at %d, got %d %s", i, c, b)
		}
	}
	code, _ = env.do("POST", "/v1/messages", tokA, map[string]any{
		"type": "notice", "observation_id": "a-rl-over",
		"capture_utc": env.clock.now.Format(time.RFC3339Nano),
		"exposure_ms": 20, "time_error_ms": 50,
		"expires_utc": env.clock.now.Add(60 * time.Second).Format(time.RFC3339Nano),
	})
	if code != 429 {
		t.Fatalf("expected 429 on 13th notice, got %d", code)
	}

	// Cursor retention limit is 5, and >10 updates occurred -> after=1 MUST return 410 Gone.
	code, _ = env.do("GET", "/v1/updates?after=1", tokB, nil)
	if code != 410 {
		t.Fatalf("expected 410 Gone for expired cursor, got %d", code)
	}

	// Live revocation immediately ends active long-poll with 403.
	_, snapRaw = env.do("GET", "/v1/snapshot", tokB, nil)
	var curSnap store.Snapshot
	_ = json.Unmarshal(snapRaw, &curSnap)

	pollRes := make(chan int, 1)
	go func() {
		c, _ := env.do("GET", "/v1/updates?after="+jsonNumber(curSnap.Cursor), tokB, nil)
		pollRes <- c
	}()
	time.Sleep(40 * time.Millisecond)
	code, body = env.do("DELETE", "/v1/groups/"+env.groupID+"/members/"+env.stationID["B"], env.hostToken, nil)
	if code != 200 {
		t.Fatalf("revoke failed: %d %s", code, body)
	}
	select {
	case c := <-pollRes:
		if c != 403 {
			t.Fatalf("expected active long-poll to return 403 on revoke, got %d", c)
		}
	case <-time.After(2 * time.Second):
		t.Fatalf("active long-poll did not wake on revocation")
	}
	code, _ = env.do("GET", "/v1/snapshot", tokB, nil)
	if code != 403 {
		t.Fatalf("expected 403 on snapshot after revoke, got %d", code)
	}
}

func jsonNumber(n int64) string {
	b, _ := json.Marshal(n)
	return string(b)
}
