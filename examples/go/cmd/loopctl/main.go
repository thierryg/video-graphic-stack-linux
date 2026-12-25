// loopctl is v4l2loopback-ctl in Go, with the standard library only.
// Same commands as examples/c/loopctl.c.
package main

import (
	"bytes"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"syscall"
	"unsafe"
)

type config struct {
	OutputNr, Unused                           int32
	Label                                      [32]byte
	MinW, MaxW, MinH, MaxH                     uint32
	MaxBuffers, MaxOpeners, Debug, AnnounceAll int32
}

type control struct{ ID, Value uint32 }

// v4l2_format, v4l2_requestbuffers, v4l2_streamparm and v4l2_buffer (64-bit layout)
type format struct {
	Type, _                      uint32
	Width, Height, PixFmt, Field uint32
	BytesPerLine, SizeImage      uint32
	_                            [176]byte
}
type reqbufs struct{ Count, Type, Memory, Caps, Flags uint32 }
type parm struct {
	Type, Capability, Mode, Num, Den uint32
	_                                [184]byte
}
type buffer struct {
	Index, Type uint32
	_           [52]byte
	Memory      uint32
	Offset      uint64
	Length      uint32
	_           [12]byte
}

const (
	out, capture  = 2, 1
	cidKeepFormat = 0x0098f900
	cidTimeout    = cidKeepFormat + 2
	cidImageIO    = cidKeepFormat + 3
	ctlPath       = "/dev/v4l2loopback"
	sysfs         = "/sys/devices/virtual/video4linux/"
)

// ioc builds an ioctl number: dir 1 = write, 2 = read, 3 = both.
func ioc(dir, typ, nr, size uintptr) uintptr { return dir<<30 | size<<16 | typ<<8 | nr }

func call[T any](f *os.File, name string, dir, typ, nr uintptr, arg *T) (int, error) {
	r, _, e := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), ioc(dir, typ, nr, unsafe.Sizeof(*arg)), uintptr(unsafe.Pointer(arg)))
	if e != 0 {
		return 0, fmt.Errorf("%s: %w", name, e)
	}
	return int(r), nil
}

// with opens a node, runs fn and closes the node: the driver counts open files.
func with(path string, fn func(*os.File) error) error {
	f, err := os.OpenFile(path, os.O_RDWR, 0)
	if err != nil {
		return err
	}
	defer f.Close()
	return fn(f)
}

func setControl(f *os.File, id, value uint32) error {
	_, err := call(f, "VIDIOC_S_CTRL", 3, 'V', 28, &control{id, value})
	return err
}

func number(dev string) (int, error) {
	n, err := strconv.Atoi(strings.TrimPrefix(dev, "/dev/video"))
	if err != nil || !strings.HasPrefix(dev, "/dev/video") {
		return 0, fmt.Errorf("%s is not /dev/videoN", dev)
	}
	return n, nil
}

func attribute(nr int, name string) string {
	b, _ := os.ReadFile(fmt.Sprintf("%svideo%d/%s", sysfs, nr, name))
	return strings.TrimSpace(string(b))
}

func capsOf(nr int) string {
	if c := attribute(nr, "format"); c != "" {
		return c
	}
	return "any"
}

func text(b []byte) string { return string(bytes.TrimRight(b, "\x00")) }

func setFPS(nr int, fps string) error {
	num, den, found := strings.Cut(fps, "/")
	if !found {
		den = "1"
	}
	n, e1 := strconv.Atoi(num)
	d, e2 := strconv.Atoi(den)
	if e1 != nil || e2 != nil || n <= 0 || d <= 0 {
		return fmt.Errorf("bad rate %s", fps)
	}
	return os.WriteFile(fmt.Sprintf("%svideo%d/format", sysfs, nr), []byte(fmt.Sprintf("@%d/%d", n, d)), 0)
}

func list() error {
	return with(ctlPath, func(f *os.File) error {
		paths, _ := filepath.Glob(sysfs + "video*")
		var devices []int
		for _, p := range paths {
			if n, err := strconv.Atoi(strings.TrimPrefix(filepath.Base(p), "video")); err == nil {
				devices = append(devices, n)
			}
		}
		sort.Ints(devices)
		for _, nr := range devices {
			c := config{OutputNr: int32(nr), Unused: -1}
			if _, err := call(f, "query", 3, '~', 3, &c); err == nil {
				fmt.Printf("/dev/video%d\t%s\t%s\t%s\n", nr, text(c.Label[:]), attribute(nr, "state"), capsOf(nr))
			}
		}
		return nil
	})
}

func add(args []string) error {
	c := config{OutputNr: -1, Unused: -1, AnnounceAll: -1}
	for _, a := range args {
		if strings.HasPrefix(a, "/") {
			n, err := number(a)
			if err != nil {
				return err
			}
			c.OutputNr, c.Unused = int32(n), int32(n)
			continue
		}
		key, value, _ := strings.Cut(a, "=")
		if key == "name" {
			copy(c.Label[:31], value)
			continue
		}
		n, err := strconv.Atoi(value)
		if err != nil {
			return fmt.Errorf("bad argument %s", a)
		}
		switch key {
		case "exclusive_caps":
			c.AnnounceAll = 1
			if n != 0 {
				c.AnnounceAll = 0
			}
		case "max_buffers":
			c.MaxBuffers = int32(n)
		case "max_openers":
			c.MaxOpeners = int32(n)
		case "max_width":
			c.MaxW = uint32(n)
		case "max_height":
			c.MaxH = uint32(n)
		default:
			return fmt.Errorf("unknown option %s", key)
		}
	}
	if c.MaxBuffers > 32 {
		return errors.New("max_buffers must be at most 32")
	}
	return with(ctlPath, func(f *os.File) error {
		nr, err := call(f, "add", 1, '~', 1, &c)
		if err == nil {
			fmt.Printf("/dev/video%d\n", nr)
		}
		return err
	})
}

func query(nr int) error {
	return with(ctlPath, func(f *os.File) error {
		c := config{OutputNr: int32(nr), Unused: -1}
		if _, err := call(f, "query", 3, '~', 3, &c); err != nil {
			return err
		}
		exclusive := 0
		if c.AnnounceAll == 0 {
			exclusive = 1
		}
		fmt.Printf("device: /dev/video%d\nname: %s\nwidth: %d-%d\nheight: %d-%d\nmax_buffers: %d\nmax_openers: %d\nexclusive_caps: %d\n",
			c.OutputNr, text(c.Label[:]), c.MinW, c.MaxW, c.MinH, c.MaxH, c.MaxBuffers, c.MaxOpeners, exclusive)
		return nil
	})
}

func setCaps(dev, caps string) error {
	if caps == "any" {
		return with(dev, func(f *os.File) error { return setControl(f, cidKeepFormat, 0) })
	}
	mode, fps, hasFPS := strings.Cut(caps, "@")
	v := format{Type: out}
	if len(mode) < 8 || mode[4] != ':' {
		return errors.New("expected FOURCC:WIDTHxHEIGHT[@FPS]")
	}
	if _, err := fmt.Sscanf(mode[5:], "%dx%d", &v.Width, &v.Height); err != nil {
		return errors.New("expected FOURCC:WIDTHxHEIGHT[@FPS]")
	}
	v.PixFmt = uint32(mode[0]) | uint32(mode[1])<<8 | uint32(mode[2])<<16 | uint32(mode[3])<<24
	err := with(dev, func(f *os.File) error {
		if _, err := call(f, "VIDIOC_S_FMT", 3, 'V', 5, &v); err != nil {
			return err
		}
		return setControl(f, cidKeepFormat, 1)
	})
	if err != nil || !hasFPS {
		return err
	}
	nr, err := number(dev)
	if err != nil {
		return err
	}
	return setFPS(nr, fps)
}

func getFPS(dev string) error {
	return with(dev, func(f *os.File) error {
		p := parm{Type: out}
		if _, err := call(f, "VIDIOC_G_PARM", 3, 'V', 21, &p); err != nil {
			p = parm{Type: capture}
			if _, err = call(f, "VIDIOC_G_PARM", 3, 'V', 21, &p); err != nil {
				return err
			}
		}
		fmt.Printf("%d/%d\n", p.Den, p.Num)
		return nil
	})
}

func timeoutImage(dev, ms, file string) error {
	delay, err := strconv.ParseUint(ms, 10, 31)
	if err != nil {
		return err
	}
	picture, err := os.ReadFile(file)
	if err != nil {
		return err
	}
	// The button acts on the next open.
	if err := with(dev, func(f *os.File) error { return setControl(f, cidImageIO, 1) }); err != nil {
		return err
	}
	err = with(dev, func(f *os.File) error {
		v, r, b := format{Type: out}, reqbufs{Count: 1, Type: out, Memory: 1}, buffer{Type: out, Memory: 1}
		if _, err := call(f, "VIDIOC_G_FMT", 3, 'V', 4, &v); err != nil {
			return err
		}
		if _, err := call(f, "VIDIOC_S_FMT", 3, 'V', 5, &v); err != nil {
			return err
		}
		if _, err := call(f, "VIDIOC_REQBUFS", 3, 'V', 8, &r); err != nil {
			return err
		}
		if _, err := call(f, "VIDIOC_QUERYBUF", 3, 'V', 9, &b); err != nil {
			return err
		}
		if len(picture) != int(v.SizeImage) {
			return fmt.Errorf("%s: expected %d bytes", file, v.SizeImage)
		}
		m, err := syscall.Mmap(int(f.Fd()), int64(uint32(b.Offset)), int(b.Length), syscall.PROT_READ|syscall.PROT_WRITE, syscall.MAP_SHARED)
		if err != nil {
			return err
		}
		copy(m, picture)
		return syscall.Munmap(m)
	})
	if err != nil {
		return err
	}
	return with(dev, func(f *os.File) error { return setControl(f, cidTimeout, uint32(delay)) })
}

func run(a []string) error {
	if len(a) > 0 && a[0] == "add" {
		return add(a[1:])
	}
	nr := 0
	if len(a) > 1 {
		var err error
		if nr, err = number(a[1]); err != nil {
			return err
		}
	}
	switch key := fmt.Sprint(strings.Join(a[:min(len(a), 1)], ""), len(a)); key {
	case "version1":
		return with(ctlPath, func(f *os.File) error {
			var v uint32
			_, err := call(f, "version", 2, '~', 0, &v)
			if err == nil {
				fmt.Printf("%d.%d.%d\n", v>>16, v>>8&0xff, v&0xff)
			}
			return err
		})
	case "list1":
		return list()
	case "delete2":
		return with(ctlPath, func(f *os.File) error {
			// The device number is passed by value.
			if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), ioc(1, '~', 2, 4), uintptr(nr)); e != 0 {
				return fmt.Errorf("delete: %w", e)
			}
			return nil
		})
	case "query2":
		return query(nr)
	case "get-caps2":
		fmt.Println(capsOf(nr))
		return nil
	case "set-caps3":
		return setCaps(a[1], a[2])
	case "get-fps2":
		return getFPS(a[1])
	case "set-fps3":
		return setFPS(nr, a[2])
	case "timeout-image4":
		return timeoutImage(a[1], a[2], a[3])
	}
	return errors.New("usage: loopctl version|list|add|delete|query|get-caps|set-caps|get-fps|set-fps|timeout-image ...")
}

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "loopctl:", err)
		os.Exit(1)
	}
}
