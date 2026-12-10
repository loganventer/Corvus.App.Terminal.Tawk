package imagescale

import (
	"image"
	"testing"
)

func TestBoxAveragesEachTargetPixel(t *testing.T) {
	src := image.NewRGBA(image.Rect(0, 0, 2, 2))
	copy(src.Pix, []byte{0, 0, 0, 255, 200, 100, 40, 255, 0, 0, 0, 255, 200, 100, 40, 255})
	got := Box(src, 1).Pix
	if want := []byte{100, 50, 20, 255}; string(got) != string(want) {
		t.Fatalf("Box = %v, want %v", got, want)
	}
}

func TestBoxEnlargesBySampling(t *testing.T) {
	src := image.NewRGBA(image.Rect(0, 0, 1, 1))
	copy(src.Pix, []byte{9, 8, 7, 255})
	dst := Box(src, 3)
	if dst.Bounds().Dx() != 3 || dst.Pix[len(dst.Pix)-4] != 9 {
		t.Fatalf("Box enlarged to %v with last pixel %v", dst.Bounds(), dst.Pix[len(dst.Pix)-4:])
	}
}
