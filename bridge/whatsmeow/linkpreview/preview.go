// Package linkpreview builds the card a link is sent with: the page's title,
// description and a thumbnail. Every https link gets one.
//
// Fetching a page for a link preview happens only for links the user sends:
// chat messages when they turned link previews on, and every link status.
// The limits keep a slow or huge page from holding the send, and the dialer
// refuses addresses on this machine or its local network, so a link cannot
// make tawk probe them.
package linkpreview

import (
	"context"
	"errors"
	"net/url"
	"strings"
	"time"
)

const (
	timeout    = 10 * time.Second
	pageLimit  = 1 << 20
	imageLimit = 2 << 20
	thumbSide  = 192
	minSide    = 48
)

// Preview is what a page says about itself.
type Preview struct {
	URL, Title, Description string
	Thumb                   []byte
}

// Fetch builds a preview for an https link, or returns an error
// when the link is not one. Every preview has a title and a thumbnail: when
// the page cannot be read, says nothing about itself or offers no picture
// that decodes, the site's name and a drawn tile stand in.
func Fetch(ctx context.Context, link string) (*Preview, error) {
	u, err := url.Parse(link)
	if err != nil || u.Scheme != "https" || u.Hostname() == "" {
		return nil, errors.New("only https links get a preview")
	}
	ctx, cancel := context.WithTimeout(ctx, 2*timeout)
	defer cancel()
	client := newClient()
	p := &Preview{URL: link}
	var images []string
	if page, kind, err := fetchLimited(ctx, client, link, pageLimit); err == nil && strings.Contains(strings.ToLower(kind), "html") {
		p.Title, p.Description, images = parsePage(string(page))
	}
	if p.Title == "" {
		p.Title = siteName(u)
	}
	images = append(images, "/apple-touch-icon.png")
	p.Thumb = firstThumb(ctx, client, u, images)
	if len(p.Thumb) == 0 {
		p.Thumb = tile(u)
	}
	return p, nil
}

// siteName is the link's host without a leading www.
func siteName(u *url.URL) string {
	return strings.TrimPrefix(strings.ToLower(u.Hostname()), "www.")
}
