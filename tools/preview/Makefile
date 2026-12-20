# Builds the desktop preview tool. Run from anywhere:
#   make -C tools/preview
#   tools/preview/build/preview --time 2026-12-20T22:00:00Z --out preview-out
ROOT := ../..
CORE := $(ROOT)/lib/skycore/src
SRCS := preview.cpp $(shell find $(CORE) -name '*.cpp')
CSRCS := $(ROOT)/lib/astronomy/astronomy.c $(ROOT)/lib/qrcodegen/qrcodegen.c
INC := -I$(CORE) -I$(ROOT)/lib/astronomy -I$(ROOT)/lib/qrcodegen -I$(ROOT)/assets/generated
OBJS := $(patsubst %,build/obj/%.o,$(notdir $(SRCS) $(CSRCS)))

build/preview: $(SRCS) $(CSRCS) $(shell find $(CORE) -name '*.h') $(wildcard $(ROOT)/assets/generated/*.h) png_writer.h
	@mkdir -p build
	gcc -O2 -c $(ROOT)/lib/astronomy/astronomy.c -o build/astronomy.o
	gcc -O2 -c $(ROOT)/lib/qrcodegen/qrcodegen.c -o build/qrcodegen.o
	g++ -O2 -std=c++17 -Wall $(INC) $(SRCS) build/astronomy.o build/qrcodegen.o -lm -o $@

clean:
	rm -rf build

.PHONY: clean
