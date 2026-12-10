package linkpreview

import (
	"bytes"
	"hash/fnv"
	"image"
	"image/color"
	"image/draw"
	"image/jpeg"
	"net/url"
	"strings"
	"unicode"

	"golang.org/x/image/font"
	"golang.org/x/image/font/gofont/gobold"
	"golang.org/x/image/font/opentype"
	"golang.org/x/image/math/fixed"
)

// tilePalette holds the backgrounds a site tile is drawn on; the site's name
// picks one, so the same site always gets the same colour.
var tilePalette = []color.RGBA{
	{0x1F, 0x6F, 0xB2, 0xFF}, {0x2E, 0x8B, 0x57, 0xFF}, {0x8E, 0x44, 0xAD, 0xFF}, {0xC0, 0x39, 0x2B, 0xFF},
	{0xD3, 0x54, 0x00, 0xFF}, {0x16, 0xA0, 0x85, 0xFF}, {0x34, 0x49, 0x5E, 0xFF}, {0xB0, 0x3A, 0x7A, 0xFF},
}

var tileFont *opentype.Font

func init() {
	tileFont, _ = opentype.Parse(gobold.TTF)
}

// tile draws the thumbnail a link gets when its page offers no picture:
// the site's first letter in white on a colour of its own, as a small JPEG.
func tile(u *url.URL) []byte {
	name := siteName(u)
	tile := image.NewRGBA(image.Rect(0, 0, thumbSide, thumbSide))
	draw.Draw(tile, tile.Bounds(), &image.Uniform{tileColour(name)}, image.Point{}, draw.Src)
	drawInitial(tile, tileInitial(name))
	var buf bytes.Buffer
	if err := jpeg.Encode(&buf, tile, &jpeg.Options{Quality: 80}); err != nil {
		return nil
	}
	return buf.Bytes()
}

// tileColour picks the site's colour from the palette by a hash of its name.
func tileColour(name string) color.RGBA {
	h := fnv.New32a()
	_, _ = h.Write([]byte(name))
	return tilePalette[h.Sum32()%uint32(len(tilePalette))]
}

// tileInitial is the first letter or digit of the site's name, upper case.
func tileInitial(name string) string {
	for _, r := range name {
		if unicode.IsLetter(r) || unicode.IsDigit(r) {
			return strings.ToUpper(string(r))
		}
	}
	return "#"
}

// drawInitial writes the letter in white, centred on the tile.
func drawInitial(tile *image.RGBA, letter string) {
	if tileFont == nil {
		return
	}
	face, err := opentype.NewFace(tileFont, &opentype.FaceOptions{Size: float64(thumbSide) * 0.55, DPI: 72, Hinting: font.HintingFull})
	if err != nil {
		return
	}
	defer face.Close()
	d := &font.Drawer{Dst: tile, Src: image.White, Face: face}
	bounds, advance := d.BoundString(letter)
	side := fixed.I(thumbSide)
	height := bounds.Max.Y - bounds.Min.Y
	d.Dot = fixed.Point26_6{X: (side - advance) / 2, Y: (side-height)/2 - bounds.Min.Y}
	d.DrawString(letter)
}
