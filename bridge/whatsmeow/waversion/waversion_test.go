package waversion

import (
	"context"
	"errors"
	"testing"

	"go.mau.fi/whatsmeow/store"
)

func asking(answer store.WAVersionContainer, err error, calls *int) func(context.Context) (*store.WAVersionContainer, error) {
	return func(context.Context) (*store.WAVersionContainer, error) {
		*calls++
		if err != nil {
			return nil, err
		}
		return &answer, nil
	}
}

func TestRefreshTakesANewerVersion(t *testing.T) {
	before := store.GetWAVersion()
	defer store.SetWAVersion(before)
	want := store.WAVersionContainer{before[0], before[1], before[2] + 1}
	calls := 0
	(&Refresher{latest: asking(want, nil, &calls)}).Refresh(context.Background())
	if got := store.GetWAVersion(); got != want {
		t.Fatalf("version = %v, want %v", got, want)
	}
}

func TestRefreshNeverGoesBack(t *testing.T) {
	before := store.GetWAVersion()
	defer store.SetWAVersion(before)
	calls := 0
	(&Refresher{latest: asking(store.WAVersionContainer{2, 1, 1}, nil, &calls)}).Refresh(context.Background())
	if got := store.GetWAVersion(); got != before {
		t.Fatalf("version = %v, want it kept at %v", got, before)
	}
}

func TestRefreshKeepsTheVersionWhenWhatsAppCannotBeAsked(t *testing.T) {
	before := store.GetWAVersion()
	calls := 0
	r := &Refresher{latest: asking(store.WAVersionContainer{}, errors.New("offline"), &calls)}
	r.Refresh(context.Background())
	r.Refresh(context.Background())
	if got := store.GetWAVersion(); got != before {
		t.Fatalf("version = %v, want %v", got, before)
	}
	if calls != 2 {
		t.Fatalf("asked %d times, want a failed ask to be retried on the next connect", calls)
	}
}

func TestRefreshAsksAtMostOncePerHour(t *testing.T) {
	before := store.GetWAVersion()
	defer store.SetWAVersion(before)
	calls := 0
	r := &Refresher{latest: asking(before, nil, &calls)}
	r.Refresh(context.Background())
	r.Refresh(context.Background())
	if calls != 1 {
		t.Fatalf("asked %d times, want 1", calls)
	}
}

func TestNewerComparesPartByPart(t *testing.T) {
	if !newer(store.WAVersionContainer{2, 3000, 10}, store.WAVersionContainer{2, 2999, 99}) {
		t.Fatal("2.3000.10 should come after 2.2999.99")
	}
	if newer(store.WAVersionContainer{2, 3000, 1}, store.WAVersionContainer{2, 3000, 1}) {
		t.Fatal("a version is not newer than itself")
	}
}
