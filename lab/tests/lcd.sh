#!/bin/sh
# LCD examples: panel driver (compile only), device trees, timing and firmware tools.
cd /work || exit 1
K=$(ls -d /lib/modules/*-amd64/build | head -1)
{
echo '$ make panel_min.ko'
make -s -C "$K" M=/work/examples/kernel W=1 panel_min.ko 2>&1 | grep -v 'Skipping BTF' | tail -20
modinfo -F description examples/kernel/panel_min.ko; modinfo -F alias examples/kernel/panel_min.ko
for f in spi-lcd-overlay:-@ dsi-panel:; do
    dtc ${f#*:} -I dts -O dtb -o /tmp/x.dtb "examples/devicetree/${f%:*}.dts" && echo "${f%:*}.dts: ok, $(stat -c %s /tmp/x.dtb) bytes"
done
python3 examples/python/mipi_dbi_firmware.py examples/devicetree/ili9341-init.txt /tmp/panel.bin && xxd /tmp/panel.bin 2>/dev/null || od -An -tx1 /tmp/panel.bin
echo '$ mipi_dbi_firmware.py --dump panel.bin'; python3 examples/python/mipi_dbi_firmware.py --dump /tmp/panel.bin
echo; echo '$ panel_timing.py 800 40 20 20 1280 30 4 10 60 24 4'; python3 examples/python/panel_timing.py 800 40 20 20 1280 30 4 10 60 24 4
echo; echo '$ panel_timing.py --spi 240 320 32'; python3 examples/python/panel_timing.py --spi 240 320 32
} 2>&1 | tee results/lcd.txt
