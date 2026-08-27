CC := gcc
LD := ld
RUSTC := rustc
HOST_CC ?= cc
QEMU ?= qemu-system-i386

CFLAGS := -m32 -ffreestanding -fno-pie -fno-stack-protector -Wall -Wextra
LUA_DIR := upstream/lua
LUA_COMPAT := lua_compat/include
LUA_CFLAGS := $(CFLAGS) -fno-builtin -mno-sse -mno-sse2 -mfpmath=387 \
	-DLUA_32BITS -I$(LUA_COMPAT) -I$(LUA_DIR)

LUA_CORE_NAMES := \
	lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c \
	llex.c lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c \
	ltable.c ltm.c lundump.c lvm.c lzio.c
LUA_CORE_SOURCES := $(addprefix $(LUA_DIR)/,$(LUA_CORE_NAMES))
LUA_OBJECTS := $(addprefix build/lua/,$(LUA_CORE_NAMES:.c=.o))
LUA_BRIDGE_OBJECTS := astra_lua.o astra_lua_platform.o astra_lua_setjmp.o
NATIVE_APP_CFLAGS := $(CFLAGS) -fno-builtin -mno-sse -mno-sse2 -mfpmath=387 -Inative
NATIVE_APP_OBJECTS := build/native/hello-embed.o

.PHONY: all run clear clean uefi-image lua-host-test fetch-tool-sources language-runtimes language-selftest-iso native-selftest-iso legacy-input-iso

# make: build the kernel, bootable ISO, and UEFI hardware image
all: astraos.iso uefi-image

boot.o: boot.s
	$(CC) $(CFLAGS) -c $< -o $@

kernel.o: kernel.c astra_lua.h astra_heap.h astra_xhci.h astra_r8168.h \
		native/astra_native.h tls_trust_anchors.h
	$(CC) $(CFLAGS) -c $< -o $@

# ORIZON is a separate C frontend selected by GRUB. It includes the shared
# Astra kernel implementation so every driver and service stays in one place.
orizon.o: orizon.c kernel.c astra_lua.h astra_heap.h astra_xhci.h astra_r8168.h \
		native/astra_native.h tls_trust_anchors.h
	$(CC) $(CFLAGS) -c orizon.c -o $@

astra_xhci.o: astra_xhci.c astra_xhci.h
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

astra_r8168.o: astra_r8168.c astra_r8168.h
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/native/hello.o: native/hello.c native/astra_native.h
	mkdir -p build/native
	$(CC) $(NATIVE_APP_CFLAGS) -c $< -o $@

build/native/hello.elf: build/native/hello.o native/linker.ld
	$(LD) -m elf_i386 -T native/linker.ld -nostdlib $< -o $@

build/native/hello-embed.o: build/native/hello.elf
	cd build/native && objcopy -I binary -O elf32-i386 -B i386 hello.elf hello-embed.o

astra_heap.o: astra_heap.c astra_heap.h
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

astra_lua.o: astra_lua.c astra_lua.h $(LUA_DIR)/lua.h $(LUA_DIR)/luaconf.h
	$(CC) $(LUA_CFLAGS) -c $< -o $@

astra_lua_platform.o: astra_lua_platform.c
	$(CC) $(LUA_CFLAGS) -c $< -o $@

astra_lua_setjmp.o: astra_lua_setjmp.s
	$(CC) $(CFLAGS) -c $< -o $@

build/lua/%.o: $(LUA_DIR)/%.c $(wildcard $(LUA_DIR)/*.h)
	mkdir -p build/lua
	$(CC) $(LUA_CFLAGS) -c $< -o $@

security.a: security.rs
	$(RUSTC) --target i686-unknown-linux-gnu --crate-type staticlib -C panic=abort -C opt-level=2 -C target-cpu=pentium2 $< -o $@

kernel.bin: linker.ld boot.o kernel.o astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a
	$(LD) -m elf_i386 -T linker.ld -nostdlib boot.o kernel.o \
		astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a -o $@

orizon.bin: linker.ld boot.o orizon.o astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a
	$(LD) -m elf_i386 -T linker.ld -nostdlib boot.o orizon.o \
		astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a -o $@

astraos.iso: kernel.bin orizon.bin grub.cfg
	mkdir -p iso/boot/grub
	cp kernel.bin iso/boot/kernel.bin
	cp orizon.bin iso/boot/orizon.bin
	cp grub.cfg iso/boot/grub/grub.cfg
	grub-mkrescue -o $@ iso

uefi-image: kernel.bin
	bash scripts/build-uefi.sh

# Fetch upstream source trees for the planned C compiler and Bash port.
fetch-tool-sources:
	bash scripts/fetch-tool-sources.sh

language-runtimes: fetch-tool-sources
	bash scripts/build-language-runtimes.sh

language-selftest-iso: boot.o astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) security.a
	mkdir -p build/language-selftest/iso/boot/grub
	$(CC) $(CFLAGS) -DASTRA_LANGUAGE_SELFTEST -c kernel.c -o build/language-selftest/kernel.o
	$(LD) -m elf_i386 -T linker.ld -nostdlib boot.o build/language-selftest/kernel.o \
		astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) security.a \
		-o build/language-selftest/kernel.bin
	cp build/language-selftest/kernel.bin build/language-selftest/iso/boot/kernel.bin
	cp grub.cfg build/language-selftest/iso/boot/grub/grub.cfg
	grub-mkrescue -o build/language-selftest/astra-language-selftest.iso \
		build/language-selftest/iso

native-selftest-iso: boot.o astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a
	mkdir -p build/native-selftest/iso/boot/grub
	$(CC) $(CFLAGS) -DASTRA_NATIVE_SELFTEST -c kernel.c -o build/native-selftest/kernel.o
	$(LD) -m elf_i386 -T linker.ld -nostdlib boot.o build/native-selftest/kernel.o \
		astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a \
		-o build/native-selftest/kernel.bin
	cp build/native-selftest/kernel.bin build/native-selftest/iso/boot/kernel.bin
	cp grub.cfg build/native-selftest/iso/boot/grub/grub.cfg
	grub-mkrescue -o build/native-selftest/astra-native-selftest.iso \
		build/native-selftest/iso

# BIOS/CSM image that preserves firmware USB-to-PS/2 emulation instead of
# resetting xHCI. This provides a hardware-input fallback while the native
# controller driver remains available in the normal ISO and UEFI image.
legacy-input-iso: boot.o astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a
	mkdir -p build/legacy-input/iso/boot/grub
	$(CC) $(CFLAGS) -DASTRA_LEGACY_INPUT -c kernel.c -o build/legacy-input/kernel.o
	$(LD) -m elf_i386 -T linker.ld -nostdlib boot.o build/legacy-input/kernel.o \
		astra_heap.o astra_xhci.o astra_r8168.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) $(NATIVE_APP_OBJECTS) security.a \
		-o build/legacy-input/kernel.bin
	cp build/legacy-input/kernel.bin build/legacy-input/iso/boot/kernel.bin
	cp grub.cfg build/legacy-input/iso/boot/grub/grub.cfg
	grub-mkrescue -o astra-legacy-input.iso build/legacy-input/iso

# make run: build and launch Astra in QEMU with serial output in the terminal
run: all
	$(QEMU) -cdrom ./astraos.iso -serial stdio

# Pass a wired Sony DualSense (USB 054c:0ce6) through to Astra's native xHCI
# driver. Keep the normal run target usable when no controller is connected.
run-controller: all
	$(QEMU) -cdrom ./astraos.iso -serial stdio -device qemu-xhci,id=xhci -device usb-host,vendorid=0x054c,productid=0x0ce6

# Native host test for the same core, bridge, allocator, and Lua program.
lua-host-test:
	mkdir -p build/lua-host
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -DLUA_32BITS \
		-I$(LUA_DIR) astra_lua.c tests/lua_host_test.c $(LUA_CORE_SOURCES) \
		-lm -o build/lua-host/astra-lua-test
	./build/lua-host/astra-lua-test

# Keep the project's historical 'clear' target and provide the usual alias.
clear:
	rm -f boot.o kernel.o orizon.o astra_heap.o astra_xhci.o astra_r8168.o security.a kernel.bin orizon.bin astraos.iso iso/boot/kernel.bin iso/boot/orizon.bin
	rm -f $(LUA_BRIDGE_OBJECTS)
	rm -rf build/lua build/lua-host
	rm -rf build/native build/native-selftest
	rm -rf build/legacy-input
	rm -f astra-legacy-input.iso
	rm -f astra-hardware.img
	rm -rf build/uefi hardware-boot

clean: clear
