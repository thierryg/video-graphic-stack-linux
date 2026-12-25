// vcamfeed renders frames with the standard image package and writes them to a
// v4l2loopback device: vcamfeed -d /dev/video10 -size 640x480 -fps 30 [-n 0]
package main

import (
	"flag"
	"fmt"
	"image"
	"image/color"
	"image/draw"
	"log"
	"time"

	"example.org/video/v4l2"
)

func clamp(v int) byte { return byte(max(0, min(255, v))) }

// toYUYV converts RGBA to YUYV 4:2:2 (BT.601, limited range, fixed point).
func toYUYV(dst []byte, img *image.RGBA) {
	b := img.Bounds()
	i := 0
	for y := 0; y < b.Dy(); y++ {
		p := img.Pix[y*img.Stride:]
		for x := 0; x < b.Dx(); x += 2 {
			r0, g0, b0 := int(p[x*4]), int(p[x*4+1]), int(p[x*4+2])
			r1, g1, b1 := int(p[x*4+4]), int(p[x*4+5]), int(p[x*4+6])
			r, g, bl := (r0+r1)/2, (g0+g1)/2, (b0+b1)/2 // chroma is shared by two pixels
			dst[i] = clamp((66*r0+129*g0+25*b0+128)>>8 + 16)
			dst[i+1] = clamp((-38*r-74*g+112*bl+128)>>8 + 128)
			dst[i+2] = clamp((66*r1+129*g1+25*b1+128)>>8 + 16)
			dst[i+3] = clamp((112*r-94*g-18*bl+128)>>8 + 128)
			i += 4
		}
	}
}

func main() {
	path := flag.String("d", "/dev/video10", "v4l2loopback device")
	size := flag.String("size", "640x480", "frame size, even width")
	fps := flag.Int("fps", 30, "frames per second")
	count := flag.Int("n", 0, "number of frames, 0 = endless")
	flag.Parse()

	var w, h int
	if _, err := fmt.Sscanf(*size, "%dx%d", &w, &h); err != nil || w < 2 || w%2 != 0 || h < 1 || *fps < 1 {
		log.Fatal("invalid -size or -fps")
	}
	dev, err := v4l2.Open(*path)
	if err != nil {
		log.Fatal(err)
	}
	defer dev.Close()
	got, err := dev.SetFormat(v4l2.BufOutput, v4l2.PixFormat{
		Width: uint32(w), Height: uint32(h), PixelFormat: v4l2.FourCC("YUYV"),
		Field: v4l2.FieldNone, BytesPerLine: uint32(w * 2), SizeImage: uint32(w * h * 2), Colorspace: 8,
	})
	if err != nil {
		log.Fatal(err)
	}
	if int(got.Width) != w || int(got.Height) != h || got.PixelFormat != v4l2.FourCC("YUYV") {
		log.Fatalf("the driver selected %dx%d %s", got.Width, got.Height, v4l2.FourCCString(got.PixelFormat))
	}
	img := image.NewRGBA(image.Rect(0, 0, w, h))
	buf := make([]byte, w*h*2)
	tick := time.NewTicker(time.Second / time.Duration(*fps))
	defer tick.Stop()
	for n := 0; *count == 0 || n < *count; n++ {
		draw.Draw(img, img.Bounds(), image.NewUniform(color.RGBA{20, 40, 90, 255}), image.Point{}, draw.Src)
		x := n * 4 % w
		draw.Draw(img, image.Rect(x, h/3, x+w/8, 2*h/3), image.NewUniform(color.RGBA{250, 180, 40, 255}),
			image.Point{}, draw.Src)
		toYUYV(buf, img)
		if _, err := dev.Write(buf); err != nil {
			log.Fatal(err)
		}
		<-tick.C
	}
}
