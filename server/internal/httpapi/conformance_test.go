package httpapi_test

import (
	"bytes"
	"encoding/json"
	"fmt"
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

	// Rate limit 429 after 12 fresh notices in 60 s (a-stale is ignored and uses its own cap; a-ttl is fresh #1 -> 11 more succeed, 13th fresh hits 429).
	for i := 0; i < 11; i++ {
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

// A group that is closed, or past its planned end, takes no new observers.
// The planned end does not stop a running watch.
func TestClosedGroupAdmitsNobody(t *testing.T) {
	for _, how := range []string{"closed", "planned end"} {
		t.Run(how, func(t *testing.T) {
			env := newTestEnv(t, 0)
			invite := func() (int, string, string) {
				code, body := env.do("POST", "/v1/groups/"+env.groupID+"/invites", env.hostToken, map[string]any{"expires_minutes": 720})
				var answer struct {
					Code  string `json:"invite_code"`
					Error string `json:"error"`
				}
				_ = json.Unmarshal(body, &answer)
				return code, answer.Code, answer.Error
			}
			join := func(invite string) (int, []byte) {
				return env.do("POST", "/v1/joins", "", map[string]any{"invite_code": invite, "nickname": "N", "site_group": "s", "role": "compare"})
			}
			_, first, _ := invite()
			_, second, _ := invite()
			_, third, _ := invite()
			var pending [2]store.JoinSubmitted
			for i, code := range []string{first, second} {
				status, body := join(code)
				if status != 200 {
					t.Fatalf("join before the end: %d %s", status, body)
				}
				_ = json.Unmarshal(body, &pending[i])
			}
			_, body := env.do("POST", "/v1/joins/"+pending[0].JoinID+"/approve", env.hostToken, map[string]any{"approved": true})
			var member store.JoinStatus
			_ = json.Unmarshal(body, &member)

			if how == "closed" {
				env.do("POST", "/v1/groups/"+env.groupID+"/close", env.hostToken, map[string]any{})
			} else {
				env.clock.now = env.clock.now.Add(5 * time.Hour)
			}
			if status, _, reason := invite(); status != 403 || reason != "group_closed" {
				t.Errorf("invite after the end: %d %q", status, reason)
			}
			if status, body := join(third); status != 403 {
				t.Errorf("join after the end: %d %s", status, body)
			}
			approve := "/v1/joins/" + pending[1].JoinID + "/approve"
			if status, body := env.do("POST", approve, env.hostToken, map[string]any{"approved": true}); status != 403 {
				t.Errorf("approval after the end: %d %s", status, body)
			}
			if status, body := env.do("POST", approve, env.hostToken, map[string]any{"approved": false}); status != 200 {
				t.Errorf("a request can still be refused: %d %s", status, body)
			}
			want := 200
			if how == "closed" {
				want = 403
			}
			cancel := map[string]any{"type": "notice_cancel", "observation_id": "x", "reason": "test"}
			if status, body := env.do("POST", "/v1/messages", member.StationToken, cancel); status != want {
				t.Errorf("message from a member: %d %s", status, body)
			}
		})
	}
}

// One server holds one group, also after that group has closed.
func TestOneGroupPerServer(t *testing.T) {
	env := newTestEnv(t, 0)
	another := func(when string) {
		t.Helper()
		code, body := env.do("POST", "/v1/groups", "", map[string]any{
			"name":       "Another Night",
			"closes_utc": env.clock.now.Add(4 * time.Hour).Format(time.RFC3339),
		})
		var answer map[string]string
		_ = json.Unmarshal(body, &answer)
		if code != 409 || answer["error"] != "group_exists" || answer["detail"] == "" {
			t.Fatalf("a second group %s: status=%d body=%s", when, code, body)
		}
	}
	another("while the first is open")
	env.addStation("A", "site-athens", "recover", 200) // The first group goes on.
	if code, body := env.do("POST", "/v1/groups/"+env.groupID+"/close", env.hostToken, nil); code != 200 {
		t.Fatalf("close status=%d body=%s", code, body)
	}
	another("after the first has closed")
}

func TestGroupExportAndAuditLog(t *testing.T) {
	clk := &testClock{now: time.Date(2026, 12, 22, 21, 0, 0, 0, time.UTC)}
	auditPath := filepath.Join(t.TempDir(), "server_audit.jsonl")
	opts := store.DefaultOptions()
	opts.CursorRetentionUpdates = 3
	opts.AuditLogPath = auditPath
	opts.Now = clk.Now

	st, err := store.Open(":memory:", opts)
	if err != nil {
		t.Fatalf("open store: %v", err)
	}
	defer st.Close()

	srv := httptest.NewServer(httpapi.New(st, 2*time.Second))
	defer srv.Close()

	do := func(method, path, token string, body any) (int, []byte) {
		var r io.Reader
		if body != nil {
			b, _ := json.Marshal(body)
			r = bytes.NewReader(b)
		}
		req, _ := http.NewRequest(method, srv.URL+path, r)
		req.Header.Set("Content-Type", "application/json")
		if token != "" {
			req.Header.Set("Authorization", "Bearer "+token)
		}
		resp, err := http.DefaultClient.Do(req)
		if err != nil {
			t.Fatalf("%s %s: %v", method, path, err)
		}
		defer resp.Body.Close()
		out, _ := io.ReadAll(resp.Body)
		return resp.StatusCode, out
	}

	// Create group + join two independent sites.
	_, gRaw := do("POST", "/v1/groups", "", map[string]any{"name": "AuditTest", "closes_utc": clk.now.Add(2 * time.Hour).Format(time.RFC3339Nano)})
	var g store.CreateGroupResult
	_ = json.Unmarshal(gRaw, &g)

	joinStation := func(nick, site, role string) (string, string) {
		_, invRaw := do("POST", "/v1/groups/"+g.GroupID+"/invites", g.HostToken, map[string]any{"expires_minutes": 30, "label": nick})
		var inv store.InviteResult
		_ = json.Unmarshal(invRaw, &inv)
		_, jRaw := do("POST", "/v1/joins", "", map[string]any{"invite_code": inv.InviteCode, "nickname": nick, "site_group": site, "role": role, "aperture_mm": 200})
		var j store.JoinSubmitted
		_ = json.Unmarshal(jRaw, &j)
		_, stRaw := do("POST", "/v1/joins/"+j.JoinID+"/approve", g.HostToken, map[string]any{"approved": true})
		var js store.JoinStatus
		_ = json.Unmarshal(stRaw, &js)
		return js.StationID, js.StationToken
	}

	_, tokA := joinStation("Alpha", "athens", "recover")
	_, tokB := joinStation("Beta", "patras", "recover")

	// Notice -> reports -> confirmed multi-site -> close group (> 3 cursor updates).
	ts := clk.now.Format(time.RFC3339Nano)
	do("POST", "/v1/messages", tokA, map[string]any{
		"type": "notice", "observation_id": "n1", "capture_utc": ts,
		"exposure_ms": 33, "time_error_ms": 50, "expires_utc": clk.now.Add(60 * time.Second).Format(time.RFC3339Nano),
	})
	do("POST", "/v1/messages", tokA, map[string]any{
		"type": "report", "observation_id": "r1", "capture_utc": ts, "time_basis": "host_arrival_estimated",
		"exposure_ms": 33, "duration_ms": 66, "frame_count": 2, "time_error_ms": 50,
		"latitude_deg": 12.0, "longitude_deg": -20.0, "position_error_km": 8.0, "peak_sigma": 11.2,
	})
	_, rAckRaw := do("POST", "/v1/messages", tokB, map[string]any{
		"type": "report", "observation_id": "r2", "capture_utc": ts, "time_basis": "host_arrival_estimated",
		"exposure_ms": 33, "duration_ms": 66, "frame_count": 2, "time_error_ms": 50,
		"latitude_deg": 12.1, "longitude_deg": -20.0, "position_error_km": 8.0, "peak_sigma": 10.6,
	})
	var rAck store.PostMessageAck
	_ = json.Unmarshal(rAckRaw, &rAck)
	if rAck.EventID == "" {
		t.Fatalf("expected event_id in report ack: %s", rAckRaw)
	}
	do("POST", "/v1/groups/"+g.GroupID+"/close", g.HostToken, nil)

	// Non-host token MUST receive 403.
	if code, _ := do("GET", "/v1/groups/"+g.GroupID+"/export", tokA, nil); code != 403 {
		t.Fatalf("expected 403 for non-host export, got %d", code)
	}
	code, expRaw := do("GET", "/v1/groups/"+g.GroupID+"/export", g.HostToken, nil)
	if code != 200 {
		t.Fatalf("expected 200 for host export, got %d %s", code, expRaw)
	}
	if bytes.Contains(expRaw, []byte(g.HostToken)) || bytes.Contains(expRaw, []byte(tokA)) || bytes.Contains(expRaw, []byte(tokB)) {
		t.Fatalf("export leaked bearer tokens")
	}
	var exp store.GroupExport
	if err := json.Unmarshal(expRaw, &exp); err != nil {
		t.Fatalf("parse export: %v", err)
	}
	if len(exp.Timeline) <= 3 {
		t.Fatalf("expected unpruned audit timeline > 3 entries, got %d", len(exp.Timeline))
	}
	if len(exp.Events) != 1 || len(exp.Roster) != 2 {
		t.Fatalf("unexpected events=%d roster=%d", len(exp.Events), len(exp.Roster))
	}
	// Verify JSONL audit file exists, contains valid JSON lines, and has zero tokens.
	auditRaw, err := os.ReadFile(auditPath)
	if err != nil {
		t.Fatalf("read audit log: %v", err)
	}
	if bytes.Contains(auditRaw, []byte(g.HostToken)) || bytes.Contains(auditRaw, []byte(tokA)) {
		t.Fatalf("audit log leaked bearer tokens")
	}
	lines := bytes.Split(bytes.TrimSpace(auditRaw), []byte("\n"))
	if len(lines) != len(exp.Timeline) {
		t.Fatalf("audit file lines=%d != export timeline=%d", len(lines), len(exp.Timeline))
	}
	for i, ln := range lines {
		var obj map[string]any
		if err := json.Unmarshal(ln, &obj); err != nil {
			t.Fatalf("invalid jsonl at line %d: %v", i, err)
		}
	}
}

func TestStaleNoticesDoNotConsumeFreshRateLimit(t *testing.T) {
	clk := &testClock{now: time.Date(2026, 12, 22, 14, 0, 0, 0, time.UTC)}
	opts := store.DefaultOptions()
	opts.Now = clk.Now
	opts.MaxNoticesPerMin = 2
	opts.MaxStaleNoticesPerMin = 4

	st, err := store.Open(":memory:", opts)
	if err != nil {
		t.Fatalf("open store: %v", err)
	}
	defer st.Close()
	ts := httptest.NewServer(httpapi.New(st, 2*time.Second))
	defer ts.Close()

	do := func(method, path, token string, body any) (int, []byte) {
		var r io.Reader
		if body != nil {
			b, _ := json.Marshal(body)
			r = bytes.NewReader(b)
		}
		req, _ := http.NewRequest(method, ts.URL+path, r)
		req.Header.Set("Content-Type", "application/json")
		if token != "" {
			req.Header.Set("Authorization", "Bearer "+token)
		}
		resp, err := http.DefaultClient.Do(req)
		if err != nil {
			t.Fatalf("%s %s: %v", method, path, err)
		}
		defer resp.Body.Close()
		out, _ := io.ReadAll(resp.Body)
		return resp.StatusCode, out
	}

	_, gRaw := do("POST", "/v1/groups", "", map[string]any{"name": "RateTest", "closes_utc": clk.now.Add(time.Hour).Format(time.RFC3339Nano)})
	var g store.CreateGroupResult
	_ = json.Unmarshal(gRaw, &g)
	_, invRaw := do("POST", "/v1/groups/"+g.GroupID+"/invites", g.HostToken, map[string]any{"expires_minutes": 30, "label": "A"})
	var inv store.InviteResult
	_ = json.Unmarshal(invRaw, &inv)
	_, jRaw := do("POST", "/v1/joins", "", map[string]any{"invite_code": inv.InviteCode, "nickname": "A", "site_group": "athens", "role": "recover", "aperture_mm": 200})
	var j store.JoinSubmitted
	_ = json.Unmarshal(jRaw, &j)
	_, stRaw := do("POST", "/v1/joins/"+j.JoinID+"/approve", g.HostToken, map[string]any{"approved": true})
	var js store.JoinStatus
	_ = json.Unmarshal(stRaw, &js)
	tok := js.StationToken

	expStr := clk.now.Add(60 * time.Second).Format(time.RFC3339Nano)
	staleStr := clk.now.Add(-15 * time.Second).Format(time.RFC3339Nano)
	freshStr := clk.now.Format(time.RFC3339Nano)

	// 4 stale notices succeed (ignored), 5th hits separate stale abuse cap (429).
	for i := 0; i < 4; i++ {
		code, raw := do("POST", "/v1/messages", tok, map[string]any{
			"type": "notice", "observation_id": fmt.Sprintf("stale-%d", i),
			"capture_utc": staleStr, "exposure_ms": 33, "time_error_ms": 50, "expires_utc": expStr,
		})
		if code != 200 || !bytes.Contains(raw, []byte("capture_too_old_for_ram_ring")) {
			t.Fatalf("stale %d: want 200 ignored, got %d %s", i, code, raw)
		}
	}
	if code, _ := do("POST", "/v1/messages", tok, map[string]any{
		"type": "notice", "observation_id": "stale-4",
		"capture_utc": staleStr, "exposure_ms": 33, "time_error_ms": 50, "expires_utc": expStr,
	}); code != 429 {
		t.Fatalf("stale 4: expected 429 from stale abuse cap, got %d", code)
	}

	// Both fresh notices MUST still succeed (stale notices did not steal fresh quota).
	for i := 0; i < 2; i++ {
		code, raw := do("POST", "/v1/messages", tok, map[string]any{
			"type": "notice", "observation_id": fmt.Sprintf("fresh-%d", i),
			"capture_utc": freshStr, "exposure_ms": 33, "time_error_ms": 50, "expires_utc": expStr,
		})
		if code != 200 {
			t.Fatalf("fresh %d: expected 200, got %d %s", i, code, raw)
		}
	}
	// 3rd fresh notice hits fresh quota (429).
	if code, _ := do("POST", "/v1/messages", tok, map[string]any{
		"type": "notice", "observation_id": "fresh-2",
		"capture_utc": freshStr, "exposure_ms": 33, "time_error_ms": 50, "expires_utc": expStr,
	}); code != 429 {
		t.Fatalf("fresh 2: expected 429, got %d", code)
	}
	// Solved report is never blocked by notice throttling.
	if code, raw := do("POST", "/v1/messages", tok, map[string]any{
		"type": "report", "observation_id": "rep-ok", "capture_utc": freshStr,
		"time_basis": "host_arrival_estimated", "exposure_ms": 33, "duration_ms": 66, "frame_count": 2,
		"time_error_ms": 50, "latitude_deg": 10.0, "longitude_deg": -15.0, "position_error_km": 8.0, "peak_sigma": 11.0,
	}); code != 200 {
		t.Fatalf("report during notice throttle: expected 200, got %d %s", code, raw)
	}
}

// Two instruments at one site are not two sites, however the tag is written.
func TestOneSiteStaysOneSite(t *testing.T) {
	env := newTestEnv(t, 0)
	first := env.addStation("Athens-A", "Athens", "recover", 200)
	second := env.addStation("Athens-B", " athens ", "recover", 100)
	third := env.addStation("Crete", "crete", "recover", 100)
	at := env.clock.now.Format(time.RFC3339Nano)
	report := func(token, id string) string {
		code, body := env.do("POST", "/v1/messages", token, map[string]any{
			"type": "report", "observation_id": id, "capture_utc": at, "time_basis": "host_arrival_estimated",
			"exposure_ms": 33, "duration_ms": 66, "frame_count": 2, "time_error_ms": 50,
			"latitude_deg": 12.0, "longitude_deg": -20.0, "position_error_km": 8.0, "peak_sigma": 11.2,
		})
		var ack store.PostMessageAck
		_ = json.Unmarshal(body, &ack)
		if code != 200 || ack.EventID == "" {
			t.Fatalf("report failed: %d %s", code, body)
		}
		return ack.EventID
	}
	check := func(token, event string) {
		if code, body := env.do("POST", "/v1/messages", token, map[string]any{
			"type": "check", "event_id": event, "result": "supporting_signal", "peak_sigma": 11.0, "limit_sigma": 4.3,
		}); code != 200 {
			t.Fatalf("check failed: %d %s", code, body)
		}
	}
	tiers := func() []string {
		_, raw := env.do("GET", "/v1/groups/"+env.groupID+"/export", env.hostToken, nil)
		var export struct {
			Timeline []struct {
				Kind    string `json:"kind"`
				Payload struct {
					Tier string `json:"tier"`
				} `json:"payload"`
			} `json:"timeline"`
		}
		if err := json.Unmarshal(raw, &export); err != nil || len(export.Timeline) == 0 {
			t.Fatalf("no timeline: %v %.200s", err, raw)
		}
		var found []string
		for _, line := range export.Timeline {
			if line.Payload.Tier != "" {
				found = append(found, line.Payload.Tier)
			}
		}
		return found
	}
	has := func(tier string) bool {
		for _, t := range tiers() {
			if t == tier {
				return true
			}
		}
		return false
	}

	event := report(first, "a1")
	check(second, event)
	if has("faint_recovery") {
		t.Fatalf("a check at the reporting site counts as a recovery: %v", tiers())
	}
	check(third, event)
	if !has("faint_recovery") {
		t.Fatalf("a check at another site is a recovery: %v", tiers())
	}

	env.clock.now = env.clock.now.Add(30 * time.Second)
	at = env.clock.now.Format(time.RFC3339Nano)
	report(first, "a2")
	report(second, "b2")
	if has("confirmed_multi_site") || !has("co_located") {
		t.Fatalf("two instruments at one site: %v", tiers())
	}
}

// A removed station leaves the roster. What it reported and checked keeps its name
// and its site: without the site, a client takes the check for one from a second site.
func TestRemovedStationKeepsItsSite(t *testing.T) {
	env := newTestEnv(t, 0)
	first := env.addStation("Athens-A", "Athens", "recover", 200)
	second := env.addStation("Athens-B", "Athens", "recover", 100)
	at := env.clock.now.Format(time.RFC3339Nano)
	report := func(token, id string, latitude float64) string {
		code, body := env.do("POST", "/v1/messages", token, map[string]any{
			"type": "report", "observation_id": id, "capture_utc": at, "time_basis": "host_arrival_estimated",
			"exposure_ms": 33, "duration_ms": 66, "frame_count": 2, "time_error_ms": 50,
			"latitude_deg": latitude, "longitude_deg": -20.0, "position_error_km": 8.0, "peak_sigma": 11.2,
		})
		var ack store.PostMessageAck
		_ = json.Unmarshal(body, &ack)
		if code != 200 || ack.EventID == "" {
			t.Fatalf("report failed: %d %s", code, body)
		}
		return ack.EventID
	}
	event := report(first, "a1", 12)
	report(second, "b1", -40) // Another flash, seen by the station that will be removed.
	if code, body := env.do("POST", "/v1/messages", second, map[string]any{
		"type": "check", "event_id": event, "result": "supporting_signal", "peak_sigma": 11.0, "limit_sigma": 4.3,
	}); code != 200 {
		t.Fatalf("check failed: %d %s", code, body)
	}
	look := func(path, token, part string) {
		_, raw := env.do("GET", path, token, nil)
		var seen struct {
			Roster []store.RosterMember `json:"roster"`
			Events []store.EventSummary `json:"events"`
		}
		if err := json.Unmarshal(raw, &seen); err != nil || len(seen.Events) != 2 {
			t.Fatalf("%s: %v %.300s", part, err, raw)
		}
		var check struct {
			Result    string  `json:"result"`
			PeakSigma float64 `json:"peak_sigma"`
			Nickname  string  `json:"nickname"`
			SiteGroup string  `json:"site_group"`
		}
		_ = json.Unmarshal(seen.Events[0].Checks[env.stationID["Athens-B"]], &check)
		if check.Result != "supporting_signal" || check.PeakSigma != 11 || check.Nickname != "Athens-B" || check.SiteGroup != "Athens" {
			t.Fatalf("%s: the check lost its station: %+v", part, check)
		}
		if got := seen.Events[1].Reports[0]; got.Nickname != "Athens-B" || got.SiteGroup != "Athens" {
			t.Fatalf("%s: the report lost its station: %+v", part, got)
		}
		for _, member := range seen.Roster {
			if part == "removed" && member.Nickname == "Athens-B" {
				t.Fatalf("a removed station is still in the roster")
			}
		}
	}
	look("/v1/snapshot", first, "before")
	if code, body := env.do("DELETE", "/v1/groups/"+env.groupID+"/members/"+env.stationID["Athens-B"], env.hostToken, nil); code != 200 {
		t.Fatalf("remove failed: %d %s", code, body)
	}
	look("/v1/snapshot", first, "removed")
	look("/v1/groups/"+env.groupID+"/export", env.hostToken, "export")
}
