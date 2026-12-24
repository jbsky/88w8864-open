# Open firmware for the Marvell 88W8864
#
#   make         build 88W8864.bin
#   make check   build it and compare it with release.md5
#   make clean   remove the image and the Python caches

PYTHON ?= python3
IMAGE  := 88W8864.bin
SRCS   := $(wildcard tools/*.py os/* os/data/* maps/*)

all: $(IMAGE)

$(IMAGE): $(SRCS)
	$(PYTHON) tools/patch_stock_os2.py - $@ build5

check: $(IMAGE)
	md5sum -c release.md5

clean:
	rm -rf $(IMAGE) tools/__pycache__

.PHONY: all check clean
.DELETE_ON_ERROR:
