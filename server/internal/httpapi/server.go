// Package httpapi serves the /v1 HTTPS/JSON collaboration protocol over net/http.
package httpapi

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"strconv"
	"strings"
	"time"

	"github.com/ppissias/SeleneWatch/server/internal/store"
)

const (
	Version        = "1.0.0-draft"
	maxBodyBytes   = 256 * 1024
	defaultPollMax = 25 * time.Second
)

// Server wraps a Store and exposes the /v1 HTTP API.
type Server struct {
	store       *store.Store
	pollTimeout time.Duration
	mux         *http.ServeMux
}

func New(st *store.Store, pollTimeout time.Duration) *Server {
	if pollTimeout <= 0 {
		pollTimeout = defaultPollMax
	}
	s := &Server{
		store:       st,
		pollTimeout: pollTimeout,
		mux:         http.NewServeMux(),
	}
	s.routes()
	return s
}

func (s *Server) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	s.mux.ServeHTTP(w, r)
}

func (s *Server) routes() {
	s.mux.HandleFunc("GET /v1/health", s.handleHealth)
	s.mux.HandleFunc("POST /v1/groups", s.handleCreateGroup)
	s.mux.HandleFunc("POST /v1/groups/{id}/close", s.handleCloseGroup)
	s.mux.HandleFunc("POST /v1/groups/{id}/invites", s.handleCreateInvite)
	s.mux.HandleFunc("POST /v1/joins", s.handleRequestJoin)
	s.mux.HandleFunc("GET /v1/join", s.handleGetJoin)
	s.mux.HandleFunc("GET /v1/groups/{id}/joins", s.handleListJoins)
	s.mux.HandleFunc("POST /v1/joins/{id}/approve", s.handleApproveJoin)
	s.mux.HandleFunc("DELETE /v1/groups/{id}/members/{station}", s.handleRevokeMember)
	s.mux.HandleFunc("PUT /v1/presence", s.handlePresence)
	s.mux.HandleFunc("POST /v1/messages", s.handlePostMessage)
	s.mux.HandleFunc("GET /v1/snapshot", s.handleSnapshot)
	s.mux.HandleFunc("GET /v1/updates", s.handleUpdates)
	s.mux.HandleFunc("GET /v1/groups/{id}/export", s.handleExportGroup)
}

func bearerToken(r *http.Request) string {
	h := strings.TrimSpace(r.Header.Get("Authorization"))
	if len(h) > 7 && strings.EqualFold(h[:7], "Bearer ") {
		return strings.TrimSpace(h[7:])
	}
	return ""
}

func readBody(w http.ResponseWriter, r *http.Request) ([]byte, error) {
	r.Body = http.MaxBytesReader(w, r.Body, maxBodyBytes)
	defer r.Body.Close()
	return io.ReadAll(r.Body)
}

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.Header().Set("Cache-Control", "no-store")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}

func writeStoreError(w http.ResponseWriter, err error) {
	switch {
	case errors.Is(err, store.ErrBadRequest):
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request", "detail": err.Error()})
	case errors.Is(err, store.ErrForbidden):
		writeJSON(w, http.StatusForbidden, map[string]string{"error": "forbidden"})
	case errors.Is(err, store.ErrNotFound):
		writeJSON(w, http.StatusNotFound, map[string]string{"error": "not_found"})
	case errors.Is(err, store.ErrConflict):
		writeJSON(w, http.StatusConflict, map[string]string{"error": "conflict", "detail": err.Error()})
	case errors.Is(err, store.ErrCursorExpired):
		writeJSON(w, http.StatusGone, map[string]string{"error": "cursor_expired"})
	case errors.Is(err, store.ErrRateLimited):
		writeJSON(w, http.StatusTooManyRequests, map[string]string{"error": "notice_rate_limit"})
	case errors.Is(err, store.ErrGroupExists):
		writeJSON(w, http.StatusConflict, map[string]string{
			"error":  "group_exists",
			"detail": "this server already has its group; for another one, start a server with a new database",
		})
	case errors.Is(err, store.ErrGroupClosed):
		writeJSON(w, http.StatusForbidden, map[string]string{"error": "group_closed"})
	default:
		writeJSON(w, http.StatusInternalServerError, map[string]string{"error": "internal_error", "detail": err.Error()})
	}
}

func (s *Server) handleHealth(w http.ResponseWriter, r *http.Request) {
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "version": Version})
}

func (s *Server) handleCreateGroup(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	var req struct {
		Name      string `json:"name"`
		ClosesUTC string `json:"closes_utc"`
	}
	if err := json.Unmarshal(body, &req); err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_json"})
		return
	}
	res, err := s.store.CreateGroup(req.Name, req.ClosesUTC)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, res)
}

func (s *Server) handleCloseGroup(w http.ResponseWriter, r *http.Request) {
	if err := s.store.CloseGroup(r.PathValue("id"), bearerToken(r)); err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

func (s *Server) handleCreateInvite(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	var req struct {
		ExpiresMinutes int    `json:"expires_minutes"`
		Label          string `json:"label"`
	}
	if len(body) > 0 {
		if err := json.Unmarshal(body, &req); err != nil {
			writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_json"})
			return
		}
	}
	res, err := s.store.CreateInvite(r.PathValue("id"), bearerToken(r), req.ExpiresMinutes, req.Label)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, res)
}

func (s *Server) handleRequestJoin(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	var req struct {
		InviteCode string `json:"invite_code"`
		Nickname   string `json:"nickname"`
		SiteGroup  string `json:"site_group"`
		Role       string `json:"role"`
		ApertureMm int    `json:"aperture_mm"`
	}
	if err := json.Unmarshal(body, &req); err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_json"})
		return
	}
	res, err := s.store.RequestJoin(req.InviteCode, req.Nickname, req.SiteGroup, req.Role, req.ApertureMm)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, res)
}

func (s *Server) handleGetJoin(w http.ResponseWriter, r *http.Request) {
	res, err := s.store.GetJoinStatus(bearerToken(r))
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, res)
}

func (s *Server) handleListJoins(w http.ResponseWriter, r *http.Request) {
	joins, err := s.store.ListPendingJoins(r.PathValue("id"), bearerToken(r))
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"joins": joins})
}

func (s *Server) handleApproveJoin(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	var req struct {
		Approved bool   `json:"approved"`
		Role     string `json:"role"`
	}
	if err := json.Unmarshal(body, &req); err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_json"})
		return
	}
	res, err := s.store.ApproveJoin(r.PathValue("id"), bearerToken(r), req.Approved, req.Role)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, res)
}

func (s *Server) handleRevokeMember(w http.ResponseWriter, r *http.Request) {
	if err := s.store.RevokeMember(r.PathValue("id"), bearerToken(r), r.PathValue("station")); err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

func (s *Server) handlePresence(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	var req struct {
		Status         string `json:"status"`
		AcceptsNotices *bool  `json:"accepts_notices"`
		ApertureMm     *int   `json:"aperture_mm"`
	}
	if len(body) > 0 {
		if err := json.Unmarshal(body, &req); err != nil {
			writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_json"})
			return
		}
	}
	if err := s.store.UpdatePresence(bearerToken(r), req.Status, req.AcceptsNotices, req.ApertureMm); err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

func (s *Server) handlePostMessage(w http.ResponseWriter, r *http.Request) {
	body, err := readBody(w, r)
	if err != nil {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "bad_request"})
		return
	}
	ack, err := s.store.PostMessage(bearerToken(r), body)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, ack)
}

func (s *Server) handleSnapshot(w http.ResponseWriter, r *http.Request) {
	snap, err := s.store.GetSnapshot(bearerToken(r))
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, snap)
}

func (s *Server) handleUpdates(w http.ResponseWriter, r *http.Request) {
	afterStr := r.URL.Query().Get("after")
	after, err := strconv.ParseInt(afterStr, 10, 64)
	if err != nil || after < 0 {
		writeJSON(w, http.StatusBadRequest, map[string]string{"error": "invalid_after_cursor"})
		return
	}
	token := bearerToken(r)
	batch, auth, err := s.store.GetUpdates(token, after)
	if err != nil {
		writeStoreError(w, err)
		return
	}
	if len(batch.Updates) > 0 {
		writeJSON(w, http.StatusOK, batch)
		return
	}

	// Long-poll wait up to s.pollTimeout (25 s default, well below reverse-proxy 100 s limit).
	ctx, cancel := context.WithTimeout(r.Context(), s.pollTimeout)
	defer cancel()

	for {
		stationID := auth.StationID
		if auth.IsHost {
			stationID = ""
		}
		updateCh, revokeCh, unsub := s.store.Subscribe(auth.GroupID, stationID)
		// Re-check after subscribing to close any race between GetUpdates and Subscribe.
		batch, auth, err = s.store.GetUpdates(token, after)
		if err != nil {
			unsub()
			writeStoreError(w, err)
			return
		}
		if len(batch.Updates) > 0 {
			unsub()
			writeJSON(w, http.StatusOK, batch)
			return
		}

		select {
		case <-revokeCh:
			unsub()
			writeJSON(w, http.StatusForbidden, map[string]string{"error": "forbidden"})
			return
		case <-updateCh:
			unsub()
			batch, auth, err = s.store.GetUpdates(token, after)
			if err != nil {
				writeStoreError(w, err)
				return
			}
			// A stopping server answers at once, with or without news.
			if len(batch.Updates) > 0 || s.store.Stopping() {
				writeJSON(w, http.StatusOK, batch)
				return
			}
		case <-ctx.Done():
			unsub()
			if errors.Is(r.Context().Err(), context.Canceled) {
				return
			}
			// Normal long-poll timeout: return empty batch with current cursor.
			batch, _, err = s.store.GetUpdates(token, after)
			if err != nil {
				writeStoreError(w, err)
				return
			}
			writeJSON(w, http.StatusOK, batch)
			return
		}
	}
}

func (s *Server) handleExportGroup(w http.ResponseWriter, r *http.Request) {
	exp, err := s.store.ExportGroup(r.PathValue("id"), bearerToken(r))
	if err != nil {
		writeStoreError(w, err)
		return
	}
	writeJSON(w, http.StatusOK, exp)
}
