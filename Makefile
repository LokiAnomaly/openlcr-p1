PYTHON ?= python3
OUT ?= artifacts
STOCK ?= APP_LCR-P1-EN_V1.2.0_261111.bin

.PHONY: all build full-flash test clean

all: build

# Standard OpenLCR v29 image (application 0x08001800-0x0800FC00, safe persistence page 0x0800FC00).
build:
	$(PYTHON) firmware/build.py "$(OUT)/v29"

# Experimental full-flash image (application 0x08001800-0x08010000, persistence disabled).
full-flash:
	$(PYTHON) firmware/build.py --full-flash "$(OUT)/v29-full"

# Build and run the host, firmware-build and packaging tests.
test:
	$(PYTHON) -B -m unittest discover -s tests -v

clean:
	find . -type d -name __pycache__ -prune -exec rm -rf {} +
	rm -rf "$(OUT)"
