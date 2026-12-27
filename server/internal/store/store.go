// Package store owns the SQLite persistence, transactional message processing,
// idempotency, cursor retention, and long-poll wakeup signals for Feature-93.
package store

import (
	"crypto/rand"
	"database/sql"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/ppissias/SeleneWatch/server/internal/matcher"
	_ "modernc.org/sqlite"
)

var (
	ErrBadRequest    = errors.New("bad_request")
	ErrForbidden     = errors.New("forbidden")
	ErrNotFound      = errors.New("not_found")
	ErrConflict      = errors.New("conflict")
	ErrCursorExpired = errors.New("cursor_expired")
	ErrRateLimited   = errors.New("rate_limited")
	ErrGroupClosed   = errors.New("group_closed")
	ErrGroupExists   = errors.New("group_exists")
)

// Options tunes server limits (defaults match v1-draft).
type Options struct {
	CursorRetentionUpdates int
	CursorRetentionAge     time.Duration
	PresenceExpiry         time.Duration
	MaxNoticesPerMin       int
	MaxStaleNoticesPerMin  int
	StaleNoticeMaxAge      time.Duration
	NoticeMaxTTL           time.Duration
	MatchConfig            matcher.Config
	Now                    func() time.Time
	AuditLogPath           string
}

func DefaultOptions() Options {
	return Options{
		CursorRetentionUpdates: 500,
		CursorRetentionAge:     10 * time.Minute,
		PresenceExpiry:         90 * time.Second,
		MaxNoticesPerMin:       12,
		MaxStaleNoticesPerMin:  30,
		StaleNoticeMaxAge:      12 * time.Second,
		NoticeMaxTTL:           120 * time.Second,
		MatchConfig:            matcher.DefaultConfig(),
		Now:                    func() time.Time { return time.Now().UTC() },
	}
}

type GroupInfo struct {
	GroupID   string `json:"group_id"`
	Name      string `json:"name"`
	ClosesUTC string `json:"closes_utc"`
	Closed    bool   `json:"closed"`
}

type CreateGroupResult struct {
	GroupID   string `json:"group_id"`
	Name      string `json:"name"`
	ClosesUTC string `json:"closes_utc"`
	HostToken string `json:"host_token"`
}

type InviteResult struct {
	InviteCode string `json:"invite_code"`
	ExpiresUTC string `json:"expires_utc"`
}

type JoinSubmitted struct {
	JoinID           string `json:"join_id"`
	VerificationCode string `json:"verification_code"`
	PendingToken     string `json:"pending_token"`
	Status           string `json:"status"`
}

type JoinStatus struct {
	JoinID       string `json:"join_id"`
	Status       string `json:"status"`
	GroupID      string `json:"group_id,omitempty"`
	StationID    string `json:"station_id,omitempty"`
	StationToken string `json:"station_token,omitempty"`
	Role         string `json:"role,omitempty"`
}

type PendingJoin struct {
	JoinID           string `json:"join_id"`
	Nickname         string `json:"nickname"`
	SiteGroup        string `json:"site_group"`
	Role             string `json:"role"`
	ApertureMm       int    `json:"aperture_mm"`
	VerificationCode string `json:"verification_code"`
	RequestedUTC     string `json:"requested_utc"`
}

type RosterMember struct {
	StationID      string `json:"station_id"`
	Nickname       string `json:"nickname"`
	SiteGroup      string `json:"site_group"`
	Role           string `json:"role"`
	ApertureMm     int    `json:"aperture_mm"`
	Online         bool   `json:"online"`
	Status         string `json:"status"`
	AcceptsNotices bool   `json:"accepts_notices"`
	ReportCount    int    `json:"report_count"`
	CheckCount     int    `json:"check_count"`
	LastSeenUTC    string `json:"last_seen_utc"`
}

type ActiveNotice struct {
	StationID     string  `json:"station_id"`
	Nickname      string  `json:"nickname"`
	ObservationID string  `json:"observation_id"`
	CaptureUTC    string  `json:"capture_utc"`
	ExposureMs    float64 `json:"exposure_ms"`
	TimeErrorMs   float64 `json:"time_error_ms"`
	ExpiresUTC    string  `json:"expires_utc"`
}

type ReportView struct {
	StationID       string  `json:"station_id"`
	Nickname        string  `json:"nickname"`
	SiteGroup       string  `json:"site_group"`
	ObservationID   string  `json:"observation_id"`
	CaptureUTC      string  `json:"capture_utc"`
	TimeBasis       string  `json:"time_basis"`
	ExposureMs      float64 `json:"exposure_ms"`
	DurationMs      float64 `json:"duration_ms"`
	FrameCount      int     `json:"frame_count"`
	TimeErrorMs     float64 `json:"time_error_ms"`
	LatitudeDeg     float64 `json:"latitude_deg"`
	LongitudeDeg    float64 `json:"longitude_deg"`
	PositionErrorKm float64 `json:"position_error_km"`
	PeakSigma       float64 `json:"peak_sigma"`
	ReceivedUTC     string  `json:"received_utc"`
}

type EventSummary struct {
	EventID         string                     `json:"event_id"`
	CreatedUTC      string                     `json:"created_utc"`
	Reports         []ReportView               `json:"reports"`
	Checks          map[string]json.RawMessage `json:"checks"`
	RelatedEventIDs []string                   `json:"related_event_ids"`
	Ambiguous       bool                       `json:"ambiguous"`
}

type UpdateEnvelope struct {
	Cursor          int64           `json:"cursor"`
	StationID       string          `json:"station_id"`
	Nickname        string          `json:"nickname,omitempty"`
	SiteGroup       string          `json:"site_group,omitempty"`
	EventID         string          `json:"event_id,omitempty"`
	RelatedEventIDs []string        `json:"related_event_ids,omitempty"`
	Ambiguous       bool            `json:"ambiguous,omitempty"`
	ServerUTC       string          `json:"server_utc"`
	Message         json.RawMessage `json:"message"`
}

type Snapshot struct {
	Cursor        int64          `json:"cursor"`
	Group         GroupInfo      `json:"group"`
	Roster        []RosterMember `json:"roster"`
	ActiveNotices []ActiveNotice `json:"active_notices"`
	Events        []EventSummary `json:"events"`
}

type UpdatesBatch struct {
	Updates    []UpdateEnvelope `json:"updates"`
	NextCursor int64            `json:"next_cursor"`
}

// AuditEntry is one immutable, secret-free event in the unpruned group audit log.
type AuditEntry struct {
	Seq       int64           `json:"seq"`
	ServerUTC string          `json:"server_utc"`
	Kind      string          `json:"kind"`
	StationID string          `json:"station_id,omitempty"`
	EventID   string          `json:"event_id,omitempty"`
	Payload   json.RawMessage `json:"payload"`
}

// ExportMember includes revoked members for historical reporting without exposing tokens.
type ExportMember struct {
	RosterMember
	Revoked bool `json:"revoked"`
}

// GroupExport is the complete, unpruned host export returned by GET /v1/groups/{id}/export.
type GroupExport struct {
	ExportVersion string          `json:"export_version"`
	ExportedUTC   string          `json:"exported_utc"`
	Group         GroupInfo       `json:"group"`
	MatchConfig   matcher.Config  `json:"match_config"`
	Roster        []ExportMember  `json:"roster"`
	Events        []EventSummary  `json:"events"`
	Timeline      []AuditEntry    `json:"timeline"`
}

type PostMessageAck struct {
	OK              bool     `json:"ok"`
	ObservationID   string   `json:"observation_id,omitempty"`
	EventID         string   `json:"event_id,omitempty"`
	RelatedEventIDs []string `json:"related_event_ids,omitempty"`
	Ambiguous       bool     `json:"ambiguous,omitempty"`
	Ignored         string   `json:"ignored,omitempty"`
}

type AuthContext struct {
	GroupID   string
	IsHost    bool
	StationID string
	Nickname  string
	SiteGroup string
	Role      string
}

type Store struct {
	db        *sql.DB
	opts      Options
	auditFile *os.File

	mu              sync.Mutex // Serializes SQLite transactions + in-memory rate limits & waiters
	noticeHits      map[string][]time.Time
	staleNoticeHits map[string][]time.Time
	waiters         map[string]map[chan struct{}]struct{} // groupID -> set of notify channels
	revokedCh       map[string]map[chan struct{}]struct{} // stationID -> set of revoke channels
	stopping        bool                                  // The server is stopping: nobody waits for updates any more.
}

func Open(dsn string, opts Options) (*Store, error) {
	if opts.CursorRetentionUpdates <= 0 {
		opts.CursorRetentionUpdates = 500
	}
	if opts.CursorRetentionAge <= 0 {
		opts.CursorRetentionAge = 10 * time.Minute
	}
	if opts.PresenceExpiry <= 0 {
		opts.PresenceExpiry = 90 * time.Second
	}
	if opts.MaxNoticesPerMin <= 0 {
		opts.MaxNoticesPerMin = 12
	}
	if opts.MaxStaleNoticesPerMin <= 0 {
		opts.MaxStaleNoticesPerMin = 30
	}
	if opts.StaleNoticeMaxAge <= 0 {
		opts.StaleNoticeMaxAge = 12 * time.Second
	}
	if opts.NoticeMaxTTL <= 0 {
		opts.NoticeMaxTTL = 120 * time.Second
	}
	if opts.Now == nil {
		opts.Now = func() time.Time { return time.Now().UTC() }
	}
	if opts.MatchConfig.MaxPositionMatchKm <= 0 {
		opts.MatchConfig = matcher.DefaultConfig()
	}

	db, err := sql.Open("sqlite", dsn)
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(1)
	if err := initSchema(db); err != nil {
		_ = db.Close()
		return nil, err
	}
	var auditFile *os.File
	if p := strings.TrimSpace(opts.AuditLogPath); p != "" {
		if err := os.MkdirAll(filepath.Dir(p), 0o755); err != nil {
			_ = db.Close()
			return nil, err
		}
		f, err := os.OpenFile(p, os.O_CREATE|os.O_WRONLY|os.O_APPEND, 0o600)
		if err != nil {
			_ = db.Close()
			return nil, err
		}
		auditFile = f
	}
	return &Store{
		db:              db,
		opts:            opts,
		auditFile:       auditFile,
		noticeHits:      make(map[string][]time.Time),
		staleNoticeHits: make(map[string][]time.Time),
		waiters:         make(map[string]map[chan struct{}]struct{}),
		revokedCh:       make(map[string]map[chan struct{}]struct{}),
	}, nil
}

// ReleaseWaiters answers every waiting long-poll now and lets no new one wait,
// so that the open requests can finish before the store is closed.
func (s *Store) ReleaseWaiters() {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.stopping = true
	for _, set := range s.waiters {
		for ch := range set {
			closeNonBlocking(ch)
		}
	}
	s.waiters = make(map[string]map[chan struct{}]struct{})
}

// Stopping reports whether ReleaseWaiters was called.
func (s *Store) Stopping() bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.stopping
}

// Close closes the audit log and the database. Call it once, after the last
// request has been answered.
func (s *Store) Close() error {
	s.ReleaseWaiters()
	s.mu.Lock()
	if s.auditFile != nil {
		_ = s.auditFile.Close()
		s.auditFile = nil
	}
	s.mu.Unlock()
	return s.db.Close()
}

func initSchema(db *sql.DB) error {
	const ddl = `
PRAGMA journal_mode = WAL;
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS groups (
    group_id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    closes_utc TEXT NOT NULL,
    host_token TEXT NOT NULL UNIQUE,
    closed INTEGER NOT NULL DEFAULT 0,
    next_event_num INTEGER NOT NULL DEFAULT 1001,
    next_cursor INTEGER NOT NULL DEFAULT 0,
    next_station_num INTEGER NOT NULL DEFAULT 1
);

CREATE TABLE IF NOT EXISTS invites (
    invite_code TEXT PRIMARY KEY,
    group_id TEXT NOT NULL,
    label TEXT NOT NULL DEFAULT '',
    expires_utc TEXT NOT NULL,
    used INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS joins (
    join_id TEXT PRIMARY KEY,
    group_id TEXT NOT NULL,
    nickname TEXT NOT NULL,
    site_group TEXT NOT NULL,
    role TEXT NOT NULL,
    aperture_mm INTEGER NOT NULL DEFAULT 0,
    verification_code TEXT NOT NULL,
    pending_token TEXT NOT NULL UNIQUE,
    status TEXT NOT NULL DEFAULT 'pending',
    station_id TEXT NOT NULL DEFAULT '',
    station_token TEXT NOT NULL DEFAULT '',
    requested_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS members (
    station_id TEXT PRIMARY KEY,
    group_id TEXT NOT NULL,
    nickname TEXT NOT NULL,
    site_group TEXT NOT NULL,
    role TEXT NOT NULL,
    aperture_mm INTEGER NOT NULL DEFAULT 0,
    token TEXT NOT NULL UNIQUE,
    revoked INTEGER NOT NULL DEFAULT 0,
    status TEXT NOT NULL DEFAULT 'ready',
    accepts_notices INTEGER NOT NULL DEFAULT 0,
    last_seen_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS notices (
    group_id TEXT NOT NULL,
    station_id TEXT NOT NULL,
    observation_id TEXT NOT NULL,
    capture_utc TEXT NOT NULL,
    exposure_ms REAL NOT NULL,
    time_error_ms REAL NOT NULL,
    expires_utc TEXT NOT NULL,
    PRIMARY KEY (group_id, station_id, observation_id)
);

CREATE TABLE IF NOT EXISTS events (
    group_id TEXT NOT NULL,
    event_id TEXT NOT NULL,
    created_utc TEXT NOT NULL,
    ambiguous INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (group_id, event_id)
);

CREATE TABLE IF NOT EXISTS reports (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    group_id TEXT NOT NULL,
    event_id TEXT NOT NULL,
    station_id TEXT NOT NULL,
    site_group TEXT NOT NULL,
    observation_id TEXT NOT NULL,
    capture_utc TEXT NOT NULL,
    time_basis TEXT NOT NULL,
    exposure_ms REAL NOT NULL,
    duration_ms REAL NOT NULL,
    frame_count INTEGER NOT NULL,
    time_error_ms REAL NOT NULL,
    latitude_deg REAL NOT NULL,
    longitude_deg REAL NOT NULL,
    position_error_km REAL NOT NULL,
    peak_sigma REAL NOT NULL,
    received_utc TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS checks (
    group_id TEXT NOT NULL,
    event_id TEXT NOT NULL,
    station_id TEXT NOT NULL,
    payload_json TEXT NOT NULL,
    received_utc TEXT NOT NULL,
    PRIMARY KEY (group_id, event_id, station_id)
);

CREATE TABLE IF NOT EXISTS event_links (
    group_id TEXT NOT NULL,
    event_id TEXT NOT NULL,
    related_event_id TEXT NOT NULL,
    PRIMARY KEY (group_id, event_id, related_event_id)
);

CREATE TABLE IF NOT EXISTS dedup (
    group_id TEXT NOT NULL,
    station_id TEXT NOT NULL,
    kind TEXT NOT NULL,
    key_id TEXT NOT NULL,
    canonical_payload TEXT NOT NULL,
    ack_json TEXT NOT NULL,
    PRIMARY KEY (group_id, station_id, kind, key_id)
);

CREATE TABLE IF NOT EXISTS updates_log (
    group_id TEXT NOT NULL,
    cursor INTEGER NOT NULL,
    server_utc TEXT NOT NULL,
    envelope_json TEXT NOT NULL,
    PRIMARY KEY (group_id, cursor)
);

CREATE TABLE IF NOT EXISTS audit_log (
    seq INTEGER PRIMARY KEY AUTOINCREMENT,
    group_id TEXT NOT NULL,
    server_utc TEXT NOT NULL,
    kind TEXT NOT NULL,
    station_id TEXT NOT NULL DEFAULT '',
    event_id TEXT NOT NULL DEFAULT '',
    payload_json TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_audit_group_seq ON audit_log(group_id, seq);
`
	_, err := db.Exec(ddl)
	return err
}

func randomHex(nBytes int) string {
	b := make([]byte, nBytes)
	_, _ = rand.Read(b)
	return hex.EncodeToString(b)
}

func randomVerifyCode() string {
	const alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
	b := make([]byte, 6)
	_, _ = rand.Read(b)
	out := make([]byte, 7)
	for i := 0; i < 3; i++ {
		out[i] = alphabet[int(b[i])%len(alphabet)]
	}
	out[3] = '-'
	for i := 0; i < 3; i++ {
		out[4+i] = alphabet[int(b[3+i])%len(alphabet)]
	}
	return string(out)
}

func formatUTC(t time.Time) string {
	return t.UTC().Format("2006-01-02T15:04:05.000Z")
}

func parseUTC(s string) (time.Time, error) {
	t, err := time.Parse(time.RFC3339Nano, s)
	if err != nil {
		return time.Time{}, err
	}
	return t.UTC(), nil
}

func validRole(role string) bool {
	return role == "follow" || role == "compare" || role == "recover"
}

func validTimeBasis(tb string) bool {
	return tb == "gps_midpoint" || tb == "calibrated_midpoint" || tb == "host_arrival_estimated"
}

func validCheckResult(res string) bool {
	return res == "supporting_signal" || res == "checked_negative" || res == "inconclusive" || res == "unable_to_check"
}

func closeNonBlocking(ch chan struct{}) {
	select {
	case <-ch:
	default:
		close(ch)
	}
}

func (s *Store) notifyGroupLocked(groupID string) {
	if set, ok := s.waiters[groupID]; ok {
		for ch := range set {
			closeNonBlocking(ch)
		}
		delete(s.waiters, groupID)
	}
}

func (s *Store) notifyRevokedLocked(stationID string) {
	if set, ok := s.revokedCh[stationID]; ok {
		for ch := range set {
			closeNonBlocking(ch)
		}
		delete(s.revokedCh, stationID)
	}
}

// Subscribe registers a one-shot wakeup channel for a group's updates and a station's revocation.
func (s *Store) Subscribe(groupID, stationID string) (updateCh chan struct{}, revokeCh chan struct{}, cancel func()) {
	s.mu.Lock()
	defer s.mu.Unlock()
	updateCh = make(chan struct{})
	revokeCh = make(chan struct{})
	if s.stopping {
		close(updateCh)
		return updateCh, revokeCh, func() {}
	}
	if s.waiters[groupID] == nil {
		s.waiters[groupID] = make(map[chan struct{}]struct{})
	}
	s.waiters[groupID][updateCh] = struct{}{}
	if stationID != "" {
		if s.revokedCh[stationID] == nil {
			s.revokedCh[stationID] = make(map[chan struct{}]struct{})
		}
		s.revokedCh[stationID][revokeCh] = struct{}{}
	}
	cancel = func() {
		s.mu.Lock()
		defer s.mu.Unlock()
		if set := s.waiters[groupID]; set != nil {
			delete(set, updateCh)
		}
		if stationID != "" {
			if set := s.revokedCh[stationID]; set != nil {
				delete(set, revokeCh)
			}
		}
	}
	return updateCh, revokeCh, cancel
}

func (s *Store) authLocked(tx *sql.Tx, token string) (AuthContext, error) {
	if token == "" {
		return AuthContext{}, ErrForbidden
	}
	var gid string
	err := tx.QueryRow(`SELECT group_id FROM groups WHERE host_token = ?`, token).Scan(&gid)
	if err == nil {
		return AuthContext{GroupID: gid, IsHost: true, StationID: "host", Nickname: "Host", Role: "host"}, nil
	}
	var ctx AuthContext
	var revoked int
	err = tx.QueryRow(
		`SELECT group_id, station_id, nickname, site_group, role, revoked FROM members WHERE token = ?`,
		token,
	).Scan(&ctx.GroupID, &ctx.StationID, &ctx.Nickname, &ctx.SiteGroup, &ctx.Role, &revoked)
	if err != nil || revoked != 0 {
		return AuthContext{}, ErrForbidden
	}
	return ctx, nil
}

// Authenticate validates a bearer token and returns its group/station context.
func (s *Store) Authenticate(token string) (AuthContext, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return AuthContext{}, err
	}
	defer tx.Rollback()
	return s.authLocked(tx, token)
}

func (s *Store) appendAuditLocked(tx *sql.Tx, groupID, serverUTC, kind, stationID, eventID string, payload any) (string, error) {
	raw, err := json.Marshal(payload)
	if err != nil {
		raw = []byte("{}")
	}
	res, err := tx.Exec(
		`INSERT INTO audit_log(group_id, server_utc, kind, station_id, event_id, payload_json) VALUES (?, ?, ?, ?, ?, ?)`,
		groupID, serverUTC, kind, stationID, eventID, string(raw),
	)
	if err != nil {
		return "", err
	}
	seq, _ := res.LastInsertId()
	lineObj := struct {
		Seq       int64           `json:"seq"`
		GroupID   string          `json:"group_id"`
		ServerUTC string          `json:"server_utc"`
		Kind      string          `json:"kind"`
		StationID string          `json:"station_id,omitempty"`
		EventID   string          `json:"event_id,omitempty"`
		Payload   json.RawMessage `json:"payload"`
	}{
		Seq:       seq,
		GroupID:   groupID,
		ServerUTC: serverUTC,
		Kind:      kind,
		StationID: stationID,
		EventID:   eventID,
		Payload:   raw,
	}
	line, err := json.Marshal(lineObj)
	if err != nil {
		return "", nil
	}
	return string(line) + "\n", nil
}

func (s *Store) flushAuditLinesLocked(lines ...string) {
	if s.auditFile == nil || len(lines) == 0 {
		return
	}
	for _, ln := range lines {
		if ln != "" {
			_, _ = s.auditFile.WriteString(ln)
		}
	}
	_ = s.auditFile.Sync()
}

// siteKey makes site tags comparable, as the window does: capitals and outer
// spaces do not make another site.
func siteKey(siteGroup string) string {
	return strings.ToLower(strings.TrimSpace(siteGroup))
}

// stationName is what a station is called and where it stands, as the server knows it.
type stationName struct{ nickname, siteGroup string }

// checkWithStation adds the station's name and site to its check, as an update has
// them beside the check. A client cannot look up a station that the host has removed,
// and a check without a site would count as one from another site.
func checkWithStation(payload string, station stationName) json.RawMessage {
	check := make(map[string]json.RawMessage)
	if json.Unmarshal([]byte(payload), &check) != nil {
		return json.RawMessage(payload)
	}
	check["nickname"], _ = json.Marshal(station.nickname)
	check["site_group"], _ = json.Marshal(station.siteGroup)
	whole, err := json.Marshal(check)
	if err != nil {
		return json.RawMessage(payload)
	}
	return whole
}

func (s *Store) computeEventTierLocked(tx *sql.Tx, groupID, eventID string) string {
	var amb int
	_ = tx.QueryRow(`SELECT ambiguous FROM events WHERE group_id = ? AND event_id = ?`, groupID, eventID).Scan(&amb)
	if amb != 0 {
		return "ambiguous"
	}
	repStations := make(map[string]struct{})
	repSites := make(map[string]struct{})
	if rows, err := tx.Query(`SELECT station_id, site_group FROM reports WHERE group_id = ? AND event_id = ?`, groupID, eventID); err == nil {
		for rows.Next() {
			var sid, sg string
			if err := rows.Scan(&sid, &sg); err == nil {
				repStations[sid] = struct{}{}
				repSites[siteKey(sg)] = struct{}{}
			}
		}
		rows.Close()
	}
	if len(repSites) >= 2 {
		return "confirmed_multi_site"
	}
	hasSupport := false
	hasNeg := false
	if rows, err := tx.Query(`SELECT c.station_id, m.site_group, c.payload_json FROM checks c
		 JOIN members m ON m.group_id = c.group_id AND m.station_id = c.station_id
		 WHERE c.group_id = ? AND c.event_id = ?`, groupID, eventID); err == nil {
		for rows.Next() {
			var sid, sg, pj string
			if err := rows.Scan(&sid, &sg, &pj); err != nil {
				continue
			}
			// Rule 4: exclude self-checks from stations already in reports.
			if _, self := repStations[sid]; self {
				continue
			}
			var ck struct {
				Result string `json:"result"`
			}
			if json.Unmarshal([]byte(pj), &ck) == nil {
				if ck.Result == "supporting_signal" {
					// Another instrument at the reporting site is no second site.
					if _, sameSite := repSites[siteKey(sg)]; !sameSite {
						hasSupport = true
					}
				} else if ck.Result == "checked_negative" {
					hasNeg = true
				}
			}
		}
		rows.Close()
	}
	if hasSupport {
		return "faint_recovery"
	}
	if len(repStations) >= 2 {
		return "co_located"
	}
	if len(repStations) == 1 && hasNeg {
		return "checked_negative"
	}
	return "single_site"
}

// CreateGroup opens the one group of this server. Stations are numbered from S1
// and the groups of a night are separate watches, so another group needs another
// server, also after this one has closed.
func (s *Store) CreateGroup(name, closesUTC string) (CreateGroupResult, error) {
	name = strings.TrimSpace(name)
	if name == "" || len(name) > 80 {
		return CreateGroupResult{}, fmt.Errorf("%w: invalid group name", ErrBadRequest)
	}
	closes, err := parseUTC(closesUTC)
	if err != nil {
		return CreateGroupResult{}, fmt.Errorf("%w: invalid closes_utc", ErrBadRequest)
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return CreateGroupResult{}, err
	}
	defer tx.Rollback()
	var groups int
	if err := tx.QueryRow(`SELECT COUNT(1) FROM groups`).Scan(&groups); err != nil {
		return CreateGroupResult{}, err
	}
	if groups > 0 {
		return CreateGroupResult{}, ErrGroupExists
	}
	gid := "grp-" + randomHex(4)
	hostToken := "host_" + randomHex(18)
	nowStr := formatUTC(s.opts.Now())
	_, err = tx.Exec(
		`INSERT INTO groups(group_id, name, closes_utc, host_token) VALUES (?, ?, ?, ?)`,
		gid, name, formatUTC(closes), hostToken,
	)
	if err != nil {
		return CreateGroupResult{}, err
	}
	auditLn, err := s.appendAuditLocked(tx, gid, nowStr, "group_opened", "server", "", map[string]any{
		"name":         name,
		"closes_utc":   formatUTC(closes),
		"match_config": s.opts.MatchConfig,
	})
	if err != nil {
		return CreateGroupResult{}, err
	}
	if err := tx.Commit(); err != nil {
		return CreateGroupResult{}, err
	}
	s.flushAuditLinesLocked(auditLn)
	return CreateGroupResult{
		GroupID:   gid,
		Name:      name,
		ClosesUTC: formatUTC(closes),
		HostToken: hostToken,
	}, nil
}

func (s *Store) CloseGroup(groupID, hostToken string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return ErrForbidden
	}
	nowStr := formatUTC(s.opts.Now())
	if _, err := tx.Exec(`UPDATE groups SET closed = 1 WHERE group_id = ?`, groupID); err != nil {
		return err
	}
	payload, _ := json.Marshal(map[string]any{"type": "group_closed", "group_id": groupID})
	if _, err := s.appendUpdateLocked(tx, groupID, UpdateEnvelope{
		StationID: "server",
		ServerUTC: nowStr,
		Message:   payload,
	}); err != nil {
		return err
	}
	auditLn, err := s.appendAuditLocked(tx, groupID, nowStr, "group_closed", "server", "", map[string]any{
		"group_id": groupID,
	})
	if err != nil {
		return err
	}
	if err := tx.Commit(); err != nil {
		return err
	}
	s.flushAuditLinesLocked(auditLn)
	s.notifyGroupLocked(groupID)
	return nil
}

// admitsLocked tells whether the group still takes new observers. Closing it
// or reaching its planned end stops that; a running watch goes on.
func (s *Store) admitsLocked(tx *sql.Tx, groupID string) error {
	var closed int
	var closesStr string
	if err := tx.QueryRow(`SELECT closed, closes_utc FROM groups WHERE group_id = ?`, groupID).Scan(&closed, &closesStr); err != nil || closed != 0 {
		return ErrGroupClosed
	}
	closes, err := parseUTC(closesStr)
	if err != nil || s.opts.Now().After(closes) {
		return ErrGroupClosed
	}
	return nil
}

func (s *Store) CreateInvite(groupID, hostToken string, expiresMinutes int, label string) (InviteResult, error) {
	if expiresMinutes <= 0 {
		expiresMinutes = 60
	}
	if expiresMinutes > 720 {
		expiresMinutes = 720
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return InviteResult{}, err
	}
	defer tx.Rollback()
	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return InviteResult{}, ErrForbidden
	}
	if err := s.admitsLocked(tx, groupID); err != nil {
		return InviteResult{}, err
	}
	code := "inv_" + randomHex(8)
	exp := formatUTC(s.opts.Now().Add(time.Duration(expiresMinutes) * time.Minute))
	_, err = tx.Exec(
		`INSERT INTO invites(invite_code, group_id, label, expires_utc, used) VALUES (?, ?, ?, ?, 0)`,
		code, groupID, strings.TrimSpace(label), exp,
	)
	if err != nil {
		return InviteResult{}, err
	}
	if err := tx.Commit(); err != nil {
		return InviteResult{}, err
	}
	return InviteResult{InviteCode: code, ExpiresUTC: exp}, nil
}

func (s *Store) RequestJoin(inviteCode, nickname, siteGroup, role string, apertureMm int) (JoinSubmitted, error) {
	nickname = strings.TrimSpace(nickname)
	siteGroup = strings.TrimSpace(siteGroup)
	if inviteCode == "" || nickname == "" || len(nickname) > 40 || siteGroup == "" || len(siteGroup) > 60 || !validRole(role) || apertureMm < 0 || apertureMm > 5000 {
		return JoinSubmitted{}, fmt.Errorf("%w: invalid join request fields", ErrBadRequest)
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return JoinSubmitted{}, err
	}
	defer tx.Rollback()

	var groupID, expStr string
	var used int
	err = tx.QueryRow(`SELECT group_id, expires_utc, used FROM invites WHERE invite_code = ?`, inviteCode).Scan(&groupID, &expStr, &used)
	if err != nil || used != 0 {
		return JoinSubmitted{}, fmt.Errorf("%w: invalid or used invite", ErrBadRequest)
	}
	exp, err := parseUTC(expStr)
	if err != nil || s.opts.Now().After(exp) {
		return JoinSubmitted{}, fmt.Errorf("%w: invite expired", ErrBadRequest)
	}
	if err := s.admitsLocked(tx, groupID); err != nil {
		return JoinSubmitted{}, err
	}
	if _, err := tx.Exec(`UPDATE invites SET used = 1 WHERE invite_code = ?`, inviteCode); err != nil {
		return JoinSubmitted{}, err
	}

	joinID := "join-" + randomHex(5)
	verify := randomVerifyCode()
	pendingToken := "pend_" + randomHex(18)
	nowStr := formatUTC(s.opts.Now())
	_, err = tx.Exec(
		`INSERT INTO joins(join_id, group_id, nickname, site_group, role, aperture_mm, verification_code, pending_token, status, requested_utc)
		 VALUES (?, ?, ?, ?, ?, ?, ?, ?, 'pending', ?)`,
		joinID, groupID, nickname, siteGroup, role, apertureMm, verify, pendingToken, nowStr,
	)
	if err != nil {
		return JoinSubmitted{}, err
	}
	auditLn, err := s.appendAuditLocked(tx, groupID, nowStr, "join_requested", "", "", map[string]any{
		"join_id":           joinID,
		"nickname":          nickname,
		"site_group":        siteGroup,
		"role":              role,
		"aperture_mm":       apertureMm,
		"verification_code": verify,
	})
	if err != nil {
		return JoinSubmitted{}, err
	}
	if err := tx.Commit(); err != nil {
		return JoinSubmitted{}, err
	}
	s.flushAuditLinesLocked(auditLn)
	return JoinSubmitted{
		JoinID:           joinID,
		VerificationCode: verify,
		PendingToken:     pendingToken,
		Status:           "pending",
	}, nil
}

func (s *Store) GetJoinStatus(pendingToken string) (JoinStatus, error) {
	if pendingToken == "" {
		return JoinStatus{}, ErrForbidden
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	var js JoinStatus
	err := s.db.QueryRow(
		`SELECT join_id, status, group_id, station_id, station_token, role FROM joins WHERE pending_token = ?`,
		pendingToken,
	).Scan(&js.JoinID, &js.Status, &js.GroupID, &js.StationID, &js.StationToken, &js.Role)
	if err != nil {
		return JoinStatus{}, ErrForbidden
	}
	if js.Status != "approved" {
		js.StationID = ""
		js.StationToken = ""
	}
	return js, nil
}

func (s *Store) ListPendingJoins(groupID, hostToken string) ([]PendingJoin, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return nil, err
	}
	defer tx.Rollback()
	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return nil, ErrForbidden
	}
	rows, err := tx.Query(
		`SELECT join_id, nickname, site_group, role, aperture_mm, verification_code, requested_utc
		 FROM joins WHERE group_id = ? AND status = 'pending' ORDER BY requested_utc ASC`,
		groupID,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := make([]PendingJoin, 0)
	for rows.Next() {
		var p PendingJoin
		if err := rows.Scan(&p.JoinID, &p.Nickname, &p.SiteGroup, &p.Role, &p.ApertureMm, &p.VerificationCode, &p.RequestedUTC); err != nil {
			return nil, err
		}
		out = append(out, p)
	}
	return out, nil
}

func (s *Store) ApproveJoin(joinID, hostToken string, approved bool, grantedRole string) (JoinStatus, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return JoinStatus{}, err
	}
	defer tx.Rollback()

	var groupID, nickname, siteGroup, reqRole, status string
	var apertureMm int
	err = tx.QueryRow(
		`SELECT group_id, nickname, site_group, role, aperture_mm, status FROM joins WHERE join_id = ?`,
		joinID,
	).Scan(&groupID, &nickname, &siteGroup, &reqRole, &apertureMm, &status)
	if err != nil {
		return JoinStatus{}, ErrNotFound
	}
	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return JoinStatus{}, ErrForbidden
	}
	if status != "pending" {
		return JoinStatus{}, fmt.Errorf("%w: join already decided", ErrConflict)
	}
	if !approved {
		if _, err := tx.Exec(`UPDATE joins SET status = 'rejected' WHERE join_id = ?`, joinID); err != nil {
			return JoinStatus{}, err
		}
		auditLn, err := s.appendAuditLocked(tx, groupID, formatUTC(s.opts.Now()), "join_denied", "server", "", map[string]any{
			"join_id":    joinID,
			"nickname":   nickname,
			"site_group": siteGroup,
		})
		if err != nil {
			return JoinStatus{}, err
		}
		if err := tx.Commit(); err != nil {
			return JoinStatus{}, err
		}
		s.flushAuditLinesLocked(auditLn)
		return JoinStatus{JoinID: joinID, Status: "rejected", GroupID: groupID}, nil
	}
	if err := s.admitsLocked(tx, groupID); err != nil {
		return JoinStatus{}, err
	}
	role := reqRole
	if grantedRole != "" {
		if !validRole(grantedRole) {
			return JoinStatus{}, fmt.Errorf("%w: invalid role", ErrBadRequest)
		}
		role = grantedRole
	}
	var nextNum int
	if err := tx.QueryRow(`SELECT next_station_num FROM groups WHERE group_id = ?`, groupID).Scan(&nextNum); err != nil {
		return JoinStatus{}, err
	}
	if _, err := tx.Exec(`UPDATE groups SET next_station_num = ? WHERE group_id = ?`, nextNum+1, groupID); err != nil {
		return JoinStatus{}, err
	}
	stationID := fmt.Sprintf("S%d", nextNum)
	stationToken := "st_" + randomHex(18)
	nowStr := formatUTC(s.opts.Now())
	accepts := 0
	if role == "recover" {
		accepts = 1
	}
	if _, err := tx.Exec(
		`INSERT INTO members(station_id, group_id, nickname, site_group, role, aperture_mm, token, revoked, status, accepts_notices, last_seen_utc)
		 VALUES (?, ?, ?, ?, ?, ?, ?, 0, 'ready', ?, ?)`,
		stationID, groupID, nickname, siteGroup, role, apertureMm, stationToken, accepts, nowStr,
	); err != nil {
		return JoinStatus{}, err
	}
	if _, err := tx.Exec(
		`UPDATE joins SET status = 'approved', role = ?, station_id = ?, station_token = ? WHERE join_id = ?`,
		role, stationID, stationToken, joinID,
	); err != nil {
		return JoinStatus{}, err
	}
	joinMsg, _ := json.Marshal(map[string]any{
		"type":        "member_joined",
		"station_id":  stationID,
		"nickname":    nickname,
		"site_group":  siteGroup,
		"role":        role,
		"aperture_mm": apertureMm,
	})
	if _, err := s.appendUpdateLocked(tx, groupID, UpdateEnvelope{
		StationID: stationID,
		Nickname:  nickname,
		SiteGroup: siteGroup,
		ServerUTC: nowStr,
		Message:   joinMsg,
	}); err != nil {
		return JoinStatus{}, err
	}
	auditLn, err := s.appendAuditLocked(tx, groupID, nowStr, "join_approved", stationID, "", map[string]any{
		"join_id":     joinID,
		"nickname":    nickname,
		"site_group":  siteGroup,
		"role":        role,
		"aperture_mm": apertureMm,
	})
	if err != nil {
		return JoinStatus{}, err
	}
	if err := tx.Commit(); err != nil {
		return JoinStatus{}, err
	}
	s.flushAuditLinesLocked(auditLn)
	s.notifyGroupLocked(groupID)
	return JoinStatus{
		JoinID:       joinID,
		Status:       "approved",
		GroupID:      groupID,
		StationID:    stationID,
		StationToken: stationToken,
		Role:         role,
	}, nil
}

func (s *Store) RevokeMember(groupID, hostToken, stationID string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return ErrForbidden
	}
	res, err := tx.Exec(`UPDATE members SET revoked = 1 WHERE group_id = ? AND station_id = ?`, groupID, stationID)
	if err != nil {
		return err
	}
	n, _ := res.RowsAffected()
	if n == 0 {
		return ErrNotFound
	}
	nowStr := formatUTC(s.opts.Now())
	msg, _ := json.Marshal(map[string]any{"type": "member_revoked", "station_id": stationID})
	if _, err := s.appendUpdateLocked(tx, groupID, UpdateEnvelope{
		StationID: "server",
		ServerUTC: nowStr,
		Message:   msg,
	}); err != nil {
		return err
	}
	auditLn, err := s.appendAuditLocked(tx, groupID, nowStr, "member_revoked", stationID, "", map[string]any{
		"station_id": stationID,
	})
	if err != nil {
		return err
	}
	if err := tx.Commit(); err != nil {
		return err
	}
	s.flushAuditLinesLocked(auditLn)
	s.notifyRevokedLocked(stationID)
	s.notifyGroupLocked(groupID)
	return nil
}

func (s *Store) UpdatePresence(token, status string, acceptsNotices *bool, apertureMm *int) error {
	if status == "" {
		status = "ready"
	}
	switch status {
	case "ready", "monitoring", "paused", "fallback_compare":
	default:
		return fmt.Errorf("%w: invalid presence status", ErrBadRequest)
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	auth, err := s.authLocked(tx, token)
	if err != nil || auth.IsHost {
		return ErrForbidden
	}
	var prevStatus string
	var prevAccepts int
	_ = tx.QueryRow(`SELECT status, accepts_notices FROM members WHERE station_id = ?`, auth.StationID).Scan(&prevStatus, &prevAccepts)
	nowStr := formatUTC(s.opts.Now())
	if _, err := tx.Exec(`UPDATE members SET status = ?, last_seen_utc = ? WHERE station_id = ?`, status, nowStr, auth.StationID); err != nil {
		return err
	}
	newAccepts := prevAccepts
	if acceptsNotices != nil {
		v := 0
		if *acceptsNotices && auth.Role == "recover" {
			v = 1
		}
		newAccepts = v
		if _, err := tx.Exec(`UPDATE members SET accepts_notices = ? WHERE station_id = ?`, v, auth.StationID); err != nil {
			return err
		}
	}
	if apertureMm != nil && *apertureMm >= 0 && *apertureMm <= 5000 {
		if _, err := tx.Exec(`UPDATE members SET aperture_mm = ? WHERE station_id = ?`, *apertureMm, auth.StationID); err != nil {
			return err
		}
	}
	var auditLn string
	if status != prevStatus || newAccepts != prevAccepts {
		auditLn, err = s.appendAuditLocked(tx, auth.GroupID, nowStr, "presence_changed", auth.StationID, "", map[string]any{
			"status":          status,
			"prev_status":     prevStatus,
			"accepts_notices": newAccepts != 0,
		})
		if err != nil {
			return err
		}
	}
	if err := tx.Commit(); err != nil {
		return err
	}
	s.flushAuditLinesLocked(auditLn)
	return nil
}

func canonicalizeJSON(raw []byte) (string, error) {
	var v any
	if err := json.Unmarshal(raw, &v); err != nil {
		return "", err
	}
	b, err := json.Marshal(v)
	return string(b), err
}

func (s *Store) appendUpdateLocked(tx *sql.Tx, groupID string, env UpdateEnvelope) (int64, error) {
	var cur int64
	if err := tx.QueryRow(`SELECT next_cursor FROM groups WHERE group_id = ?`, groupID).Scan(&cur); err != nil {
		return 0, err
	}
	cur++
	env.Cursor = cur
	if _, err := tx.Exec(`UPDATE groups SET next_cursor = ? WHERE group_id = ?`, cur, groupID); err != nil {
		return 0, err
	}
	raw, err := json.Marshal(env)
	if err != nil {
		return 0, err
	}
	if _, err := tx.Exec(
		`INSERT INTO updates_log(group_id, cursor, server_utc, envelope_json) VALUES (?, ?, ?, ?)`,
		groupID, cur, env.ServerUTC, string(raw),
	); err != nil {
		return 0, err
	}
	// Prune update log to retention window.
	minKeep := cur - int64(s.opts.CursorRetentionUpdates) + 1
	if minKeep > 1 {
		if _, err := tx.Exec(`DELETE FROM updates_log WHERE group_id = ? AND cursor < ?`, groupID, minKeep); err != nil {
			return 0, err
		}
	}
	cutoff := formatUTC(s.opts.Now().Add(-s.opts.CursorRetentionAge))
	if _, err := tx.Exec(`DELETE FROM updates_log WHERE group_id = ? AND server_utc < ?`, groupID, cutoff); err != nil {
		return 0, err
	}
	return cur, nil
}

func (s *Store) checkDedupLocked(tx *sql.Tx, groupID, stationID, kind, keyID, canonical string) (bool, PostMessageAck, error) {
	var prevPayload, prevAck string
	err := tx.QueryRow(
		`SELECT canonical_payload, ack_json FROM dedup WHERE group_id = ? AND station_id = ? AND kind = ? AND key_id = ?`,
		groupID, stationID, kind, keyID,
	).Scan(&prevPayload, &prevAck)
	if errors.Is(err, sql.ErrNoRows) {
		return false, PostMessageAck{}, nil
	}
	if err != nil {
		return false, PostMessageAck{}, err
	}
	if prevPayload != canonical {
		return true, PostMessageAck{}, ErrConflict
	}
	var ack PostMessageAck
	if err := json.Unmarshal([]byte(prevAck), &ack); err != nil {
		return true, PostMessageAck{}, err
	}
	return true, ack, nil
}

func (s *Store) saveDedupLocked(tx *sql.Tx, groupID, stationID, kind, keyID, canonical string, ack PostMessageAck) error {
	rawAck, err := json.Marshal(ack)
	if err != nil {
		return err
	}
	_, err = tx.Exec(
		`INSERT INTO dedup(group_id, station_id, kind, key_id, canonical_payload, ack_json) VALUES (?, ?, ?, ?, ?, ?)`,
		groupID, stationID, kind, keyID, canonical, string(rawAck),
	)
	return err
}

func (s *Store) PostMessage(token string, rawBody []byte) (PostMessageAck, error) {
	canonical, err := canonicalizeJSON(rawBody)
	if err != nil {
		return PostMessageAck{}, fmt.Errorf("%w: invalid json", ErrBadRequest)
	}
	var header struct {
		Type string `json:"type"`
	}
	if err := json.Unmarshal(rawBody, &header); err != nil || header.Type == "" {
		return PostMessageAck{}, fmt.Errorf("%w: missing type", ErrBadRequest)
	}

	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return PostMessageAck{}, err
	}
	defer tx.Rollback()

	auth, err := s.authLocked(tx, token)
	if err != nil || auth.IsHost || auth.Role == "follow" {
		return PostMessageAck{}, ErrForbidden
	}
	var closed int
	if err := tx.QueryRow(`SELECT closed FROM groups WHERE group_id = ?`, auth.GroupID).Scan(&closed); err != nil || closed != 0 {
		return PostMessageAck{}, ErrGroupClosed
	}

	now := s.opts.Now()
	nowStr := formatUTC(now)
	if _, err := tx.Exec(`UPDATE members SET last_seen_utc = ? WHERE station_id = ?`, nowStr, auth.StationID); err != nil {
		return PostMessageAck{}, err
	}

	var ack PostMessageAck
	var auditLines []string
	switch header.Type {
	case "notice":
		ack, auditLines, err = s.handleNoticeLocked(tx, auth, rawBody, canonical, now)
	case "notice_cancel":
		ack, auditLines, err = s.handleNoticeCancelLocked(tx, auth, rawBody, canonical, now)
	case "report":
		ack, auditLines, err = s.handleReportLocked(tx, auth, rawBody, canonical, now)
	case "check":
		ack, auditLines, err = s.handleCheckLocked(tx, auth, rawBody, canonical, now)
	default:
		return PostMessageAck{}, fmt.Errorf("%w: unknown message type %q", ErrBadRequest, header.Type)
	}
	if err != nil {
		return PostMessageAck{}, err
	}
	if err := tx.Commit(); err != nil {
		return PostMessageAck{}, err
	}
	s.flushAuditLinesLocked(auditLines...)
	s.notifyGroupLocked(auth.GroupID)
	return ack, nil
}

func (s *Store) handleNoticeLocked(tx *sql.Tx, auth AuthContext, raw []byte, canonical string, now time.Time) (PostMessageAck, []string, error) {
	var msg struct {
		Type          string  `json:"type"`
		ObservationID string  `json:"observation_id"`
		CaptureUTC    string  `json:"capture_utc"`
		ExposureMs    float64 `json:"exposure_ms"`
		TimeErrorMs   float64 `json:"time_error_ms"`
		ExpiresUTC    string  `json:"expires_utc"`
	}
	if err := json.Unmarshal(raw, &msg); err != nil || msg.ObservationID == "" || msg.ExposureMs <= 0 || msg.TimeErrorMs < 0 {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid notice fields", ErrBadRequest)
	}
	capTime, err := parseUTC(msg.CaptureUTC)
	if err != nil {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid capture_utc", ErrBadRequest)
	}
	expTime, err := parseUTC(msg.ExpiresUTC)
	if err != nil {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid expires_utc", ErrBadRequest)
	}
	if hit, prevAck, err := s.checkDedupLocked(tx, auth.GroupID, auth.StationID, "notice", msg.ObservationID, canonical); err != nil {
		return PostMessageAck{}, nil, err
	} else if hit {
		return prevAck, nil, nil
	}

	nowStr := formatUTC(now)
	consumeSliding := func(buckets map[string][]time.Time, limit int) bool {
		hits := buckets[auth.StationID]
		kept := hits[:0]
		for _, t := range hits {
			if now.Sub(t) < time.Minute {
				kept = append(kept, t)
			}
		}
		if len(kept) >= limit {
			buckets[auth.StationID] = kept
			return false
		}
		buckets[auth.StationID] = append(kept, now)
		return true
	}

	// Rule 4: ignore stale notices older than StaleNoticeMaxAge without broadcasting
	// and without consuming the fresh notice rate-limit quota (bounded by a separate abuse cap).
	if now.Sub(capTime) > s.opts.StaleNoticeMaxAge {
		if !consumeSliding(s.staleNoticeHits, s.opts.MaxStaleNoticesPerMin) {
			return PostMessageAck{}, nil, ErrRateLimited
		}
		ack := PostMessageAck{
			OK:            true,
			ObservationID: msg.ObservationID,
			Ignored:       "capture_too_old_for_ram_ring",
		}
		if err := s.saveDedupLocked(tx, auth.GroupID, auth.StationID, "notice", msg.ObservationID, canonical, ack); err != nil {
			return PostMessageAck{}, nil, err
		}
		ln, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "notice_ignored", auth.StationID, "", map[string]any{
			"observation_id": msg.ObservationID,
			"capture_utc":    formatUTC(capTime),
			"reason":         ack.Ignored,
		})
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		return ack, []string{ln}, nil
	}

	// Per-station sliding 60 s fresh notice rate limit.
	if !consumeSliding(s.noticeHits, s.opts.MaxNoticesPerMin) {
		return PostMessageAck{}, nil, ErrRateLimited
	}

	// Rule 4: clamp expires_utc server-side to <= now + NoticeMaxTTL.
	maxExp := now.Add(s.opts.NoticeMaxTTL)
	if expTime.After(maxExp) {
		expTime = maxExp
	}
	if expTime.Before(now) {
		expTime = now.Add(5 * time.Second)
	}
	clampedMap := map[string]any{}
	_ = json.Unmarshal(raw, &clampedMap)
	clampedMap["expires_utc"] = formatUTC(expTime)
	clampedRaw, _ := json.Marshal(clampedMap)

	if _, err := tx.Exec(
		`INSERT OR REPLACE INTO notices(group_id, station_id, observation_id, capture_utc, exposure_ms, time_error_ms, expires_utc)
		 VALUES (?, ?, ?, ?, ?, ?, ?)`,
		auth.GroupID, auth.StationID, msg.ObservationID, formatUTC(capTime), msg.ExposureMs, msg.TimeErrorMs, formatUTC(expTime),
	); err != nil {
		return PostMessageAck{}, nil, err
	}
	ack := PostMessageAck{OK: true, ObservationID: msg.ObservationID}
	if err := s.saveDedupLocked(tx, auth.GroupID, auth.StationID, "notice", msg.ObservationID, canonical, ack); err != nil {
		return PostMessageAck{}, nil, err
	}
	if _, err := s.appendUpdateLocked(tx, auth.GroupID, UpdateEnvelope{
		StationID: auth.StationID,
		Nickname:  auth.Nickname,
		SiteGroup: auth.SiteGroup,
		ServerUTC: nowStr,
		Message:   clampedRaw,
	}); err != nil {
		return PostMessageAck{}, nil, err
	}
	ln, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "notice_received", auth.StationID, "", clampedMap)
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	return ack, []string{ln}, nil
}

func (s *Store) handleNoticeCancelLocked(tx *sql.Tx, auth AuthContext, raw []byte, canonical string, now time.Time) (PostMessageAck, []string, error) {
	var msg struct {
		ObservationID string `json:"observation_id"`
		Reason        string `json:"reason"`
	}
	if err := json.Unmarshal(raw, &msg); err != nil || msg.ObservationID == "" {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid notice_cancel", ErrBadRequest)
	}
	if hit, prevAck, err := s.checkDedupLocked(tx, auth.GroupID, auth.StationID, "notice_cancel", msg.ObservationID, canonical); err != nil {
		return PostMessageAck{}, nil, err
	} else if hit {
		return prevAck, nil, nil
	}
	nowStr := formatUTC(now)
	_, _ = tx.Exec(`DELETE FROM notices WHERE group_id = ? AND station_id = ? AND observation_id = ?`,
		auth.GroupID, auth.StationID, msg.ObservationID)
	ack := PostMessageAck{OK: true, ObservationID: msg.ObservationID}
	if err := s.saveDedupLocked(tx, auth.GroupID, auth.StationID, "notice_cancel", msg.ObservationID, canonical, ack); err != nil {
		return PostMessageAck{}, nil, err
	}
	if _, err := s.appendUpdateLocked(tx, auth.GroupID, UpdateEnvelope{
		StationID: auth.StationID,
		Nickname:  auth.Nickname,
		SiteGroup: auth.SiteGroup,
		ServerUTC: nowStr,
		Message:   raw,
	}); err != nil {
		return PostMessageAck{}, nil, err
	}
	ln, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "notice_cancelled", auth.StationID, "", map[string]any{
		"observation_id": msg.ObservationID,
		"reason":         msg.Reason,
	})
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	return ack, []string{ln}, nil
}

func (s *Store) handleReportLocked(tx *sql.Tx, auth AuthContext, raw []byte, canonical string, now time.Time) (PostMessageAck, []string, error) {
	var msg struct {
		ObservationID   string  `json:"observation_id"`
		CaptureUTC      string  `json:"capture_utc"`
		TimeBasis       string  `json:"time_basis"`
		ExposureMs      float64 `json:"exposure_ms"`
		DurationMs      float64 `json:"duration_ms"`
		FrameCount      int     `json:"frame_count"`
		TimeErrorMs     float64 `json:"time_error_ms"`
		LatitudeDeg     float64 `json:"latitude_deg"`
		LongitudeDeg    float64 `json:"longitude_deg"`
		PositionErrorKm float64 `json:"position_error_km"`
		PeakSigma       float64 `json:"peak_sigma"`
	}
	if err := json.Unmarshal(raw, &msg); err != nil ||
		msg.ObservationID == "" || !validTimeBasis(msg.TimeBasis) ||
		msg.ExposureMs <= 0 || msg.DurationMs < 0 || msg.FrameCount < 1 ||
		msg.TimeErrorMs < 0 || msg.PositionErrorKm <= 0 || msg.PeakSigma <= 0 ||
		math.IsNaN(msg.LatitudeDeg) || math.IsNaN(msg.LongitudeDeg) ||
		msg.LatitudeDeg < -90 || msg.LatitudeDeg > 90 ||
		msg.LongitudeDeg < -180 || msg.LongitudeDeg > 180 {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid report fields", ErrBadRequest)
	}
	capTime, err := parseUTC(msg.CaptureUTC)
	if err != nil {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid capture_utc", ErrBadRequest)
	}
	if hit, prevAck, err := s.checkDedupLocked(tx, auth.GroupID, auth.StationID, "report", msg.ObservationID, canonical); err != nil {
		return PostMessageAck{}, nil, err
	} else if hit {
		return prevAck, nil, nil
	}

	_, _ = tx.Exec(`DELETE FROM notices WHERE group_id = ? AND station_id = ? AND observation_id = ?`,
		auth.GroupID, auth.StationID, msg.ObservationID)

	// Load existing events for clique matching.
	candidates, err := s.loadEventCandidatesLocked(tx, auth.GroupID)
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	summary := matcher.ReportSummary{
		StationID:   auth.StationID,
		SiteGroup:   auth.SiteGroup,
		ObsID:       msg.ObservationID,
		CaptureUTC:  capTime,
		DurationMs:  msg.DurationMs,
		TimeErrorMs: msg.TimeErrorMs,
		TimeBasis:   msg.TimeBasis,
		LatDeg:      msg.LatitudeDeg,
		LonDeg:      msg.LongitudeDeg,
		PosErrorKm:  msg.PositionErrorKm,
		PeakSigma:   msg.PeakSigma,
	}
	dec := matcher.DecideEvent(summary, candidates, s.opts.MatchConfig)

	nowStr := formatUTC(now)
	chosenID := dec.MatchedEventID
	prevTier := ""
	createdNew := false
	if chosenID == "" {
		createdNew = true
		var nextNum int
		if err := tx.QueryRow(`SELECT next_event_num FROM groups WHERE group_id = ?`, auth.GroupID).Scan(&nextNum); err != nil {
			return PostMessageAck{}, nil, err
		}
		if _, err := tx.Exec(`UPDATE groups SET next_event_num = ? WHERE group_id = ?`, nextNum+1, auth.GroupID); err != nil {
			return PostMessageAck{}, nil, err
		}
		chosenID = strconv.Itoa(nextNum)
		amb := 0
		if dec.Ambiguous {
			amb = 1
		}
		if _, err := tx.Exec(
			`INSERT INTO events(group_id, event_id, created_utc, ambiguous) VALUES (?, ?, ?, ?)`,
			auth.GroupID, chosenID, nowStr, amb,
		); err != nil {
			return PostMessageAck{}, nil, err
		}
	} else {
		prevTier = s.computeEventTierLocked(tx, auth.GroupID, chosenID)
		if dec.Ambiguous {
			if _, err := tx.Exec(`UPDATE events SET ambiguous = 1 WHERE group_id = ? AND event_id = ?`, auth.GroupID, chosenID); err != nil {
				return PostMessageAck{}, nil, err
			}
		}
	}

	if _, err := tx.Exec(
		`INSERT INTO reports(group_id, event_id, station_id, site_group, observation_id, capture_utc, time_basis,
		 exposure_ms, duration_ms, frame_count, time_error_ms, latitude_deg, longitude_deg, position_error_km, peak_sigma, received_utc)
		 VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
		auth.GroupID, chosenID, auth.StationID, auth.SiteGroup, msg.ObservationID, formatUTC(capTime), msg.TimeBasis,
		msg.ExposureMs, msg.DurationMs, msg.FrameCount, msg.TimeErrorMs, msg.LatitudeDeg, msg.LongitudeDeg,
		msg.PositionErrorKm, msg.PeakSigma, nowStr,
	); err != nil {
		return PostMessageAck{}, nil, err
	}

	// Store symmetric links and determine which previously created events need event_link updates.
	var updatedExisting []string
	for _, relID := range dec.NewlyLinkedExisting {
		if relID == chosenID {
			continue
		}
		if _, err := tx.Exec(`INSERT OR IGNORE INTO event_links(group_id, event_id, related_event_id) VALUES (?, ?, ?)`, auth.GroupID, chosenID, relID); err != nil {
			return PostMessageAck{}, nil, err
		}
		res, err := tx.Exec(`INSERT OR IGNORE INTO event_links(group_id, event_id, related_event_id) VALUES (?, ?, ?)`, auth.GroupID, relID, chosenID)
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		if _, err := tx.Exec(`UPDATE events SET ambiguous = 1 WHERE group_id = ? AND event_id = ?`, auth.GroupID, relID); err != nil {
			return PostMessageAck{}, nil, err
		}
		if n, _ := res.RowsAffected(); n > 0 {
			updatedExisting = append(updatedExisting, relID)
		}
	}

	chosenLinks, err := s.eventLinksLocked(tx, auth.GroupID, chosenID)
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	chosenAmb := len(chosenLinks) > 0
	ack := PostMessageAck{
		OK:              true,
		ObservationID:   msg.ObservationID,
		EventID:         chosenID,
		RelatedEventIDs: chosenLinks,
		Ambiguous:       chosenAmb,
	}
	if err := s.saveDedupLocked(tx, auth.GroupID, auth.StationID, "report", msg.ObservationID, canonical, ack); err != nil {
		return PostMessageAck{}, nil, err
	}

	if _, err := s.appendUpdateLocked(tx, auth.GroupID, UpdateEnvelope{
		StationID:       auth.StationID,
		Nickname:        auth.Nickname,
		SiteGroup:       auth.SiteGroup,
		EventID:         chosenID,
		RelatedEventIDs: chosenLinks,
		Ambiguous:       chosenAmb,
		ServerUTC:       nowStr,
		Message:         raw,
	}); err != nil {
		return PostMessageAck{}, nil, err
	}

	var auditLines []string
	repAudit, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "report_received", auth.StationID, chosenID, map[string]any{
		"nickname":          auth.Nickname,
		"site_group":        auth.SiteGroup,
		"observation_id":    msg.ObservationID,
		"capture_utc":       formatUTC(capTime),
		"time_basis":        msg.TimeBasis,
		"exposure_ms":       msg.ExposureMs,
		"duration_ms":       msg.DurationMs,
		"frame_count":       msg.FrameCount,
		"time_error_ms":     msg.TimeErrorMs,
		"latitude_deg":      msg.LatitudeDeg,
		"longitude_deg":     msg.LongitudeDeg,
		"position_error_km": msg.PositionErrorKm,
		"peak_sigma":        msg.PeakSigma,
		"new_event":         createdNew,
		"ambiguous":         chosenAmb,
		"related_event_ids": chosenLinks,
	})
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	auditLines = append(auditLines, repAudit)

	newTier := s.computeEventTierLocked(tx, auth.GroupID, chosenID)
	if newTier != prevTier {
		tLn, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "event_tier_changed", "server", chosenID, map[string]any{
			"prev_tier": prevTier,
			"tier":      newTier,
		})
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		auditLines = append(auditLines, tLn)
	}

	// Rule 2: emit explicit event_link updates for previously created events whose links changed.
	sort.Strings(updatedExisting)
	for _, relID := range updatedExisting {
		links, err := s.eventLinksLocked(tx, auth.GroupID, relID)
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		linkPayload, _ := json.Marshal(map[string]any{
			"type":              "event_link",
			"event_id":          relID,
			"related_event_ids": links,
			"ambiguous":         true,
		})
		if _, err := s.appendUpdateLocked(tx, auth.GroupID, UpdateEnvelope{
			StationID:       "server",
			EventID:         relID,
			RelatedEventIDs: links,
			Ambiguous:       true,
			ServerUTC:       nowStr,
			Message:         linkPayload,
		}); err != nil {
			return PostMessageAck{}, nil, err
		}
		lLn, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "event_linked", "server", relID, map[string]any{
			"related_event_ids": links,
			"ambiguous":         true,
		})
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		auditLines = append(auditLines, lLn)
	}
	return ack, auditLines, nil
}

func (s *Store) handleCheckLocked(tx *sql.Tx, auth AuthContext, raw []byte, canonical string, now time.Time) (PostMessageAck, []string, error) {
	var msg struct {
		EventID string `json:"event_id"`
		Result  string `json:"result"`
	}
	if err := json.Unmarshal(raw, &msg); err != nil || msg.EventID == "" || !validCheckResult(msg.Result) {
		return PostMessageAck{}, nil, fmt.Errorf("%w: invalid check fields", ErrBadRequest)
	}
	var exists int
	if err := tx.QueryRow(`SELECT COUNT(1) FROM events WHERE group_id = ? AND event_id = ?`, auth.GroupID, msg.EventID).Scan(&exists); err != nil || exists == 0 {
		return PostMessageAck{}, nil, ErrNotFound
	}
	if hit, prevAck, err := s.checkDedupLocked(tx, auth.GroupID, auth.StationID, "check", msg.EventID, canonical); err != nil {
		return PostMessageAck{}, nil, err
	} else if hit {
		return prevAck, nil, nil
	}

	prevTier := s.computeEventTierLocked(tx, auth.GroupID, msg.EventID)
	var selfCount int
	_ = tx.QueryRow(`SELECT COUNT(1) FROM reports WHERE group_id = ? AND event_id = ? AND station_id = ?`,
		auth.GroupID, msg.EventID, auth.StationID).Scan(&selfCount)
	nowStr := formatUTC(now)
	if _, err := tx.Exec(
		`INSERT INTO checks(group_id, event_id, station_id, payload_json, received_utc) VALUES (?, ?, ?, ?, ?)`,
		auth.GroupID, msg.EventID, auth.StationID, string(raw), nowStr,
	); err != nil {
		return PostMessageAck{}, nil, err
	}
	ack := PostMessageAck{OK: true, EventID: msg.EventID}
	if err := s.saveDedupLocked(tx, auth.GroupID, auth.StationID, "check", msg.EventID, canonical, ack); err != nil {
		return PostMessageAck{}, nil, err
	}
	if _, err := s.appendUpdateLocked(tx, auth.GroupID, UpdateEnvelope{
		StationID: auth.StationID,
		Nickname:  auth.Nickname,
		SiteGroup: auth.SiteGroup,
		EventID:   msg.EventID,
		ServerUTC: nowStr,
		Message:   raw,
	}); err != nil {
		return PostMessageAck{}, nil, err
	}

	ckObj := map[string]any{}
	_ = json.Unmarshal(raw, &ckObj)
	ckObj["nickname"] = auth.Nickname
	ckObj["site_group"] = auth.SiteGroup
	ckObj["effective"] = (selfCount == 0)
	cLn, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "check_received", auth.StationID, msg.EventID, ckObj)
	if err != nil {
		return PostMessageAck{}, nil, err
	}
	auditLines := []string{cLn}
	newTier := s.computeEventTierLocked(tx, auth.GroupID, msg.EventID)
	if newTier != prevTier {
		tLn, err := s.appendAuditLocked(tx, auth.GroupID, nowStr, "event_tier_changed", "server", msg.EventID, map[string]any{
			"prev_tier": prevTier,
			"tier":      newTier,
		})
		if err != nil {
			return PostMessageAck{}, nil, err
		}
		auditLines = append(auditLines, tLn)
	}
	return ack, auditLines, nil
}

func (s *Store) loadEventCandidatesLocked(tx *sql.Tx, groupID string) ([]matcher.EventCandidate, error) {
	rows, err := tx.Query(
		`SELECT event_id, station_id, site_group, observation_id, capture_utc, time_basis,
		 duration_ms, time_error_ms, latitude_deg, longitude_deg, position_error_km, peak_sigma
		 FROM reports WHERE group_id = ? ORDER BY id ASC`,
		groupID,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	byID := make(map[string]*matcher.EventCandidate)
	var order []string
	for rows.Next() {
		var eid, capStr string
		var r matcher.ReportSummary
		if err := rows.Scan(&eid, &r.StationID, &r.SiteGroup, &r.ObsID, &capStr, &r.TimeBasis,
			&r.DurationMs, &r.TimeErrorMs, &r.LatDeg, &r.LonDeg, &r.PosErrorKm, &r.PeakSigma); err != nil {
			return nil, err
		}
		t, err := parseUTC(capStr)
		if err != nil {
			continue
		}
		r.CaptureUTC = t
		c, ok := byID[eid]
		if !ok {
			c = &matcher.EventCandidate{EventID: eid}
			byID[eid] = c
			order = append(order, eid)
		}
		c.Reports = append(c.Reports, r)
	}
	out := make([]matcher.EventCandidate, 0, len(order))
	for _, eid := range order {
		out = append(out, *byID[eid])
	}
	return out, nil
}

func (s *Store) eventLinksLocked(tx *sql.Tx, groupID, eventID string) ([]string, error) {
	rows, err := tx.Query(`SELECT related_event_id FROM event_links WHERE group_id = ? AND event_id = ? ORDER BY related_event_id ASC`, groupID, eventID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := make([]string, 0)
	for rows.Next() {
		var rel string
		if err := rows.Scan(&rel); err != nil {
			return nil, err
		}
		out = append(out, rel)
	}
	return out, nil
}

func (s *Store) GetSnapshot(token string) (Snapshot, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return Snapshot{}, err
	}
	defer tx.Rollback()

	auth, err := s.authLocked(tx, token)
	if err != nil {
		return Snapshot{}, err
	}

	var snap Snapshot
	var closed int
	if err := tx.QueryRow(
		`SELECT group_id, name, closes_utc, closed, next_cursor FROM groups WHERE group_id = ?`,
		auth.GroupID,
	).Scan(&snap.Group.GroupID, &snap.Group.Name, &snap.Group.ClosesUTC, &closed, &snap.Cursor); err != nil {
		return Snapshot{}, err
	}
	snap.Group.Closed = closed != 0

	// Report and check tallies per station.
	repCounts := make(map[string]int)
	if rows, err := tx.Query(`SELECT station_id, COUNT(1) FROM reports WHERE group_id = ? GROUP BY station_id`, auth.GroupID); err == nil {
		for rows.Next() {
			var sid string
			var cnt int
			_ = rows.Scan(&sid, &cnt)
			repCounts[sid] = cnt
		}
		rows.Close()
	}
	chkCounts := make(map[string]int)
	if rows, err := tx.Query(`SELECT station_id, COUNT(1) FROM checks WHERE group_id = ? GROUP BY station_id`, auth.GroupID); err == nil {
		for rows.Next() {
			var sid string
			var cnt int
			_ = rows.Scan(&sid, &cnt)
			chkCounts[sid] = cnt
		}
		rows.Close()
	}

	now := s.opts.Now()
	// Also the removed stations, which are not in the roster: what they reported stays.
	members := make(map[string]stationName)
	snap.Roster = make([]RosterMember, 0)
	mRows, err := tx.Query(
		`SELECT station_id, nickname, site_group, role, aperture_mm, status, accepts_notices, last_seen_utc, revoked
		 FROM members WHERE group_id = ? ORDER BY station_id ASC`,
		auth.GroupID,
	)
	if err != nil {
		return Snapshot{}, err
	}
	for mRows.Next() {
		var m RosterMember
		var accepts, revoked int
		if err := mRows.Scan(&m.StationID, &m.Nickname, &m.SiteGroup, &m.Role, &m.ApertureMm, &m.Status, &accepts, &m.LastSeenUTC, &revoked); err != nil {
			mRows.Close()
			return Snapshot{}, err
		}
		members[m.StationID] = stationName{m.Nickname, m.SiteGroup}
		if revoked != 0 {
			continue
		}
		m.AcceptsNotices = accepts != 0
		m.ReportCount = repCounts[m.StationID]
		m.CheckCount = chkCounts[m.StationID]
		if seen, err := parseUTC(m.LastSeenUTC); err == nil {
			m.Online = now.Sub(seen) <= s.opts.PresenceExpiry
		}
		snap.Roster = append(snap.Roster, m)
	}
	mRows.Close()

	// Active unexpired notices.
	snap.ActiveNotices = make([]ActiveNotice, 0)
	nowStr := formatUTC(now)
	nRows, err := tx.Query(
		`SELECT station_id, observation_id, capture_utc, exposure_ms, time_error_ms, expires_utc
		 FROM notices WHERE group_id = ? AND expires_utc > ? ORDER BY capture_utc ASC`,
		auth.GroupID, nowStr,
	)
	if err != nil {
		return Snapshot{}, err
	}
	for nRows.Next() {
		var n ActiveNotice
		if err := nRows.Scan(&n.StationID, &n.ObservationID, &n.CaptureUTC, &n.ExposureMs, &n.TimeErrorMs, &n.ExpiresUTC); err != nil {
			nRows.Close()
			return Snapshot{}, err
		}
		n.Nickname = members[n.StationID].nickname
		snap.ActiveNotices = append(snap.ActiveNotices, n)
	}
	nRows.Close()

	// Events, reports, checks, and links.
	snap.Events = make([]EventSummary, 0)
	evByID := make(map[string]*EventSummary)
	var evOrder []string
	eRows, err := tx.Query(`SELECT event_id, created_utc, ambiguous FROM events WHERE group_id = ? ORDER BY CAST(event_id AS INTEGER) ASC`, auth.GroupID)
	if err != nil {
		return Snapshot{}, err
	}
	for eRows.Next() {
		var ev EventSummary
		var amb int
		if err := eRows.Scan(&ev.EventID, &ev.CreatedUTC, &amb); err != nil {
			eRows.Close()
			return Snapshot{}, err
		}
		ev.Ambiguous = amb != 0
		ev.Reports = make([]ReportView, 0)
		ev.Checks = make(map[string]json.RawMessage)
		ev.RelatedEventIDs = make([]string, 0)
		evCopy := ev
		evByID[ev.EventID] = &evCopy
		evOrder = append(evOrder, ev.EventID)
	}
	eRows.Close()

	rRows, err := tx.Query(
		`SELECT event_id, station_id, site_group, observation_id, capture_utc, time_basis,
		 exposure_ms, duration_ms, frame_count, time_error_ms, latitude_deg, longitude_deg,
		 position_error_km, peak_sigma, received_utc
		 FROM reports WHERE group_id = ? ORDER BY id ASC`,
		auth.GroupID,
	)
	if err != nil {
		return Snapshot{}, err
	}
	for rRows.Next() {
		var eid string
		var rv ReportView
		if err := rRows.Scan(&eid, &rv.StationID, &rv.SiteGroup, &rv.ObservationID, &rv.CaptureUTC, &rv.TimeBasis,
			&rv.ExposureMs, &rv.DurationMs, &rv.FrameCount, &rv.TimeErrorMs, &rv.LatitudeDeg, &rv.LongitudeDeg,
			&rv.PositionErrorKm, &rv.PeakSigma, &rv.ReceivedUTC); err != nil {
			rRows.Close()
			return Snapshot{}, err
		}
		rv.Nickname = members[rv.StationID].nickname
		if ev, ok := evByID[eid]; ok {
			ev.Reports = append(ev.Reports, rv)
		}
	}
	rRows.Close()

	cRows, err := tx.Query(`SELECT event_id, station_id, payload_json FROM checks WHERE group_id = ?`, auth.GroupID)
	if err != nil {
		return Snapshot{}, err
	}
	for cRows.Next() {
		var eid, sid, payload string
		if err := cRows.Scan(&eid, &sid, &payload); err != nil {
			cRows.Close()
			return Snapshot{}, err
		}
		if ev, ok := evByID[eid]; ok {
			ev.Checks[sid] = checkWithStation(payload, members[sid])
		}
	}
	cRows.Close()

	lRows, err := tx.Query(`SELECT event_id, related_event_id FROM event_links WHERE group_id = ? ORDER BY related_event_id ASC`, auth.GroupID)
	if err != nil {
		return Snapshot{}, err
	}
	for lRows.Next() {
		var eid, rel string
		if err := lRows.Scan(&eid, &rel); err != nil {
			lRows.Close()
			return Snapshot{}, err
		}
		if ev, ok := evByID[eid]; ok {
			ev.RelatedEventIDs = append(ev.RelatedEventIDs, rel)
		}
	}
	lRows.Close()

	for _, eid := range evOrder {
		snap.Events = append(snap.Events, *evByID[eid])
	}
	return snap, nil
}

// ExportGroup returns the complete, unpruned host record for a group without any bearer tokens.
func (s *Store) ExportGroup(groupID, hostToken string) (GroupExport, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return GroupExport{}, err
	}
	defer tx.Rollback()

	auth, err := s.authLocked(tx, hostToken)
	if err != nil || !auth.IsHost || auth.GroupID != groupID {
		return GroupExport{}, ErrForbidden
	}

	now := s.opts.Now()
	exp := GroupExport{
		ExportVersion: "1.0",
		ExportedUTC:   formatUTC(now),
		MatchConfig:   s.opts.MatchConfig,
		Roster:        make([]ExportMember, 0),
		Events:        make([]EventSummary, 0),
		Timeline:      make([]AuditEntry, 0),
	}
	var closed int
	if err := tx.QueryRow(`SELECT group_id, name, closes_utc, closed FROM groups WHERE group_id = ?`, groupID).
		Scan(&exp.Group.GroupID, &exp.Group.Name, &exp.Group.ClosesUTC, &closed); err != nil {
		return GroupExport{}, err
	}
	exp.Group.Closed = closed != 0

	repCounts := make(map[string]int)
	if rows, err := tx.Query(`SELECT station_id, COUNT(1) FROM reports WHERE group_id = ? GROUP BY station_id`, groupID); err == nil {
		for rows.Next() {
			var sid string
			var cnt int
			_ = rows.Scan(&sid, &cnt)
			repCounts[sid] = cnt
		}
		rows.Close()
	}
	chkCounts := make(map[string]int)
	if rows, err := tx.Query(`SELECT station_id, COUNT(1) FROM checks WHERE group_id = ? GROUP BY station_id`, groupID); err == nil {
		for rows.Next() {
			var sid string
			var cnt int
			_ = rows.Scan(&sid, &cnt)
			chkCounts[sid] = cnt
		}
		rows.Close()
	}

	members := make(map[string]stationName)
	mRows, err := tx.Query(
		`SELECT station_id, nickname, site_group, role, aperture_mm, status, accepts_notices, last_seen_utc, revoked
		 FROM members WHERE group_id = ? ORDER BY station_id ASC`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for mRows.Next() {
		var em ExportMember
		var accepts, revoked int
		if err := mRows.Scan(&em.StationID, &em.Nickname, &em.SiteGroup, &em.Role, &em.ApertureMm,
			&em.Status, &accepts, &em.LastSeenUTC, &revoked); err != nil {
			mRows.Close()
			return GroupExport{}, err
		}
		em.AcceptsNotices = accepts != 0
		em.Revoked = revoked != 0
		em.ReportCount = repCounts[em.StationID]
		em.CheckCount = chkCounts[em.StationID]
		if seen, err := parseUTC(em.LastSeenUTC); err == nil {
			em.Online = !em.Revoked && now.Sub(seen) <= s.opts.PresenceExpiry
		}
		members[em.StationID] = stationName{em.Nickname, em.SiteGroup}
		exp.Roster = append(exp.Roster, em)
	}
	mRows.Close()

	evByID := make(map[string]*EventSummary)
	var evOrder []string
	eRows, err := tx.Query(`SELECT event_id, created_utc, ambiguous FROM events WHERE group_id = ? ORDER BY CAST(event_id AS INTEGER) ASC`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for eRows.Next() {
		var ev EventSummary
		var amb int
		if err := eRows.Scan(&ev.EventID, &ev.CreatedUTC, &amb); err != nil {
			eRows.Close()
			return GroupExport{}, err
		}
		ev.Ambiguous = amb != 0
		ev.Reports = make([]ReportView, 0)
		ev.Checks = make(map[string]json.RawMessage)
		ev.RelatedEventIDs = make([]string, 0)
		c := ev
		evByID[ev.EventID] = &c
		evOrder = append(evOrder, ev.EventID)
	}
	eRows.Close()

	rRows, err := tx.Query(
		`SELECT event_id, station_id, site_group, observation_id, capture_utc, time_basis,
		 exposure_ms, duration_ms, frame_count, time_error_ms, latitude_deg, longitude_deg,
		 position_error_km, peak_sigma, received_utc
		 FROM reports WHERE group_id = ? ORDER BY id ASC`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for rRows.Next() {
		var eid string
		var rv ReportView
		if err := rRows.Scan(&eid, &rv.StationID, &rv.SiteGroup, &rv.ObservationID, &rv.CaptureUTC, &rv.TimeBasis,
			&rv.ExposureMs, &rv.DurationMs, &rv.FrameCount, &rv.TimeErrorMs, &rv.LatitudeDeg, &rv.LongitudeDeg,
			&rv.PositionErrorKm, &rv.PeakSigma, &rv.ReceivedUTC); err != nil {
			rRows.Close()
			return GroupExport{}, err
		}
		rv.Nickname = members[rv.StationID].nickname
		if ev, ok := evByID[eid]; ok {
			ev.Reports = append(ev.Reports, rv)
		}
	}
	rRows.Close()

	cRows, err := tx.Query(`SELECT event_id, station_id, payload_json FROM checks WHERE group_id = ?`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for cRows.Next() {
		var eid, sid, payload string
		if err := cRows.Scan(&eid, &sid, &payload); err != nil {
			cRows.Close()
			return GroupExport{}, err
		}
		if ev, ok := evByID[eid]; ok {
			ev.Checks[sid] = checkWithStation(payload, members[sid])
		}
	}
	cRows.Close()

	lRows, err := tx.Query(`SELECT event_id, related_event_id FROM event_links WHERE group_id = ? ORDER BY related_event_id ASC`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for lRows.Next() {
		var eid, rel string
		if err := lRows.Scan(&eid, &rel); err != nil {
			lRows.Close()
			return GroupExport{}, err
		}
		if ev, ok := evByID[eid]; ok {
			ev.RelatedEventIDs = append(ev.RelatedEventIDs, rel)
		}
	}
	lRows.Close()

	for _, eid := range evOrder {
		exp.Events = append(exp.Events, *evByID[eid])
	}

	aRows, err := tx.Query(
		`SELECT seq, server_utc, kind, station_id, event_id, payload_json
		 FROM audit_log WHERE group_id = ? ORDER BY seq ASC`, groupID)
	if err != nil {
		return GroupExport{}, err
	}
	for aRows.Next() {
		var ae AuditEntry
		var payload string
		if err := aRows.Scan(&ae.Seq, &ae.ServerUTC, &ae.Kind, &ae.StationID, &ae.EventID, &payload); err != nil {
			aRows.Close()
			return GroupExport{}, err
		}
		ae.Payload = json.RawMessage(payload)
		exp.Timeline = append(exp.Timeline, ae)
	}
	aRows.Close()
	return exp, nil
}

func (s *Store) GetUpdates(token string, after int64) (UpdatesBatch, AuthContext, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	tx, err := s.db.Begin()
	if err != nil {
		return UpdatesBatch{}, AuthContext{}, err
	}
	defer tx.Rollback()

	auth, err := s.authLocked(tx, token)
	if err != nil {
		return UpdatesBatch{}, AuthContext{}, err
	}
	var currentCursor int64
	if err := tx.QueryRow(`SELECT next_cursor FROM groups WHERE group_id = ?`, auth.GroupID).Scan(&currentCursor); err != nil {
		return UpdatesBatch{}, auth, err
	}
	if after == currentCursor {
		return UpdatesBatch{Updates: []UpdateEnvelope{}, NextCursor: currentCursor}, auth, nil
	}
	if after > currentCursor {
		return UpdatesBatch{}, auth, ErrCursorExpired
	}
	var oldest sql.NullInt64
	if err := tx.QueryRow(`SELECT MIN(cursor) FROM updates_log WHERE group_id = ?`, auth.GroupID).Scan(&oldest); err != nil {
		return UpdatesBatch{}, auth, err
	}
	if !oldest.Valid || after+1 < oldest.Int64 {
		return UpdatesBatch{}, auth, ErrCursorExpired
	}

	rows, err := tx.Query(
		`SELECT envelope_json FROM updates_log WHERE group_id = ? AND cursor > ? ORDER BY cursor ASC`,
		auth.GroupID, after,
	)
	if err != nil {
		return UpdatesBatch{}, auth, err
	}
	defer rows.Close()
	batch := UpdatesBatch{Updates: make([]UpdateEnvelope, 0), NextCursor: currentCursor}
	for rows.Next() {
		var raw string
		if err := rows.Scan(&raw); err != nil {
			return UpdatesBatch{}, auth, err
		}
		var env UpdateEnvelope
		if err := json.Unmarshal([]byte(raw), &env); err == nil {
			batch.Updates = append(batch.Updates, env)
		}
	}
	return batch, auth, nil
}
