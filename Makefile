PYTHON ?= python3
OUT ?= artifacts
STOCK ?= APP_LCR-P1-EN_V1.2.0_261111.bin
TOOL ?= tools/openlcr.py

.PHONY: all build package test clean

all: build

# Standard OpenLCR v29 image (application 0x08001800-0x0800FE00, persistence page 0x0800FE00).
build:
	$(PYTHON) $(TOOL) build "$(OUT)/v29"

# Package the built image into the 59,324-byte USB carrier.
package: build
	$(PYTHON) $(TOOL) package "$(OUT)/v29/openlcr.bin" --stock "$(STOCK)" --output "$(OUT)/v29/openlcr-usb.bin"

# Build and run the host, firmware-build and packaging tests.
test:
	$(PYTHON) -B -m unittest discover -s tests -v

clean:
	find . -type d -name __pycache__ -prune -exec rm -rf {} +
	rm -rf "$(OUT)"
