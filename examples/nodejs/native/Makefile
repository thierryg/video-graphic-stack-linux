# The headers come from libnode-dev (Debian) or from the Node.js tarball:
#   make NODE_INCLUDE=$HOME/.nvm/versions/node/v24.0.0/include/node
NODE_INCLUDE ?= $(firstword $(wildcard /usr/include/node $(shell dirname $$(dirname $$(readlink -f $$(command -v node))))/include/node))
ioctl.node: ioctl.c
	$(CC) -O2 -Wall -Wextra -shared -fPIC -I$(NODE_INCLUDE) -o $@ $<
clean:
	rm -f ioctl.node
.PHONY: clean
