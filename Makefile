all: build/rastertotd4 build/td4210d.ppd
build/rastertotd4: rastertotd4.c
	mkdir -p build
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -mmacosx-version-min=13.0 -o $@ $< -lcups -lcupsimage
build/td4210d.ppd: td4210d.drv
	mkdir -p build
	ppdc -d build td4210d.drv
clean:
	rm -rf build
.PHONY: all clean
