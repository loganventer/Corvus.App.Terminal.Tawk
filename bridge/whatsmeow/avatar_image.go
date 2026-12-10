package main

import (
	"bytes"
	"errors"
	"image"
	"image/draw"
	"image/jpeg"
	_ "image/png"
	"io"

	"tawk/bridge/whatsmeow/imagescale"
)

// avatarSide is the size WhatsApp keeps profile pictures at.
const avatarSide = 640

// avatarJPEG turns a JPEG or PNG into the square JPEG WhatsApp expects for a
// profile picture: the middle square of the image, scaled to 640x640.
func avatarJPEG(r io.Reader) ([]byte, error) {
	src, _, err := image.Decode(r)
	if err != nil {
		return nil, errors.New("the picture is not a JPEG or PNG")
	}
	b := src.Bounds()
	side := min(b.Dx(), b.Dy())
	if side <= 0 {
		return nil, errors.New("the picture is empty")
	}
	crop := image.Rect(0, 0, side, side)
	square := image.NewRGBA(crop)
	offset := image.Pt(b.Min.X+(b.Dx()-side)/2, b.Min.Y+(b.Dy()-side)/2)
	draw.Draw(square, crop, src, offset, draw.Src)
	out := imagescale.Box(square, avatarSide)
	var buf bytes.Buffer
	if err := jpeg.Encode(&buf, out, &jpeg.Options{Quality: 85}); err != nil {
		return nil, err
	}
	return buf.Bytes(), nil
}
