// SeleneWatchServer is the standalone HTTP/JSON + SQLite collaboration server
// for Feature-93 ("Watch lunar flashes together").
package main

import (
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"

	"github.com/ppissias/SeleneWatch/server/internal/httpapi"
	"github.com/ppissias/SeleneWatch/server/internal/store"
)

// How long open requests may take to finish when the server stops. SeleneWatch
// ends a server that has not stopped after 2.3 s.
const shutdownLimit = 2 * time.Second

// serve answers requests until ctx ends. It then answers the waiting observers,
// lets the open requests finish, and closes the store last.
func serve(ctx context.Context, srv *http.Server, ln net.Listener, st *store.Store) error {
	srv.RegisterOnShutdown(st.ReleaseWaiters)
	drained := make(chan struct{})
	serveCtx, cancelServe := context.WithCancel(ctx)
	go func() {
		defer close(drained)
		<-serveCtx.Done()
		limit, cancel := context.WithTimeout(context.Background(), shutdownLimit)
		defer cancel()
		if err := srv.Shutdown(limit); err != nil {
			_ = srv.Close()
		}
	}()
	err := srv.Serve(ln)
	cancelServe()
	<-drained
	if closeErr := st.Close(); err == nil || errors.Is(err, http.ErrServerClosed) {
		err = closeErr
	}
	return err
}

func main() {
	listenAddr := flag.String("listen", "127.0.0.1:8787", "TCP listen address (use 127.0.0.1:0 for ephemeral port)")
	dbPath := flag.String("db", ":memory:", "SQLite database path (or :memory:)")
	auditLogPath := flag.String("audit-log", "", "Optional append-only JSONL audit log path")
	cursorLimit := flag.Int("cursor-limit", 500, "Maximum updates retained in the cursor log")
	pollTimeout := flag.Duration("poll-timeout", 25*time.Second, "Maximum long-poll wait duration")
	shutdownOnStdinEOF := flag.Bool("shutdown-on-stdin-eof", false, "Exit cleanly when stdin closes (for desktop child-process ownership)")
	flag.Parse()

	opts := store.DefaultOptions()
	opts.CursorRetentionUpdates = *cursorLimit
	opts.AuditLogPath = *auditLogPath
	st, err := store.Open(*dbPath, opts)
	if err != nil {
		fmt.Fprintf(os.Stderr, "SeleneWatchServer: failed to open store: %v\n", err)
		os.Exit(1)
	}

	ln, err := net.Listen("tcp", *listenAddr)
	if err != nil {
		fmt.Fprintf(os.Stderr, "SeleneWatchServer: failed to listen on %s: %v\n", *listenAddr, err)
		_ = st.Close()
		os.Exit(1)
	}

	api := httpapi.New(st, *pollTimeout)
	srv := &http.Server{
		Handler:           api,
		ReadHeaderTimeout: 10 * time.Second,
		WriteTimeout:      *pollTimeout + 15*time.Second,
		IdleTimeout:       60 * time.Second,
	}

	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	if *shutdownOnStdinEOF {
		go func() {
			_, _ = io.Copy(io.Discard, os.Stdin)
			stop()
		}()
	}

	ready, _ := json.Marshal(map[string]any{
		"ready":   true,
		"listen":  ln.Addr().String(),
		"url":     "http://" + ln.Addr().String(),
		"version": httpapi.Version,
	})
	fmt.Println(string(ready))

	if err := serve(ctx, srv, ln, st); err != nil {
		fmt.Fprintf(os.Stderr, "SeleneWatchServer: serve error: %v\n", err)
		os.Exit(1)
	}
}
