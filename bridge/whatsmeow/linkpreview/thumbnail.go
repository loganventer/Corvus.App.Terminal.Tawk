package linkpreview

import (
	"bytes"
	"context"
	"image"
	"image/draw"
	_ "image/gif"
	"image/jpeg"
	_ "image/png"
	"net/http"
	"net/url"

	_ "golang.org/x/image/webp"

	"tawk/bridge/whatsmeow/imagescale"
)

// firstThumb is the thumbnail of the first picture in the list that loads,
// decodes and is big enough to show.
func firstThumb(ctx context.Context, client *http.Client, page *url.URL, images []string) []byte {
	tried := map[string]bool{}
	for _, img := range images {
		ref, err := page.Parse(img)
		if err != nil || ref.Scheme != "https" || tried[ref.String()] {
			continue
		}
		tried[ref.String()] = true
		if data, _, err := fetchLimited(ctx, client, ref.String(), imageLimit); err == nil {
			if thumb := thumbnail(data); len(thumb) > 0 {
				return thumb
			}
		}
		if ctx.Err() != nil {
			return nil
		}
	}
	return nil
}

// thumbnail is the middle square of a JPEG, PNG or WebP picture, as a
// small JPEG; nothing when the picture is too small to show.
func thumbnail(data []byte) []byte {
	src, _, err := image.Decode(bytes.NewReader(data))
	if err != nil {
		return nil
	}
	b := src.Bounds()
	side := min(b.Dx(), b.Dy())
	if side < minSide {
		return nil
	}
	square := image.NewRGBA(image.Rect(0, 0, side, side))
	draw.Draw(square, square.Bounds(), src, image.Pt(b.Min.X+(b.Dx()-side)/2, b.Min.Y+(b.Dy()-side)/2), draw.Src)
	var buf bytes.Buffer
	if err := jpeg.Encode(&buf, imagescale.Box(square, thumbSide), &jpeg.Options{Quality: 70}); err != nil || buf.Len() > 60*1024 {
		return nil
	}
	return buf.Bytes()
}
