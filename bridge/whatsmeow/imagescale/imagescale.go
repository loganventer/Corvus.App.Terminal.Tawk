// Package imagescale resizes square pictures.
package imagescale

import "image"

// Box resizes a square RGBA image to side x side, averaging every
// source pixel that falls into each target pixel (plain sampling when
// enlarging), which keeps downscaled photos free of jagged edges.
func Box(src *image.RGBA, side int) *image.RGBA {
	n := src.Bounds().Dx()
	dst := image.NewRGBA(image.Rect(0, 0, side, side))
	for y := 0; y < side; y++ {
		y0, y1 := y*n/side, max((y+1)*n/side, y*n/side+1)
		for x := 0; x < side; x++ {
			x0, x1 := x*n/side, max((x+1)*n/side, x*n/side+1)
			var r, g, bl, a, count uint32
			for sy := y0; sy < y1; sy++ {
				row := src.Pix[sy*src.Stride:]
				for sx := x0; sx < x1; sx++ {
					p := row[sx*4 : sx*4+4]
					r += uint32(p[0])
					g += uint32(p[1])
					bl += uint32(p[2])
					a += uint32(p[3])
					count++
				}
			}
			d := dst.Pix[y*dst.Stride+x*4 : y*dst.Stride+x*4+4]
			d[0], d[1], d[2], d[3] = uint8(r/count), uint8(g/count), uint8(bl/count), uint8(a/count)
		}
	}
	return dst
}
