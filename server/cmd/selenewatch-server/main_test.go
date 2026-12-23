package main

import (
	"context"
	"encoding/json"
	"io"
	"net"
	"net/http"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/ppissias/SeleneWatch/server/internal/httpapi"
	"github.com/ppissias/SeleneWatch/server/internal/store"
)

type answer struct {
	status int
	body   string
	err    error
}

func request(method, url, token, body string) answer {
	req, err := http.NewRequest(method, url, strings.NewReader(body))
	if err != nil {
		return answer{err: err}
	}
	req.Header.Set("Authorization", "Bearer "+token)
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return answer{err: err}
	}
	defer resp.Body.Close()
	raw, err := io.ReadAll(resp.Body)
	return answer{status: resp.StatusCode, body: string(raw), err: err}
}

// Stopping the server must answer a waiting observer and a last export before
// the database closes. It used to close the database first, so both failed.
func TestStopFinishesOpenRequestsBeforeClosingTheStore(t *testing.T) {
	dbPath := filepath.Join(t.TempDir(), "server.sqlite")
	st, err := store.Open(dbPath, store.DefaultOptions())
	if err != nil {
		t.Fatalf("open store: %v", err)
	}
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatalf("listen: %v", err)
	}
	ctx, stop := context.WithCancel(context.Background())
	defer stop()

	// The export reaches the store only after the stop has begun.
	api := httpapi.New(st, 20*time.Second)
	exportStarted := make(chan struct{})
	srv := &http.Server{Handler: http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if strings.HasSuffix(r.URL.Path, "/export") {
			close(exportStarted)
			<-ctx.Done()
			time.Sleep(200 * time.Millisecond)
		}
		api.ServeHTTP(w, r)
	})}
	served := make(chan error, 1)
	go func() { served <- serve(ctx, srv, ln, st) }()

	base := "http://" + ln.Addr().String()
	closes := time.Now().UTC().Add(time.Hour).Format(time.RFC3339)
	created := request("POST", base+"/v1/groups", "", `{"name":"Stop test","closes_utc":"`+closes+`"}`)
	if created.err != nil || created.status != http.StatusOK {
		t.Fatalf("create group: %+v", created)
	}
	var group store.CreateGroupResult
	if err := json.Unmarshal([]byte(created.body), &group); err != nil {
		t.Fatalf("group: %v", err)
	}
	snapshot := request("GET", base+"/v1/snapshot", group.HostToken, "")
	var state struct {
		Cursor int64 `json:"cursor"`
	}
	if err := json.Unmarshal([]byte(snapshot.body), &state); err != nil {
		t.Fatalf("snapshot %+v: %v", snapshot, err)
	}

	poll := make(chan answer, 1)
	export := make(chan answer, 1)
	cursor, _ := json.Marshal(state.Cursor)
	go func() { poll <- request("GET", base+"/v1/updates?after="+string(cursor), group.HostToken, "") }()
	go func() { export <- request("GET", base+"/v1/groups/"+group.GroupID+"/export", group.HostToken, "") }()
	<-exportStarted
	time.Sleep(200 * time.Millisecond) // Let the poll start waiting too.

	started := time.Now()
	stop()
	for name, ch := range map[string]chan answer{"waiting observer": poll, "last export": export} {
		select {
		case got := <-ch:
			if got.err != nil || got.status != http.StatusOK {
				t.Errorf("%s: want 200, got %+v", name, got)
			}
		case <-time.After(5 * time.Second):
			t.Fatalf("%s was not answered", name)
		}
	}
	select {
	case err := <-served:
		if err != nil {
			t.Fatalf("serve: %v", err)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("the server did not stop")
	}
	if took := time.Since(started); took > shutdownLimit {
		t.Errorf("stopping took %v", took)
	}

	// The database was closed cleanly and holds the group.
	again, err := store.Open(dbPath, store.DefaultOptions())
	if err != nil {
		t.Fatalf("open the store again: %v", err)
	}
	defer again.Close()
	if _, err := again.GetSnapshot(group.HostToken); err != nil {
		t.Errorf("snapshot after stopping: %v", err)
	}
}
