export CARGO_HOME := $(CURDIR)/build/cargo-home
export RUSTUP_HOME := $(CURDIR)/build/rustup
export PATH := $(CARGO_HOME)/bin:$(PATH)

.PHONY: all clean
all: $(CARGO_HOME)/bin/rustup
	"$(DEVKITPRO)/portlibs/wiiu/bin/powerpc-eabi-cmake" -S .. -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build --parallel
	cp build/03-hybrid-sdl/wiiu_book_demo.wuhb 03-hybrid-sdl.wuhb

$(CARGO_HOME)/bin/rustup:
	mkdir -p "$(CARGO_HOME)"
	curl -fsSL https://sh.rustup.rs -o "$(CARGO_HOME)/rustup-init.sh"
	sh "$(CARGO_HOME)/rustup-init.sh" -y --no-modify-path --default-toolchain none

clean:
	$(RM) -r build 03-hybrid-sdl.wuhb
