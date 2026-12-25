.PHONY: all pdf html check examples lab-image lab-test book-image book-docker clean
all: pdf
pdf:            ## book/linux-video-graphics-stack.pdf
	python3 scripts/build-book.py
html:           ## build/book.html
	python3 scripts/build-book.py --html
check:          ## links, images, included files
	python3 scripts/build-book.py --check
examples:       ## C and C++ examples on this machine
	$(MAKE) -C examples/c
	$(MAKE) -C examples/cpp
lab-image:      ## container for the examples
	lab/run.sh build
lab-test:       ## all the tests
	lab/tests/run-all.sh
book-image:     ## container for the book
	docker build -t lab/video-book -f docker/Dockerfile.book docker
# The tree is streamed with tar, because bind mounts fail on some network file systems.
book-docker:    ## build the book in the container
	tar cf - --exclude='examples/c*/bin' --exclude=examples/go/bin --exclude=examples/gpu/bin --exclude=target Makefile scripts book/src book/style.css lab examples results README.md | \
	docker run --rm -i lab/video-book sh -c 'tar xf - && make pdf >&2 && tar cf - book/*.pdf' | tar xf -
clean:
	rm -rf build
	$(MAKE) -C examples/c clean
	$(MAKE) -C examples/cpp clean
