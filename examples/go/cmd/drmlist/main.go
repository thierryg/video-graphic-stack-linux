// drmlist reports GPUs and outputs from sysfs as JSON.
package main

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
)

type output struct {
	Card      string   `json:"card"`
	Connector string   `json:"connector"`
	Type      string   `json:"type"`
	Driver    string   `json:"driver"`
	Status    string   `json:"status"`
	Monitor   string   `json:"monitor,omitempty"`
	WidthCm   int      `json:"width_cm,omitempty"`
	HeightCm  int      `json:"height_cm,omitempty"`
	Modes     []string `json:"modes,omitempty"`
}

func read(p string) string {
	b, _ := os.ReadFile(p)
	return strings.TrimSpace(string(b))
}

// parseEDID extracts the size and the name from the base block.
func parseEDID(o *output, e []byte) {
	if len(e) < 128 || !bytes.Equal(e[:8], []byte{0, 255, 255, 255, 255, 255, 255, 0}) {
		return
	}
	o.WidthCm, o.HeightCm = int(e[21]), int(e[22])
	for i := 54; i < 126; i += 18 {
		if bytes.Equal(e[i:i+4], []byte{0, 0, 0, 0xfc}) {
			o.Monitor = strings.TrimSpace(string(e[i+5 : i+18]))
		}
	}
}

func main() {
	dirs, _ := filepath.Glob("/sys/class/drm/card[0-9]*-*")
	outs := []output{}
	for _, d := range dirs {
		card, conn, _ := strings.Cut(filepath.Base(d), "-")
		o := output{Card: card, Connector: conn, Status: read(d + "/status")}
		o.Type = conn[:max(strings.LastIndex(conn, "-"), 0)] // "HDMI-A-1" -> "HDMI-A"
		if drv, err := os.Readlink("/sys/class/drm/" + card + "/device/driver"); err == nil {
			o.Driver = filepath.Base(drv)
		}
		if m := read(d + "/modes"); m != "" {
			o.Modes = strings.Split(m, "\n")
		}
		edid, _ := os.ReadFile(d + "/edid")
		parseEDID(&o, edid)
		outs = append(outs, o)
	}
	enc := json.NewEncoder(os.Stdout)
	enc.SetIndent("", "  ")
	_ = enc.Encode(outs)
}
