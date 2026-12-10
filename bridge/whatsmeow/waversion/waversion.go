// Package waversion keeps the WhatsApp web version a client reports current.
package waversion

import (
	"context"
	"sync"
	"time"

	"go.mau.fi/whatsmeow"
	"go.mau.fi/whatsmeow/store"
)

// WhatsApp warns that the browser is deprecated, and later refuses it, once
// the web version a client reports falls behind the current one. The version
// built into the library goes stale between library updates, so before
// connecting tawk asks web.whatsapp.com which version is current and
// reports that one.
const (
	timeout = 10 * time.Second
	maxAge  = time.Hour
)

// Refresher keeps the reported web version current, asking at most
// once per maxAge.
type Refresher struct {
	mu      sync.Mutex
	checked time.Time
	latest  func(context.Context) (*store.WAVersionContainer, error)
}

// New makes a Refresher that asks web.whatsapp.com.
func New() *Refresher {
	return &Refresher{latest: func(ctx context.Context) (*store.WAVersionContainer, error) {
		return whatsmeow.GetLatestVersion(ctx, nil)
	}}
}

// Refresh sets the current web version when it is newer than the one in use.
// When WhatsApp cannot be asked, the version in use stays.
func (r *Refresher) Refresh(ctx context.Context) {
	r.mu.Lock()
	defer r.mu.Unlock()
	if !r.checked.IsZero() && time.Since(r.checked) < maxAge {
		return
	}
	ctx, cancel := context.WithTimeout(ctx, timeout)
	defer cancel()
	latest, err := r.latest(ctx)
	if err != nil || latest == nil {
		return
	}
	r.checked = time.Now()
	if newer(*latest, store.GetWAVersion()) {
		store.SetWAVersion(*latest)
	}
}

// newer says whether version a comes after version b.
func newer(a, b store.WAVersionContainer) bool {
	for i := range a {
		if a[i] != b[i] {
			return a[i] > b[i]
		}
	}
	return false
}
