package linkpreview

import (
	"bytes"
	"image"
	"image/color"
	"image/jpeg"
	"image/png"
	"net/url"
	"reflect"
	"testing"
)

func TestPageImagesComeBestFirstThenIcons(t *testing.T) {
	page := `<html><head><title>Fallback</title>
<link rel="icon" href="/favicon.png"><link rel="apple-touch-icon" href="/touch.png">
<meta name="twitter:image" content="https://cdn.example/tw.jpg">
<meta property="og:image" content="https://cdn.example/og.jpg">
<meta property="og:title" content="Song &amp; Title"></head></html>`
	title, _, images := parsePage(page)
	if title != "Song & Title" {
		t.Fatalf("title = %q", title)
	}
	want := []string{"https://cdn.example/og.jpg", "https://cdn.example/tw.jpg", "/touch.png", "/favicon.png"}
	if !reflect.DeepEqual(images, want) {
		t.Fatalf("images = %v, want %v", images, want)
	}
}

func TestPageTitleFallsBackToTitleTag(t *testing.T) {
	title, _, images := parsePage(`<title> Plain   page </title>`)
	if title != "Plain page" || len(images) != 0 {
		t.Fatalf("title = %q, images = %v", title, images)
	}
}

func TestSiteNameDropsWww(t *testing.T) {
	u, _ := url.Parse("https://WWW.Example.com/path")
	if got := siteName(u); got != "example.com" {
		t.Fatalf("siteName = %q", got)
	}
}

func TestSiteTileIsASquareJPEG(t *testing.T) {
	u, _ := url.Parse("https://example.com/")
	img, err := jpeg.Decode(bytes.NewReader(tile(u)))
	if err != nil {
		t.Fatal(err)
	}
	if b := img.Bounds(); b.Dx() != thumbSide || b.Dy() != thumbSide {
		t.Fatalf("tile is %v", b)
	}
}

func TestSiteTileColourMatchesTheSidecar(t *testing.T) {
	cases := map[string]color.RGBA{"example.com": {0x34, 0x49, 0x5E, 0xFF}, "youtube.com": {0x16, 0xA0, 0x85, 0xFF}}
	for name, want := range cases {
		if got := tileColour(name); got != want {
			t.Fatalf("tileColour(%q) = %v, want %v", name, got, want)
		}
	}
}

func TestTileInitialSkipsPunctuation(t *testing.T) {
	if got := tileInitial("-music.example"); got != "M" {
		t.Fatalf("initial = %q", got)
	}
	if got := tileInitial(""); got != "#" {
		t.Fatalf("initial = %q", got)
	}
}

func TestPreviewThumbRefusesTinyIcons(t *testing.T) {
	if thumbnail(pngOf(16)) != nil {
		t.Fatal("a 16px icon became a thumbnail")
	}
	if thumbnail(pngOf(minSide)) == nil {
		t.Fatal("a picture big enough gave no thumbnail")
	}
}

func pngOf(side int) []byte {
	img := image.NewRGBA(image.Rect(0, 0, side, side))
	for i := range img.Pix {
		img.Pix[i] = 0x80
	}
	img.Set(0, 0, color.White)
	var buf bytes.Buffer
	_ = png.Encode(&buf, img)
	return buf.Bytes()
}
