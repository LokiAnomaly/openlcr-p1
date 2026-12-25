PYTHON ?= python3
OUT ?= artifacts
STOCK ?= APP_LCR-P1-EN_V1.2.0_261111.bin
TOOL ?= tools/openlcr.py

.PHONY: all build test clean

all: build

# Standard OpenLCR image (application 0x08001800-0x0800FE00, persistence page 0x0800FE00).
build:
	$(PYTHON) -B $(TOOL) build "$(OUT)"

# Build and run the host, firmware-build and packaging tests.
test:
	$(PYTHON) -B -m unittest discover -s tests -v

clean:
	find . -type d -name __pycache__ -prune -exec rm -rf {} +
	rm -rf "$(OUT)"
