# Open firmware for the Marvell 88W8864
#
#   make         build 88W8864.bin
#   make check   build it and compare it with release.md5
#   make test    build it and run the tests on it (needs the Python module unicorn)
#   make clean   remove the image and the Python caches

PYTHON ?= python3
IMAGE  := 88W8864.bin
STEP   := build14
MAP    := maps/sba1.map
SRCS   := $(wildcard tools/*.py os/* os/data/* maps/*)

all: $(IMAGE)

$(IMAGE): $(SRCS)
	$(PYTHON) tools/patch_stock_os2.py - $@ $(STEP)

check: $(IMAGE)
	md5sum -c release.md5

test: $(IMAGE)
	$(PYTHON) tools/test_nullframe.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_keyslots.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_hostcrypt.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_ratemask.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_giveback.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_guard.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_softretry.py $(IMAGE) $(MAP)
	$(PYTHON) tools/test_ht20len.py $(IMAGE) $(MAP)

clean:
	rm -rf $(IMAGE) tools/__pycache__

.PHONY: all check test clean
.DELETE_ON_ERROR:
