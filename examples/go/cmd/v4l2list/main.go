// v4l2list prints the capture devices, their USB identity, formats and sizes.
package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"

	"example.org/video/v4l2"
)

// usbIdentity climbs from the video4linux node to the USB device in sysfs.
func usbIdentity(node string) string {
	dir, err := filepath.EvalSymlinks("/sys/class/video4linux/" + node + "/device")
	if err != nil {
		return "virtual"
	}
	for ; len(dir) > len("/sys/devices"); dir = filepath.Dir(dir) {
		vid, err := os.ReadFile(dir + "/idVendor")
		if err != nil {
			continue
		}
		pid, _ := os.ReadFile(dir + "/idProduct")
		speed, _ := os.ReadFile(dir + "/speed")
		return fmt.Sprintf("usb %s:%s at %s, %s Mbit/s", strings.TrimSpace(string(vid)),
			strings.TrimSpace(string(pid)), filepath.Base(dir), strings.TrimSpace(string(speed)))
	}
	return "not usb"
}

func main() {
	nodes, _ := filepath.Glob("/dev/video[0-9]*")
	for _, path := range nodes {
		dev, err := v4l2.Open(path)
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			continue
		}
		c, err := dev.Capability()
		if err == nil && c.DeviceCaps&v4l2.CapCapture != 0 {
			fmt.Printf("%s  %s  [%s]\n", path, v4l2.CString(c.Card[:]), usbIdentity(filepath.Base(path)))
			for _, f := range dev.Formats(v4l2.BufCapture) {
				fmt.Printf("  %s:", v4l2.FourCCString(f.PixelFormat))
				for _, s := range dev.FrameSizes(f.PixelFormat) {
					if s.Type == 1 {
						fmt.Printf(" %dx%d", s.Dims[0], s.Dims[1])
					} else {
						fmt.Printf(" %dx%d..%dx%d", s.Dims[0], s.Dims[3], s.Dims[1], s.Dims[4])
					}
				}
				fmt.Println()
			}
		}
		dev.Close()
	}
}
