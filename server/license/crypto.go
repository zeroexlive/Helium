package main

import (
	"crypto/ed25519"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base64"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

// --- entitlement tokens ---
//
// Wire format (contract with the C client):
//   base64url(payloadJSON) "." base64url(ed25519_signature)
// The signature is over the raw payload JSON bytes. base64url is unpadded
// (RawURLEncoding).

type entitlementPayload struct {
	V                   int      `json:"v"`
	LicenseID           string   `json:"license_id"`
	Plan                string   `json:"plan"`
	Kind                string   `json:"kind"`
	DeviceID            string   `json:"device_id"`
	BusinessFingerprint string   `json:"business_fingerprint"`
	IssuedAt            int64    `json:"issued_at"`
	ExpiresAt           int64    `json:"expires_at"`
	Features            []string `json:"features"`
}

func signEntitlement(priv ed25519.PrivateKey, p entitlementPayload) (string, error) {
	if p.Features == nil {
		p.Features = []string{"write"}
	}
	raw, err := json.Marshal(p)
	if err != nil {
		return "", err
	}
	sig := ed25519.Sign(priv, raw)
	return base64.RawURLEncoding.EncodeToString(raw) + "." +
		base64.RawURLEncoding.EncodeToString(sig), nil
}

// verifyEntitlement is used by tests (and documents the client-side check).
func verifyEntitlement(pub ed25519.PublicKey, token string) (entitlementPayload, bool) {
	var p entitlementPayload
	parts := strings.Split(token, ".")
	if len(parts) != 2 {
		return p, false
	}
	raw, err := base64.RawURLEncoding.DecodeString(parts[0])
	if err != nil {
		return p, false
	}
	sig, err := base64.RawURLEncoding.DecodeString(parts[1])
	if err != nil {
		return p, false
	}
	if !ed25519.Verify(pub, raw, sig) {
		return p, false
	}
	if err := json.Unmarshal(raw, &p); err != nil {
		return p, false
	}
	return p, true
}

// --- signing key persistence ---

// loadOrCreateSigningKey loads the Ed25519 private key from
// <dataDir>/signing_key (base64 of the 64-byte private key, mode 0600),
// generating and persisting one on first run.
func loadOrCreateSigningKey(dir string) (ed25519.PrivateKey, error) {
	path := filepath.Join(dir, "signing_key")
	raw, err := os.ReadFile(path)
	if err == nil {
		decoded, derr := base64.StdEncoding.DecodeString(strings.TrimSpace(string(raw)))
		if derr != nil {
			return nil, fmt.Errorf("signing_key is not valid base64: %w", derr)
		}
		if len(decoded) == ed25519.SeedSize {
			return ed25519.NewKeyFromSeed(decoded), nil
		}
		if len(decoded) != ed25519.PrivateKeySize {
			return nil, fmt.Errorf("signing_key has wrong length %d", len(decoded))
		}
		_ = os.Chmod(path, 0o600)
		return ed25519.PrivateKey(decoded), nil
	}
	if !os.IsNotExist(err) {
		return nil, err
	}
	_, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		return nil, err
	}
	encoded := base64.StdEncoding.EncodeToString(priv) + "\n"
	if err := writeFileAtomic(dir, path, []byte(encoded), 0o600); err != nil {
		return nil, err
	}
	return priv, nil
}

// loadOrCreateSessionSecret returns the env-provided secret, or a persisted
// generated one (<dataDir>/session_secret, 0600) so sessions survive restarts.
func loadOrCreateSessionSecret(dir, envSecret string) ([]byte, error) {
	if envSecret != "" {
		sum := sha256.Sum256([]byte(envSecret))
		return sum[:], nil
	}
	path := filepath.Join(dir, "session_secret")
	raw, err := os.ReadFile(path)
	if err == nil {
		decoded, derr := base64.StdEncoding.DecodeString(strings.TrimSpace(string(raw)))
		if derr == nil && len(decoded) >= 32 {
			_ = os.Chmod(path, 0o600)
			return decoded, nil
		}
		return nil, fmt.Errorf("session_secret file is corrupt")
	}
	if !os.IsNotExist(err) {
		return nil, err
	}
	secret := make([]byte, 32)
	if _, err := rand.Read(secret); err != nil {
		return nil, err
	}
	encoded := base64.StdEncoding.EncodeToString(secret) + "\n"
	if err := writeFileAtomic(dir, path, []byte(encoded), 0o600); err != nil {
		return nil, err
	}
	return secret, nil
}

// --- license codes ---

const codeAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789" // 32 unambiguous chars

// generateLicenseCode returns HELIUM-XXXX-XXXX-XXXX-XXXX with 16 chars from
// a 32-symbol alphabet = 80 bits of entropy.
func generateLicenseCode() (string, error) {
	buf := make([]byte, 16)
	if _, err := rand.Read(buf); err != nil {
		return "", err
	}
	chars := make([]byte, 16)
	for i, b := range buf {
		chars[i] = codeAlphabet[int(b)%len(codeAlphabet)]
	}
	return fmt.Sprintf("HELIUM-%s-%s-%s-%s",
		chars[0:4], chars[4:8], chars[8:12], chars[12:16]), nil
}

// normalizeCode makes code entry forgiving: case-insensitive, hyphens and
// spaces optional.
func normalizeCode(code string) string {
	var b strings.Builder
	for _, r := range strings.TrimSpace(code) {
		if r == '-' || r == ' ' || r == '\t' {
			continue
		}
		b.WriteRune(r)
	}
	return strings.ToUpper(b.String())
}

func hashCode(code string) string {
	sum := sha256.Sum256([]byte(normalizeCode(code)))
	return hex.EncodeToString(sum[:])
}

func isTrialCode(code string) bool {
	return strings.EqualFold(strings.TrimSpace(code), "Helium")
}

func businessIDFor(fingerprint, deviceID string) string {
	seed := fingerprint
	if seed == "" {
		seed = deviceID
	}
	sum := sha256.Sum256([]byte("helium-business:" + seed))
	return "biz_" + hex.EncodeToString(sum[:8])
}

func randomToken(n int) (string, error) {
	buf := make([]byte, n)
	if _, err := rand.Read(buf); err != nil {
		return "", err
	}
	return base64.RawURLEncoding.EncodeToString(buf), nil
}

// --- admin password verification ---

// Supported HELIUM_LICENSE_ADMIN_PASSWORD_HASH formats:
//
//	sha256:<hex of sha256(password)>
//	pbkdf2-sha256$<iterations>$<salt base64>$<hash base64>
func verifyPasswordHash(stored, password string) bool {
	stored = strings.TrimSpace(stored)
	if strings.HasPrefix(stored, "sha256:") {
		wantHex := strings.ToLower(strings.TrimSpace(strings.TrimPrefix(stored, "sha256:")))
		want, err := hex.DecodeString(wantHex)
		if err != nil || len(want) != sha256.Size {
			return false
		}
		got := sha256.Sum256([]byte(password))
		return subtle.ConstantTimeCompare(got[:], want) == 1
	}
	if strings.HasPrefix(stored, "pbkdf2-sha256$") {
		parts := strings.Split(stored, "$")
		if len(parts) != 4 {
			return false
		}
		iter, err := strconv.Atoi(parts[1])
		if err != nil || iter < 1 || iter > 2_000_000 {
			return false
		}
		salt, err := decodeBase64Loose(parts[2])
		if err != nil || len(salt) == 0 {
			return false
		}
		want, err := decodeBase64Loose(parts[3])
		if err != nil || len(want) == 0 || len(want) > 64 {
			return false
		}
		got := pbkdf2SHA256([]byte(password), salt, iter, len(want))
		return subtle.ConstantTimeCompare(got, want) == 1
	}
	return false
}

func validatePasswordHashFormat(stored string) error {
	stored = strings.TrimSpace(stored)
	if strings.HasPrefix(stored, "sha256:") {
		b, err := hex.DecodeString(strings.TrimSpace(strings.TrimPrefix(stored, "sha256:")))
		if err != nil || len(b) != sha256.Size {
			return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: sha256: must be followed by 64 hex chars")
		}
		return nil
	}
	if strings.HasPrefix(stored, "pbkdf2-sha256$") {
		parts := strings.Split(stored, "$")
		if len(parts) != 4 {
			return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: expected pbkdf2-sha256$iter$saltb64$hashb64")
		}
		iter, err := strconv.Atoi(parts[1])
		if err != nil || iter < 1 || iter > 2_000_000 {
			return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: invalid iteration count")
		}
		if _, err := decodeBase64Loose(parts[2]); err != nil {
			return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: invalid salt base64")
		}
		if _, err := decodeBase64Loose(parts[3]); err != nil {
			return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: invalid hash base64")
		}
		return nil
	}
	return fmt.Errorf("HELIUM_LICENSE_ADMIN_PASSWORD_HASH: unsupported format (want sha256:<hex> or pbkdf2-sha256$iter$saltb64$hashb64)")
}

// makePasswordHash creates a pbkdf2-sha256 hash string (used by the
// hash-password subcommand and tests).
func makePasswordHash(password string, iterations int) (string, error) {
	salt := make([]byte, 16)
	if _, err := rand.Read(salt); err != nil {
		return "", err
	}
	dk := pbkdf2SHA256([]byte(password), salt, iterations, 32)
	return fmt.Sprintf("pbkdf2-sha256$%d$%s$%s", iterations,
		base64.StdEncoding.EncodeToString(salt),
		base64.StdEncoding.EncodeToString(dk)), nil
}

func decodeBase64Loose(s string) ([]byte, error) {
	s = strings.TrimSpace(s)
	for _, enc := range []*base64.Encoding{
		base64.StdEncoding, base64.RawStdEncoding,
		base64.URLEncoding, base64.RawURLEncoding,
	} {
		if b, err := enc.DecodeString(s); err == nil {
			return b, nil
		}
	}
	return nil, fmt.Errorf("invalid base64")
}

// pbkdf2SHA256 is a minimal PBKDF2-HMAC-SHA256 (RFC 8018), stdlib only.
func pbkdf2SHA256(password, salt []byte, iter, keyLen int) []byte {
	hLen := sha256.Size
	numBlocks := (keyLen + hLen - 1) / hLen
	var dk []byte
	for block := 1; block <= numBlocks; block++ {
		mac := hmac.New(sha256.New, password)
		mac.Write(salt)
		var blockNum [4]byte
		binary.BigEndian.PutUint32(blockNum[:], uint32(block))
		mac.Write(blockNum[:])
		u := mac.Sum(nil)
		t := append([]byte{}, u...)
		for i := 1; i < iter; i++ {
			mac = hmac.New(sha256.New, password)
			mac.Write(u)
			u = mac.Sum(nil)
			for j := range t {
				t[j] ^= u[j]
			}
		}
		dk = append(dk, t...)
	}
	return dk[:keyLen]
}

// constantTimeStringEqual compares via hashes so length does not leak.
func constantTimeStringEqual(a, b string) bool {
	ha := sha256.Sum256([]byte(a))
	hb := sha256.Sum256([]byte(b))
	return subtle.ConstantTimeCompare(ha[:], hb[:]) == 1
}
