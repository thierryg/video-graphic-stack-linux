// Package v4l2 is a minimal V4L2 binding that uses only the standard library.
package v4l2

import (
	"bytes"
	"os"
	"syscall"
	"unsafe"
)

const (
	BufCapture = 1
	BufOutput  = 2
	CapCapture = 0x1
	CapOutput  = 0x2
	FieldNone  = 1
)

// The struct sizes are part of the ioctl numbers: do not reorder the fields.
type Capability struct {
	Driver       [16]byte
	Card         [32]byte
	BusInfo      [32]byte
	Version      uint32
	Capabilities uint32
	DeviceCaps   uint32
	_            [3]uint32
}

type FmtDesc struct {
	Index, Type, Flags uint32
	Description        [32]byte
	PixelFormat        uint32
	MbusCode           uint32
	_                  [3]uint32
}

type FrmSize struct {
	Index, PixelFormat, Type uint32
	Dims                     [6]uint32 // discrete: Dims[0] x Dims[1]
	_                        [2]uint32
}

type PixFormat struct {
	Width, Height, PixelFormat, Field     uint32
	BytesPerLine, SizeImage, Colorspace   uint32
	Priv, Flags, YCbCrEnc, Quant, XferFun uint32
}

// Format mirrors struct v4l2_format: the union starts at offset 8 on 64-bit.
type Format struct {
	Type uint32
	_    uint32
	Pix  PixFormat
	_    [200 - 48]byte
}

type Device struct{ *os.File }

func Open(path string) (*Device, error) {
	f, err := os.OpenFile(path, os.O_RDWR|syscall.O_NONBLOCK, 0)
	if err != nil {
		return nil, err
	}
	return &Device{f}, nil
}

func ioctl[T any](d *Device, dir, nr uintptr, arg *T) error {
	req := dir<<30 | unsafe.Sizeof(*arg)<<16 | 'V'<<8 | nr
	for {
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, d.Fd(), req, uintptr(unsafe.Pointer(arg)))
		switch e {
		case 0:
			return nil
		case syscall.EINTR:
			continue
		default:
			return os.NewSyscallError("ioctl", e)
		}
	}
}

func (d *Device) Capability() (c Capability, err error) {
	err = ioctl(d, 2, 0, &c)
	return
}

func (d *Device) Formats(bufType uint32) (out []FmtDesc) {
	for i := uint32(0); ; i++ {
		f := FmtDesc{Index: i, Type: bufType}
		if ioctl(d, 3, 2, &f) != nil {
			return
		}
		out = append(out, f)
	}
}

func (d *Device) FrameSizes(pixfmt uint32) (out []FrmSize) {
	for i := uint32(0); ; i++ {
		s := FrmSize{Index: i, PixelFormat: pixfmt}
		if ioctl(d, 3, 74, &s) != nil {
			return
		}
		out = append(out, s)
		if s.Type != 1 { // continuous or stepwise: a single entry
			return
		}
	}
}

// SetFormat returns the format that the driver really selected.
func (d *Device) SetFormat(bufType uint32, p PixFormat) (PixFormat, error) {
	f := Format{Type: bufType, Pix: p}
	err := ioctl(d, 3, 5, &f)
	return f.Pix, err
}

func FourCC(s string) uint32 {
	return uint32(s[0]) | uint32(s[1])<<8 | uint32(s[2])<<16 | uint32(s[3])<<24
}

func FourCCString(v uint32) string {
	return string([]byte{byte(v), byte(v >> 8), byte(v >> 16), byte(v >> 24)})
}

func CString(b []byte) string {
	if i := bytes.IndexByte(b, 0); i >= 0 {
		b = b[:i]
	}
	return string(b)
}
