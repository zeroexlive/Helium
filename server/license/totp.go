package main

// TOTP two-factor authentication (RFC 6238 / RFC 4226), standard library
// only: HMAC-SHA1, 30-second step, 6 digits, +/-1 step window, replay
// protection via the last accepted step persisted in the store.

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha1"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base32"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"net/url"
	"strings"
)

const (
	totpPeriod = 30
	totpDigits = 6
	// 20 random bytes = 160-bit secret, 32 base32 chars.
	totpSecretBytes = 20
)

var base32NoPad = base32.StdEncoding.WithPadding(base32.NoPadding)

// generateTOTPSecret returns a fresh base32 secret (no padding).
func generateTOTPSecret() (string, error) {
	buf := make([]byte, totpSecretBytes)
	if _, err := rand.Read(buf); err != nil {
		return "", err
	}
	return base32NoPad.EncodeToString(buf), nil
}

// decodeTOTPSecret parses a base32 secret tolerantly (case, spaces, hyphens,
// optional padding) but requires a sane decoded length.
func decodeTOTPSecret(secret string) ([]byte, error) {
	s := strings.ToUpper(strings.TrimSpace(secret))
	s = strings.NewReplacer(" ", "", "-", "", "\t", "").Replace(s)
	s = strings.TrimRight(s, "=")
	if s == "" {
		return nil, fmt.Errorf("empty totp secret")
	}
	raw, err := base32NoPad.DecodeString(s)
	if err != nil {
		return nil, fmt.Errorf("invalid totp secret: %w", err)
	}
	if len(raw) < 10 || len(raw) > 64 {
		return nil, fmt.Errorf("totp secret has invalid length %d", len(raw))
	}
	return raw, nil
}

func validateTOTPSecret(secret string) error {
	_, err := decodeTOTPSecret(secret)
	return err
}

// hotpCode computes the RFC 4226 HOTP value for a counter.
func hotpCode(secret []byte, counter uint64, digits int) string {
	var msg [8]byte
	binary.BigEndian.PutUint64(msg[:], counter)
	mac := hmac.New(sha1.New, secret)
	mac.Write(msg[:])
	sum := mac.Sum(nil)
	offset := sum[len(sum)-1] & 0x0f
	value := (uint32(sum[offset])&0x7f)<<24 |
		uint32(sum[offset+1])<<16 |
		uint32(sum[offset+2])<<8 |
		uint32(sum[offset+3])
	mod := uint32(1)
	for i := 0; i < digits; i++ {
		mod *= 10
	}
	return fmt.Sprintf("%0*d", digits, value%mod)
}

// totpCodeAt computes the TOTP code for a Unix timestamp.
func totpCodeAt(secret []byte, unix int64) string {
	return hotpCode(secret, uint64(unix/totpPeriod), totpDigits)
}

// normalizeDigits maps Persian/Arabic digits to ASCII and strips separators,
// so codes typed with a Persian keyboard still verify.
func normalizeDigits(s string) string {
	var b strings.Builder
	for _, r := range strings.TrimSpace(s) {
		switch {
		case r >= '0' && r <= '9':
			b.WriteRune(r)
		case r >= '۰' && r <= '۹': // Persian digits
			b.WriteRune('0' + (r - '۰'))
		case r >= '٠' && r <= '٩': // Arabic-Indic digits
			b.WriteRune('0' + (r - '٠'))
		case r == ' ' || r == '-' || r == '\t':
			// separator, skip
		default:
			b.WriteRune(r)
		}
	}
	return b.String()
}

// verifyTOTP checks code against the -1/0/+1 steps around now. It returns
// the matched step so the caller can enforce replay protection (a step may
// be accepted only once). Comparisons are constant-time.
func verifyTOTP(secretB32, code string, now int64) (step int64, ok bool) {
	secret, err := decodeTOTPSecret(secretB32)
	if err != nil {
		return 0, false
	}
	code = normalizeDigits(code)
	if len(code) != totpDigits {
		return 0, false
	}
	for _, r := range code {
		if r < '0' || r > '9' {
			return 0, false
		}
	}
	current := now / totpPeriod
	matched := int64(-1)
	for delta := int64(-1); delta <= 1; delta++ {
		candidate := hotpCode(secret, uint64(current+delta), totpDigits)
		if subtle.ConstantTimeCompare([]byte(candidate), []byte(code)) == 1 {
			matched = current + delta
		}
	}
	if matched < 0 {
		return 0, false
	}
	return matched, true
}

// otpauthURI builds the provisioning URI authenticator apps scan. Kept short
// so the QR code stays small.
func otpauthURI(secretB32 string) string {
	q := url.Values{}
	q.Set("secret", secretB32)
	q.Set("issuer", "Helium")
	q.Set("digits", "6")
	q.Set("period", "30")
	return "otpauth://totp/Helium?" + q.Encode()
}

// --- recovery codes ---
//
// Shown once at enrollment/regeneration; only SHA-256 hashes are stored.
// Each code works exactly once as a login second factor.

const recoveryCodeCount = 8

func generateRecoveryCodes() (plain []string, hashes []string, err error) {
	for i := 0; i < recoveryCodeCount; i++ {
		buf := make([]byte, 12)
		if _, err := rand.Read(buf); err != nil {
			return nil, nil, err
		}
		chars := make([]byte, 12)
		for j, b := range buf {
			chars[j] = codeAlphabet[int(b)%len(codeAlphabet)]
		}
		code := fmt.Sprintf("%s-%s-%s", chars[0:4], chars[4:8], chars[8:12])
		plain = append(plain, code)
		hashes = append(hashes, hashRecoveryCode(code))
	}
	return plain, hashes, nil
}

func hashRecoveryCode(code string) string {
	norm := strings.ToUpper(normalizeDigits(strings.ReplaceAll(code, "-", "")))
	sum := sha256.Sum256([]byte("helium-recovery:" + norm))
	return hex.EncodeToString(sum[:])
}

// consumeRecoveryCodeLocked checks code against stored hashes in constant
// time per entry and removes the matched hash. Caller holds the store lock
// (inside mutate) so consumption is atomic with persistence.
func consumeRecoveryCodeLocked(d *storeData, code string) bool {
	if d.Admin2FA == nil || len(d.Admin2FA.RecoveryHashes) == 0 {
		return false
	}
	want := hashRecoveryCode(code)
	matched := -1
	for i, h := range d.Admin2FA.RecoveryHashes {
		if subtle.ConstantTimeCompare([]byte(h), []byte(want)) == 1 {
			matched = i
		}
	}
	if matched < 0 {
		return false
	}
	d.Admin2FA.RecoveryHashes = append(
		d.Admin2FA.RecoveryHashes[:matched],
		d.Admin2FA.RecoveryHashes[matched+1:]...)
	return true
}
