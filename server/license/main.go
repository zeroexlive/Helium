package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"log"
	"net"
	"net/http"
	"os"
	"os/signal"
	"strings"
	"sync"
	"syscall"
	"time"
)

const (
	version      = "1"
	maxBodyBytes = 64 << 10 // 64 KiB JSON body cap
	trialDays    = 14
)

type config struct {
	Addr              string
	DataDir           string
	AdminPasswordHash string
	AdminToken        string
	// AdminTOTPSecret provisions 2FA from the environment (base32). When
	// set, TOTP is always required and dashboard enrollment/disable is
	// refused until the variable is removed.
	AdminTOTPSecret string
	// Require2FA forces enrollment before any admin API access when 2FA
	// is not yet enabled.
	Require2FA bool
	// Reset2FA clears stored 2FA enrollment at startup (lockout recovery;
	// audited). Remove the variable after use.
	Reset2FA      bool
	Dev           bool
	SessionSecret string
	TrustProxy    bool

	// Rate limits (requests per window per IP). Generous defaults; tests
	// override with small values.
	RateLimit      int
	RateWindow     time.Duration
	LoginRateLimit int
	LoginWindow    time.Duration

	Now func() time.Time
}

func configFromEnv() (config, error) {
	cfg := config{
		Addr:              envOr("HELIUM_LICENSE_ADDR", ":8090"),
		DataDir:           envOr("HELIUM_LICENSE_DATA_DIR", "./data"),
		AdminPasswordHash: os.Getenv("HELIUM_LICENSE_ADMIN_PASSWORD_HASH"),
		AdminToken:        os.Getenv("HELIUM_LICENSE_ADMIN_TOKEN"),
		AdminTOTPSecret:   os.Getenv("HELIUM_LICENSE_ADMIN_TOTP_SECRET"),
		Require2FA:        os.Getenv("HELIUM_LICENSE_REQUIRE_2FA") == "1",
		Reset2FA:          os.Getenv("HELIUM_LICENSE_RESET_2FA") == "1",
		Dev:               os.Getenv("HELIUM_LICENSE_DEV") == "1",
		SessionSecret:     os.Getenv("HELIUM_LICENSE_SESSION_SECRET"),
		TrustProxy:        os.Getenv("HELIUM_LICENSE_TRUST_PROXY") == "1",
		RateLimit:         600,
		RateWindow:        time.Minute,
		LoginRateLimit:    10,
		LoginWindow:       5 * time.Minute,
		Now:               time.Now,
	}
	if cfg.AdminPasswordHash != "" {
		if err := validatePasswordHashFormat(cfg.AdminPasswordHash); err != nil {
			return cfg, err
		}
	}
	if cfg.AdminTOTPSecret != "" {
		if err := validateTOTPSecret(cfg.AdminTOTPSecret); err != nil {
			return cfg, fmt.Errorf("HELIUM_LICENSE_ADMIN_TOTP_SECRET: %w", err)
		}
	}
	if cfg.AdminPasswordHash == "" && cfg.AdminToken == "" && !cfg.Dev {
		return cfg, errors.New("refusing to start: set HELIUM_LICENSE_ADMIN_PASSWORD_HASH or HELIUM_LICENSE_ADMIN_TOKEN (or HELIUM_LICENSE_DEV=1 for local development only)")
	}
	return cfg, nil
}

func envOr(key, def string) string {
	if v := strings.TrimSpace(os.Getenv(key)); v != "" {
		return v
	}
	return def
}

type server struct {
	cfg           config
	store         *store
	priv          ed25519.PrivateKey
	pub           ed25519.PublicKey
	pubB64        string
	sessionSecret []byte
	limiter       *rateLimiter
	loginLimiter  *rateLimiter
}

func newServer(cfg config) (*server, error) {
	if cfg.Now == nil {
		cfg.Now = time.Now
	}
	if cfg.RateLimit <= 0 {
		cfg.RateLimit = 600
	}
	if cfg.RateWindow <= 0 {
		cfg.RateWindow = time.Minute
	}
	if cfg.LoginRateLimit <= 0 {
		cfg.LoginRateLimit = 10
	}
	if cfg.LoginWindow <= 0 {
		cfg.LoginWindow = 5 * time.Minute
	}
	if cfg.DataDir == "" {
		cfg.DataDir = "./data"
	}
	if cfg.AdminPasswordHash != "" {
		if err := validatePasswordHashFormat(cfg.AdminPasswordHash); err != nil {
			return nil, err
		}
	}
	if cfg.AdminTOTPSecret != "" {
		if err := validateTOTPSecret(cfg.AdminTOTPSecret); err != nil {
			return nil, fmt.Errorf("HELIUM_LICENSE_ADMIN_TOTP_SECRET: %w", err)
		}
	}
	if cfg.AdminPasswordHash == "" && cfg.AdminToken == "" && !cfg.Dev {
		return nil, errors.New("refusing to start: set HELIUM_LICENSE_ADMIN_PASSWORD_HASH or HELIUM_LICENSE_ADMIN_TOKEN (or HELIUM_LICENSE_DEV=1 for local development only)")
	}
	if cfg.Dev && cfg.AdminPasswordHash == "" && cfg.AdminToken == "" {
		log.Printf("==================================================================")
		log.Printf("WARNING: HELIUM_LICENSE_DEV=1 and no admin password/token set.")
		log.Printf("WARNING: admin password is 'admin'. NEVER use this in production.")
		log.Printf("==================================================================")
	}
	st, err := openStore(cfg.DataDir)
	if err != nil {
		return nil, err
	}
	if cfg.Reset2FA {
		now := cfg.Now().Unix()
		if err := st.mutate(func(d *storeData) error {
			d.Admin2FA = nil
			auditLocked(d, now, "admin", "admin.2fa_reset_env", "")
			return nil
		}); err != nil {
			return nil, err
		}
		log.Printf("WARNING: HELIUM_LICENSE_RESET_2FA=1 cleared stored 2FA enrollment. Remove the variable now.")
	}
	priv, err := loadOrCreateSigningKey(cfg.DataDir)
	if err != nil {
		return nil, err
	}
	secret, err := loadOrCreateSessionSecret(cfg.DataDir, cfg.SessionSecret)
	if err != nil {
		return nil, err
	}
	pub := priv.Public().(ed25519.PublicKey)
	return &server{
		cfg:           cfg,
		store:         st,
		priv:          priv,
		pub:           pub,
		pubB64:        base64.StdEncoding.EncodeToString(pub),
		sessionSecret: secret,
		limiter:       newRateLimiter(cfg.RateLimit, cfg.RateWindow, cfg.Now),
		loginLimiter:  newRateLimiter(cfg.LoginRateLimit, cfg.LoginWindow, cfg.Now),
	}, nil
}

func (s *server) now() int64 { return s.cfg.Now().Unix() }

// --- rate limiting (fixed window per IP) ---

type rateLimiter struct {
	mu     sync.Mutex
	limit  int
	window time.Duration
	now    func() time.Time
	hits   map[string]*windowCount
}

type windowCount struct {
	start time.Time
	count int
}

func newRateLimiter(limit int, window time.Duration, now func() time.Time) *rateLimiter {
	return &rateLimiter{limit: limit, window: window, now: now, hits: map[string]*windowCount{}}
}

func (rl *rateLimiter) allow(key string) bool {
	rl.mu.Lock()
	defer rl.mu.Unlock()
	now := rl.now()
	// Opportunistic cleanup so the map cannot grow without bound.
	if len(rl.hits) > 10000 {
		for k, v := range rl.hits {
			if now.Sub(v.start) >= rl.window {
				delete(rl.hits, k)
			}
		}
	}
	wc, ok := rl.hits[key]
	if !ok || now.Sub(wc.start) >= rl.window {
		rl.hits[key] = &windowCount{start: now, count: 1}
		return true
	}
	if wc.count >= rl.limit {
		return false
	}
	wc.count++
	return true
}

func (s *server) clientIP(r *http.Request) string {
	if s.cfg.TrustProxy {
		if xff := r.Header.Get("X-Forwarded-For"); xff != "" {
			parts := strings.Split(xff, ",")
			if ip := strings.TrimSpace(parts[0]); ip != "" {
				return ip
			}
		}
	}
	host, _, err := net.SplitHostPort(r.RemoteAddr)
	if err != nil {
		return r.RemoteAddr
	}
	return host
}

// --- HTTP plumbing ---

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.Header().Set("Cache-Control", "no-store")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}

func writeError(w http.ResponseWriter, status int, code string) {
	writeJSON(w, status, map[string]any{"ok": false, "error": code})
}

// decodeJSON reads a capped JSON body. Returns false (and writes the error)
// on failure.
func decodeJSON(w http.ResponseWriter, r *http.Request, dst any) bool {
	r.Body = http.MaxBytesReader(w, r.Body, maxBodyBytes)
	dec := json.NewDecoder(r.Body)
	if err := dec.Decode(dst); err != nil {
		var maxErr *http.MaxBytesError
		if errors.As(err, &maxErr) {
			writeError(w, http.StatusRequestEntityTooLarge, "request_too_large")
			return false
		}
		writeError(w, http.StatusBadRequest, "invalid_json")
		return false
	}
	// Reject trailing data after the first JSON value.
	if dec.More() {
		writeError(w, http.StatusBadRequest, "invalid_json")
		return false
	}
	return true
}

func (s *server) handler() http.Handler {
	return http.HandlerFunc(s.route)
}

func (s *server) route(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Header().Set("X-Frame-Options", "DENY")
	w.Header().Set("Referrer-Policy", "no-referrer")

	path := r.URL.Path
	isAdminPage := path == "/admin" || path == "/admin/"
	isPageShell := isAdminPage || path == "/affiliate" || path == "/affiliate/"
	// Rate limit everything except the static page shells.
	if !isPageShell {
		if !s.limiter.allow(s.clientIP(r)) {
			writeError(w, http.StatusTooManyRequests, "rate_limited")
			return
		}
	}

	switch {
	case path == "/" && r.Method == http.MethodGet:
		http.Redirect(w, r, "/admin", http.StatusFound)
	case path == "/api/v1/health" && r.Method == http.MethodGet:
		s.handleHealth(w, r)
	case path == "/api/v1/trial/activate" && r.Method == http.MethodPost:
		s.handleActivate(w, r, "trial")
	case path == "/api/v1/license/activate" && r.Method == http.MethodPost:
		s.handleActivate(w, r, "activate")
	case path == "/api/v1/license/renew" && r.Method == http.MethodPost:
		s.handleActivate(w, r, "renew")
	case path == "/api/v1/business/heartbeat" && r.Method == http.MethodPost:
		s.handleHeartbeat(w, r)
	case path == "/api/v1/notifications" && r.Method == http.MethodGet:
		s.handleNotifications(w, r)
	case path == "/api/v1/notifications/ack" && r.Method == http.MethodPost:
		s.handleNotificationAck(w, r)
	case isAdminPage && r.Method == http.MethodGet:
		s.handleAdminPage(w, r)
	case path == "/admin/login" && r.Method == http.MethodPost:
		s.handleAdminLogin(w, r)
	case path == "/admin/login/2fa" && r.Method == http.MethodPost:
		s.handleAdminLogin2FA(w, r)
	case path == "/admin/logout" && r.Method == http.MethodPost:
		s.handleAdminLogout(w, r)
	case path == "/admin/me" && r.Method == http.MethodGet:
		s.handleAdminMe(w, r)
	case strings.HasPrefix(path, "/admin/api/"):
		s.handleAdminAPI(w, r)
	case (path == "/affiliate" || path == "/affiliate/") && r.Method == http.MethodGet:
		s.handleAffiliatePage(w, r)
	case path == "/affiliate/login" && r.Method == http.MethodPost:
		s.handleAffiliateLogin(w, r)
	case path == "/affiliate/logout" && r.Method == http.MethodPost:
		s.handleAffiliateLogout(w, r)
	case path == "/affiliate/me" && r.Method == http.MethodGet:
		s.handleAffiliateMe(w, r)
	case strings.HasPrefix(path, "/affiliate/api/"):
		s.handleAffiliateAPI(w, r)
	default:
		// Known path with wrong method vs unknown path: both generic JSON.
		if isKnownPath(path) {
			writeError(w, http.StatusMethodNotAllowed, "method_not_allowed")
		} else {
			writeError(w, http.StatusNotFound, "not_found")
		}
	}
}

func isKnownPath(path string) bool {
	switch path {
	case "/", "/api/v1/health", "/api/v1/trial/activate", "/api/v1/license/activate",
		"/api/v1/license/renew", "/api/v1/business/heartbeat", "/api/v1/notifications",
		"/api/v1/notifications/ack", "/admin", "/admin/", "/admin/login",
		"/admin/login/2fa",
		"/admin/logout", "/admin/me", "/affiliate", "/affiliate/",
		"/affiliate/login", "/affiliate/logout", "/affiliate/me":
		return true
	}
	return strings.HasPrefix(path, "/admin/api/") ||
		strings.HasPrefix(path, "/affiliate/api/")
}

func main() {
	log.SetFlags(log.LstdFlags | log.LUTC)
	if len(os.Args) > 1 {
		switch os.Args[1] {
		case "hash-password":
			if err := runHashPassword(); err != nil {
				log.Fatalf("hash-password: %v", err)
			}
			return
		case "reset-2fa":
			if err := runReset2FA(); err != nil {
				log.Fatalf("reset-2fa: %v", err)
			}
			return
		case "version":
			fmt.Println("helium-license", version)
			return
		default:
			fmt.Fprintf(os.Stderr, "usage: %s [hash-password|reset-2fa|version]\n", os.Args[0])
			os.Exit(2)
		}
	}

	cfg, err := configFromEnv()
	if err != nil {
		log.Fatalf("%v", err)
	}
	srv, err := newServer(cfg)
	if err != nil {
		log.Fatalf("%v", err)
	}
	httpServer := &http.Server{
		Addr:              cfg.Addr,
		Handler:           srv.handler(),
		ReadHeaderTimeout: 5 * time.Second,
		ReadTimeout:       10 * time.Second,
		WriteTimeout:      15 * time.Second,
		IdleTimeout:       60 * time.Second,
		MaxHeaderBytes:    16 << 10,
	}

	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	go func() {
		<-ctx.Done()
		shutdownCtx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
		defer cancel()
		_ = httpServer.Shutdown(shutdownCtx)
	}()

	log.Printf("helium-license %s listening on %s (data dir %s)", version, cfg.Addr, cfg.DataDir)
	log.Printf("public_key (base64 raw Ed25519): %s", srv.pubB64)
	if err := httpServer.ListenAndServe(); err != nil && !errors.Is(err, http.ErrServerClosed) {
		log.Fatalf("serve: %v", err)
	}
}

// runHashPassword reads a password from stdin (one line) and prints a
// pbkdf2-sha256 hash for HELIUM_LICENSE_ADMIN_PASSWORD_HASH. Reading from
// stdin keeps the password out of shell history / process listings.
func runHashPassword() error {
	fmt.Fprint(os.Stderr, "Enter admin password (input is read from stdin): ")
	reader := bufio.NewReader(os.Stdin)
	line, err := reader.ReadString('\n')
	if err != nil && line == "" {
		return err
	}
	password := strings.TrimRight(line, "\r\n")
	if password == "" {
		return errors.New("empty password")
	}
	hash, err := makePasswordHash(password, 210_000)
	if err != nil {
		return err
	}
	fmt.Println(hash)
	return nil
}

// runReset2FA clears the stored 2FA enrollment (lockout recovery). It only
// touches the data directory from HELIUM_LICENSE_DATA_DIR, audits the reset,
// and must be run while the server is stopped (single-process store).
func runReset2FA() error {
	dir := envOr("HELIUM_LICENSE_DATA_DIR", "./data")
	st, err := openStore(dir)
	if err != nil {
		return err
	}
	now := time.Now().Unix()
	if err := st.mutate(func(d *storeData) error {
		d.Admin2FA = nil
		auditLocked(d, now, "admin", "admin.2fa_reset_cli", "")
		return nil
	}); err != nil {
		return err
	}
	fmt.Println("2FA enrollment cleared. If HELIUM_LICENSE_ADMIN_TOTP_SECRET is set, remove it too.")
	return nil
}
