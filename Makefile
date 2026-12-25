CC := gcc
LD := ld
RUSTC := rustc
HOST_CC ?= cc
PYTHON ?= python3
QEMU ?= qemu-system-i386
QEMU_X86_64 ?= qemu-system-x86_64
OBJCOPY ?= objcopy
WEB_COMPAT ?= 0

UNAME_S := $(shell uname -s)
BREW ?= $(shell command -v brew 2>/dev/null)
LLVM_PREFIX ?= $(shell $(BREW) --prefix llvm 2>/dev/null)
LLD_PREFIX ?= $(shell $(BREW) --prefix lld 2>/dev/null)
RUSTUP_PREFIX ?= $(shell $(BREW) --prefix rustup 2>/dev/null)
BINUTILS_PREFIX ?= $(shell $(BREW) --prefix binutils 2>/dev/null)
QEMU_PREFIX ?= $(shell $(BREW) --prefix qemu 2>/dev/null)
MACOS_CC := $(LLVM_PREFIX)/bin/clang --target=i686-unknown-linux-gnu
MACOS_UEFI_CC := $(LLVM_PREFIX)/bin/clang --target=x86_64-unknown-linux-gnu
MACOS_LD := $(LLD_PREFIX)/bin/ld.lld
MACOS_RUSTC := $(RUSTUP_PREFIX)/bin/rustc
MACOS_LLVM_OBJCOPY := $(LLVM_PREFIX)/bin/llvm-objcopy
MACOS_GNU_OBJCOPY := $(BINUTILS_PREFIX)/bin/gobjcopy
MACOS_QEMU_SHARE := $(QEMU_PREFIX)/share/qemu

OBJ := build/obj
KERNEL := build/kernel.bin
IMAGES := build/images
INCLUDES := -I. -Isrc/kernel -Isrc/drivers -Isrc/runtime/lua \
    -Isrc/apps/native -Isrc/security -Isrc/browser -Isrc/network -Iupstream/bearssl/inc
CFLAGS := -m32 -ffreestanding -fno-pie -fno-stack-protector -mno-sse -mno-sse2 -mfpmath=387 -Wall -Wextra \
    -DASTRA_HOST_BRIDGES=$(WEB_COMPAT) $(INCLUDES) -Isrc/runtime/lua/compat/include
KERNEL_HEADERS := $(wildcard src/kernel/*.h src/drivers/*.h src/runtime/lua/*.h \
    src/apps/native/*.h src/security/*.h src/browser/*.h src/network/*.h src/runtime/javascript/*.h)
LUA_DIR := upstream/lua
LUA_COMPAT := src/runtime/lua/compat/include
LUA_CFLAGS := $(CFLAGS) -fno-builtin -mno-sse -mno-sse2 -mfpmath=387 \
    -DLUA_32BITS -I$(LUA_COMPAT) -I$(LUA_DIR)
LUA_CORE_NAMES := lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c \
    llex.c lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c \
    ltable.c ltm.c lundump.c lvm.c lzio.c
LUA_CORE_SOURCES := $(addprefix $(LUA_DIR)/,$(LUA_CORE_NAMES))
LUA_OBJECTS := $(addprefix build/lua/,$(LUA_CORE_NAMES:.c=.o))
LUA_BRIDGE_OBJECTS := $(addprefix $(OBJ)/,astra_lua.o astra_lua_platform.o astra_lua_setjmp.o)
NATIVE_APP_CFLAGS := $(CFLAGS) -fno-builtin -mno-sse -mno-sse2 -mfpmath=387
JS_DIR := upstream/quickjs-2026-06-04
JS_NAMES := quickjs dtoa libregexp libunicode cutils
JS_OBJECTS := $(addprefix build/javascript/,$(addsuffix .o,$(JS_NAMES))) build/javascript/astra_js.o build/javascript/platform.o build/javascript/math.o
JS_FLAGS := -m32 -O2 -ffreestanding -fno-builtin -fno-pie -fno-stack-protector -mno-sse -mno-sse2 -mfpmath=387 -D__astra__ -DCONFIG_VERSION='"2026-06-04"' -Isrc/runtime/javascript/include -Isrc/runtime/lua/compat/include -I$(JS_DIR)

AEVUM_H264_SOURCES := $(wildcard upstream/h264bsd/src/*.c)
AEVUM_H264_OBJECTS := $(patsubst upstream/h264bsd/src/%.c,build/video/%.o,$(AEVUM_H264_SOURCES))
AEVUM_VIDEO_OBJECTS := build/video/aevum_video.o $(AEVUM_H264_OBJECTS)

COMMON_OBJECTS := build/aevum_aac.o build/video/aevum_hda.o $(AEVUM_VIDEO_OBJECTS) $(JS_OBJECTS) $(OBJ)/boot.o $(OBJ)/astra_heap.o $(OBJ)/astra_xhci.o \
    $(OBJ)/astra_r8168.o $(OBJ)/astra_nvme.o $(LUA_BRIDGE_OBJECTS) $(LUA_OBJECTS) \
    build/native/hello-embed.o build/browser/astra_exec.o build/browser/astra_process.o build/browser/astra_syscall.o build/browser/astra_vm.o build/browser/astra_chromium_adapter.o build/browser/astra_chromium_platform.o \
    build/lib/security.a build/lib/bearssl.a

.PHONY: all run run-macos run-macos-native macos-check macos-kernel macos-uefi-image chromium-entities portable-uefi-image run-portable \
    astra-browser-foundation \
    clear clean uefi-image lua-host-test fetch-tool-sources host-toolchain-check \
    native-selftest-iso legacy-input-iso css-test css-host-test css-native-test \
    css-selftest-kernel run-controller kernel.bin orizon.bin astraos.iso

ifeq ($(UNAME_S),Darwin)
legacy: macos-uefi-image
else
legacy: $(IMAGES)/astraos.iso uefi-image
endif

$(OBJ):
	mkdir -p $@

build/javascript/%.o: $(JS_DIR)/%.c $(wildcard $(JS_DIR)/*.h) $(wildcard src/runtime/javascript/include/*.h src/runtime/javascript/include/sys/*.h)
	mkdir -p build/javascript
	$(CC) $(JS_FLAGS) -Ibuild/javascript -c $< -o $@

build/javascript/%.o: src/runtime/javascript/%.c src/runtime/javascript/astra_js.h $(wildcard src/runtime/javascript/include/*.h)
	mkdir -p build/javascript
	$(CC) $(JS_FLAGS) -Ibuild/javascript -c $< -o $@

$(OBJ)/boot.o: boot/boot.s | $(OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/kernel.o: src/kernel/kernel.c $(KERNEL_HEADERS) | $(OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/orizon.o: src/kernel/orizon.c src/kernel/kernel.c $(KERNEL_HEADERS) | $(OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/astra_heap.o: src/kernel/astra_heap.c src/kernel/astra_heap.h | $(OBJ)
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_exec.o: src/browser/astra_exec.c src/browser/astra_exec.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_process.o: src/kernel/astra_process.c src/kernel/astra_process.h src/browser/astra_exec.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_syscall.o: src/kernel/astra_syscall.c src/kernel/astra_syscall.h src/kernel/astra_process.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_vm.o: src/kernel/astra_vm.c src/kernel/astra_vm.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_chromium_adapter.o: src/browser/astra_chromium_adapter.c src/browser/astra_chromium_adapter.h src/kernel/astra_process.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

build/browser/astra_chromium_platform.o: src/browser/astra_chromium_platform.c src/browser/astra_chromium_platform.h src/kernel/astra_vm.h src/kernel/astra_process.h
	mkdir -p build/browser
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

$(OBJ)/astra_xhci.o $(OBJ)/astra_r8168.o $(OBJ)/astra_nvme.o: $(OBJ)/%.o: src/drivers/%.c src/drivers/%.h | $(OBJ)
	$(CC) $(CFLAGS) -fno-builtin -c $< -o $@

$(OBJ)/astra_lua.o: src/runtime/lua/astra_lua.c src/runtime/lua/astra_lua.h $(LUA_DIR)/lua.h $(LUA_DIR)/luaconf.h | $(OBJ)
	$(CC) $(LUA_CFLAGS) -c $< -o $@

$(OBJ)/astra_lua_platform.o: src/runtime/lua/astra_lua_platform.c | $(OBJ)
	$(CC) $(LUA_CFLAGS) -c $< -o $@

$(OBJ)/astra_lua_setjmp.o: src/runtime/lua/astra_lua_setjmp.s | $(OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

build/lua/%.o: $(LUA_DIR)/%.c $(wildcard $(LUA_DIR)/*.h) $(wildcard $(LUA_COMPAT)/*.h)
	mkdir -p build/lua
	$(CC) $(LUA_CFLAGS) -c $< -o $@

build/native/hello.o: src/apps/native/hello.c src/apps/native/astra_native.h
	mkdir -p build/native
	$(CC) $(NATIVE_APP_CFLAGS) -c $< -o $@

build/native/hello.elf: build/native/hello.o src/apps/native/linker.ld
	$(LD) -m elf_i386 -T src/apps/native/linker.ld -nostdlib $< -o $@

build/native/hello-embed.o: build/native/hello.elf
	cd build/native && $(OBJCOPY) -I binary -O elf32-i386 -B i386 hello.elf hello-embed.o

build/lib/security.a: src/security/security.rs
	mkdir -p build/lib
	$(RUSTC) --target i686-unknown-linux-gnu --crate-type staticlib -C panic=abort \
	    -C opt-level=2 -C target-cpu=pentium2 $< -o $@

$(KERNEL): boot/linker.ld $(OBJ)/kernel.o $(COMMON_OBJECTS)
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib $(OBJ)/kernel.o $(COMMON_OBJECTS) -o $@

build/orizon.bin: boot/linker.ld $(OBJ)/orizon.o $(COMMON_OBJECTS)
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib $(OBJ)/orizon.o $(COMMON_OBJECTS) -o $@

$(IMAGES)/astraos.iso: $(KERNEL) build/orizon.bin boot/grub.cfg
	mkdir -p build/iso/boot/grub $(IMAGES)
	cp $(KERNEL) build/iso/boot/kernel.bin
	cp build/orizon.bin build/iso/boot/orizon.bin
	cp boot/grub.cfg build/iso/boot/grub/grub.cfg
	grub-mkrescue -o $@ build/iso

# Compatibility aliases never recreate build products in the project root.
kernel.bin: $(KERNEL)
orizon.bin: build/orizon.bin
astraos.iso: $(IMAGES)/astraos.iso

uefi-image: $(KERNEL)
	bash scripts/build-uefi.sh

portable-uefi-image: $(KERNEL)
	CC="$(shell command -v clang 2>/dev/null || command -v gcc 2>/dev/null)" LD="$(shell command -v ld.lld 2>/dev/null || command -v ld 2>/dev/null)" OBJCOPY="$(shell if command -v objcopy >/dev/null 2>&1; then command -v objcopy; elif command -v gobjcopy >/dev/null 2>&1; then command -v gobjcopy; elif [ -x "$(BINUTILS_PREFIX)/bin/gobjcopy" ]; then echo "$(BINUTILS_PREFIX)/bin/gobjcopy"; elif [ -x "$(LLVM_PREFIX)/bin/llvm-objcopy" ]; then echo "$(LLVM_PREFIX)/bin/llvm-objcopy"; elif command -v llvm-objcopy >/dev/null 2>&1; then command -v llvm-objcopy; fi)" bash scripts/build-uefi.sh

ifeq ($(UNAME_S),Darwin)
portable-uefi-image: CC := $(MACOS_CC)
portable-uefi-image: LD := $(MACOS_LD)
endif

run-portable: portable-uefi-image
	@command -v "$(QEMU_X86_64)" >/dev/null || { echo "QEMU x86_64 is required on this PC"; exit 1; }
	@firmware="$${OVMF_CODE:-}"; if [ -z "$$firmware" ]; then for candidate in /usr/share/edk2/x64/OVMF_CODE.fd /usr/share/OVMF/OVMF_CODE.fd /opt/homebrew/share/qemu/edk2-x86_64-code.fd /opt/homebrew/Cellar/qemu/*/share/qemu/edk2-x86_64-code.fd; do if [ -f "$$candidate" ]; then firmware="$$candidate"; break; fi; done; fi; if [ -z "$$firmware" ]; then echo "UEFI firmware not found; set OVMF_CODE=/path/to/OVMF_CODE.fd"; exit 1; fi; "$(QEMU_X86_64)" -m "$${ASTRA_MEMORY:-512M}" -M q35 -cpu max -drive if=pflash,format=raw,readonly=on,file="$$firmware" -drive format=raw,snapshot=on,file=build/images/astra-hardware.img -serial stdio -display none

fetch-tool-sources:
	bash scripts/fetch-tool-sources.sh

# Optional host portability check; never included in an Astra runtime.
host-toolchain-check: fetch-tool-sources
	bash scripts/build-language-runtimes.sh

native-selftest-iso: $(COMMON_OBJECTS)
	mkdir -p build/native-selftest/iso/boot/grub
	$(CC) $(CFLAGS) -DASTRA_NATIVE_SELFTEST -c src/kernel/kernel.c -o build/native-selftest/kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/native-selftest/kernel.o $(COMMON_OBJECTS) -o build/native-selftest/kernel.bin
	cp build/native-selftest/kernel.bin build/native-selftest/iso/boot/kernel.bin
	cp boot/grub.cfg build/native-selftest/iso/boot/grub/grub.cfg
	grub-mkrescue -o build/native-selftest/astra-native-selftest.iso build/native-selftest/iso

legacy-input-iso: $(COMMON_OBJECTS)
	mkdir -p build/legacy-input/iso/boot/grub $(IMAGES)
	$(CC) $(CFLAGS) -DASTRA_LEGACY_INPUT -c src/kernel/kernel.c -o build/legacy-input/kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/legacy-input/kernel.o $(COMMON_OBJECTS) -o build/legacy-input/kernel.bin
	cp build/legacy-input/kernel.bin build/legacy-input/iso/boot/kernel.bin
	cp boot/grub.cfg build/legacy-input/iso/boot/grub/grub.cfg
	grub-mkrescue -o $(IMAGES)/astra-legacy-input.iso build/legacy-input/iso

.PHONY: javascript-selftest-kernel javascript-test
javascript-test: javascript-selftest-kernel
	$(PYTHON) tests/run_javascript_guest.py $(QEMU) build/javascript/test-kernel.bin

javascript-selftest-kernel: $(COMMON_OBJECTS)
	$(CC) $(CFLAGS) -Itests -DASTRA_JS_SELFTEST -c src/kernel/kernel.c -o build/javascript/test-kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/javascript/test-kernel.o $(COMMON_OBJECTS) -o build/javascript/test-kernel.bin
run-legacy: legacy
	$(QEMU) -cpu max -cdrom $(IMAGES)/astraos.iso -serial stdio -netdev user,id=n1,hostfwd=udp::12345-:53,hostfwd=tcp::12345-:80,hostfwd=tcp::12346-:443 -device rtl8139,netdev=n1

ifeq ($(UNAME_S),Darwin)
javascript-selftest-kernel: CC := $(MACOS_CC)
javascript-selftest-kernel: LD := $(MACOS_LD)
javascript-selftest-kernel: RUSTC := $(MACOS_RUSTC)
javascript-selftest-kernel: AR := $(LLVM_PREFIX)/bin/llvm-ar
javascript-selftest-kernel: OBJCOPY := $(MACOS_LLVM_OBJCOPY)
run-legacy: run-macos
macos-kernel css-selftest-kernel css-native-test network-selftest-kernel: AR := $(LLVM_PREFIX)/bin/llvm-ar
macos-kernel css-selftest-kernel css-native-test: CC := $(MACOS_CC)
macos-kernel css-selftest-kernel css-native-test: LD := $(MACOS_LD)
macos-kernel css-selftest-kernel css-native-test: RUSTC := $(MACOS_RUSTC)
macos-kernel css-selftest-kernel css-native-test: OBJCOPY := $(MACOS_LLVM_OBJCOPY)
else
run-legacy: legacy
	$(QEMU) -cpu max -cdrom $(IMAGES)/astraos.iso -serial stdio
endif

macos-check:
	@test -x "$(LLVM_PREFIX)/bin/clang" || { echo "Missing Homebrew llvm"; exit 1; }
	@test -x "$(LLD_PREFIX)/bin/ld.lld" || { echo "Missing Homebrew lld"; exit 1; }
	@test -x "$(RUSTUP_PREFIX)/bin/rustc" || { echo "Missing Homebrew rustup/toolchain"; exit 1; }
	@test -x "$(BINUTILS_PREFIX)/bin/gobjcopy" || { echo "Missing Homebrew binutils"; exit 1; }
	@command -v mformat >/dev/null || { echo "Missing mtools"; exit 1; }
	@command -v $(QEMU_X86_64) >/dev/null || { echo "Missing QEMU"; exit 1; }

astra-browser-foundation:
	mkdir -p build/browser
	$(MACOS_CC) $(CFLAGS) -c src/browser/astra_exec.c -o build/browser/astra_exec.o
	$(MACOS_CC) $(CFLAGS) -c src/kernel/astra_process.c -o build/browser/astra_process.o
	@echo "Astra-native browser executable and process loader validated."

chromium-entities: chromium-src/third_party/blink/renderer/core/html/parser/html_entity_names.csv tools/chromium/generate_html_entities.py
	$(PYTHON) tools/chromium/generate_html_entities.py
	@echo "Astra HTML entity table generated from Chromium source."

macos-kernel: macos-check $(KERNEL)

macos-uefi-image: macos-kernel
	mkdir -p build/uefi build/hardware-boot/EFI/BOOT $(IMAGES)
	cp $(KERNEL) build/uefi/kernel.elf
	$(MACOS_UEFI_CC) -m64 -ffreestanding -fno-stack-protector -fpic -fshort-wchar \
	    -mno-red-zone -fno-asynchronous-unwind-tables -fno-unwind-tables \
	    -Wall -Wextra -c boot/uefi/loader.c -o build/uefi/loader.o
	$(MACOS_UEFI_CC) -m64 -ffreestanding -fno-stack-protector -fpic -mno-red-zone \
	    -c boot/uefi/transition.S -o build/uefi/transition.o
	cd build/uefi && $(MACOS_LLVM_OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 kernel.elf kernel-embed.o
	$(MACOS_LD) -nostdlib -z nocombreloc -T tools/gnu-efi/usr/lib/elf_x86_64_efi.lds \
	    -shared -Bsymbolic tools/gnu-efi/usr/lib/crt0-efi-x86_64.o \
	    build/uefi/loader.o build/uefi/transition.o build/uefi/kernel-embed.o \
	    -Ltools/gnu-efi/usr/lib -lefi -lgnuefi -o build/uefi/loader.so
	$(MACOS_GNU_OBJCOPY) -I elf64-x86-64 -O pei-x86-64 --subsystem efi-app \
	    -j .text -j .rodata -j .sdata -j .data -j .dynamic -j .dynsym \
	    -j .rel -j .rela -j .reloc build/uefi/loader.so build/uefi/BOOTX64.EFI
	cp build/uefi/BOOTX64.EFI build/hardware-boot/EFI/BOOT/BOOTX64.EFI
	truncate -s 64M $(IMAGES)/astra-hardware.img
	mformat -i $(IMAGES)/astra-hardware.img -F -v ASTRAHW ::
	mmd -i $(IMAGES)/astra-hardware.img ::/EFI
	mmd -i $(IMAGES)/astra-hardware.img ::/EFI/BOOT
	mcopy -i $(IMAGES)/astra-hardware.img build/uefi/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI

run-macos:
	@sh "./Launch Astra.command"

run-macos-native:
	@ASTRA_NATIVE=1 sh "./Launch Astra.command"

run-controller: legacy
	$(QEMU) -cpu max -cdrom $(IMAGES)/astraos.iso -serial stdio -device qemu-xhci,id=xhci \
	    -device usb-host,vendorid=0x054c,productid=0x0ce6

lua-host-test:
	mkdir -p build/lua-host
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -DLUA_32BITS $(INCLUDES) \
	    -I$(LUA_DIR) src/runtime/lua/astra_lua.c tests/lua_host_test.c $(LUA_CORE_SOURCES) \
	    -lm -o build/lua-host/astra-lua-test
	./build/lua-host/astra-lua-test

css-host-test:
	mkdir -p build/css-test
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	    -Isrc/browser -Itests tests/css_host_test.c -o build/css-test/host-test
	./build/css-test/host-test

css-selftest-kernel: $(COMMON_OBJECTS) src/kernel/kernel.c $(KERNEL_HEADERS) tests/css_cases.h
	mkdir -p build/css-test
	$(CC) $(CFLAGS) -Itests -DASTRA_CSS_SELFTEST -c src/kernel/kernel.c -o build/css-test/kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/css-test/kernel.o $(COMMON_OBJECTS) -o build/css-test/kernel.bin

css-native-test: css-selftest-kernel
	$(PYTHON) tests/run_css_guest.py $(QEMU) build/css-test/kernel.bin

css-test: css-host-test css-native-test

# Only generated outputs; source trees and upstream packages are preserved.
clear:
	rm -f $(OBJ)/*.o build/lib/security.a build/kernel.bin build/orizon.bin
	rm -rf build/lua build/lua-host build/native build/native-selftest build/legacy-input
	rm -rf build/network-test build/bearssl
	rm -f build/lib/bearssl.a
	rm -rf build/css-test build/uefi build/hardware-boot build/iso build/images
clean: clear

# BearSSL is compiled into the guest. Disable hosted OS and SIMD dependencies.
BEAR_SOURCES := $(wildcard upstream/bearssl/src/*/*.c)
BEAR_HEADERS := $(wildcard upstream/bearssl/inc/*.h upstream/bearssl/src/*.h)
BEAR_OBJECTS := $(patsubst upstream/bearssl/src/%.c,build/bearssl/%.o,$(BEAR_SOURCES))
BEAR_FLAGS := -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 -DBR_USE_WIN32_RAND=0 \
    -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_TIME=0 -DBR_RDRAND=0 \
    -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_POWER8=0
build/bearssl/%.o: upstream/bearssl/src/%.c $(BEAR_HEADERS)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Os -fno-builtin -mno-sse -mno-sse2 $(BEAR_FLAGS) \
	    -Isrc/runtime/lua/compat/include -Iupstream/bearssl/src -c $< -o $@
build/lib/bearssl.a: $(BEAR_OBJECTS)
	mkdir -p build/lib
	$(AR) rcs $@ $(BEAR_OBJECTS)

NETWORK_TEST_FLAGS ?= -DASTRA_DNS_PORT=18553
NETWORK_TEST_ROOTS := $(if $(findstring ASTRA_NETWORK_LIVE,$(NETWORK_TEST_FLAGS)),,build/network-test/network_test_roots.h)
.PHONY: network-host-test network-selftest-kernel network-test
network-host-test:
	mkdir -p build/network-test
	$(HOST_CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
	    -Isrc/network -Itests tests/network_host_test.c -o build/network-test/host-test
	./build/network-test/host-test
ifeq ($(UNAME_S),Darwin)
network-selftest-kernel: CC := $(MACOS_CC)
network-selftest-kernel: LD := $(MACOS_LD)
network-selftest-kernel: RUSTC := $(MACOS_RUSTC)
network-selftest-kernel: OBJCOPY := $(MACOS_LLVM_OBJCOPY)
endif
network-selftest-kernel: $(COMMON_OBJECTS) src/kernel/kernel.c $(KERNEL_HEADERS) tests/network_cases.h $(NETWORK_TEST_ROOTS)
	mkdir -p build/network-test
	$(CC) $(CFLAGS) -Itests -Ibuild/network-test $(NETWORK_TEST_FLAGS) -DASTRA_NETWORK_SELFTEST -c src/kernel/kernel.c -o build/network-test/kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/network-test/kernel.o $(COMMON_OBJECTS) -o build/network-test/kernel.bin
network-test: network-host-test
	$(PYTHON) tests/run_network_guest.py

# Embed the browser APIs whenever their source changes.
build/javascript/browser-api.h: src/runtime/javascript/browser.js scripts/embed-javascript.py
	mkdir -p build/javascript
	$(PYTHON) scripts/embed-javascript.py $< $@
build/javascript/astra_js.o: build/javascript/browser-api.h

.PHONY: javascript-network-test
javascript-network-test: javascript-selftest-kernel
	$(CC) $(CFLAGS) -Itests -DASTRA_JS_SELFTEST -DASTRA_JS_NETWORK_TEST -c src/kernel/kernel.c -o build/javascript/network-kernel.o
	$(LD) -m elf_i386 -T boot/linker.ld -nostdlib build/javascript/network-kernel.o $(COMMON_OBJECTS) -o build/javascript/network-kernel.bin
	$(PYTHON) tests/run_javascript_network_guest.py $(QEMU) build/javascript/network-kernel.bin
ifeq ($(UNAME_S),Darwin)
javascript-network-test: CC := $(MACOS_CC)
javascript-network-test: LD := $(MACOS_LD)
endif

# Changing engines must rebuild the kernel, even when source timestamps match.
.PHONY: browser-mode-force
build/browser-mode: browser-mode-force
	@mkdir -p build
	@if test "`cat $@ 2>/dev/null`" != "$(WEB_COMPAT)"; then echo "$(WEB_COMPAT)" > $@; fi
$(OBJ)/kernel.o: build/browser-mode

.PHONY: compatibility-selftest-kernel
compatibility-selftest-kernel: macos-kernel
	$(MACOS_CC) $(CFLAGS) -Itests -DASTRA_COMPAT_SELFTEST -DASTRA_WEBKIT_PORT=18091 -c src/kernel/kernel.c -o build/web-compat/guest.o
	$(MACOS_LD) -m elf_i386 -T boot/linker.ld -nostdlib build/web-compat/guest.o $(COMMON_OBJECTS) -o build/web-compat/guest.bin


build/video/%.o: upstream/h264bsd/src/%.c
	@mkdir -p build/video
	$(CC) $(CFLAGS) -O2 -fno-builtin -include src/kernel/astra_heap.h -Iupstream/h264bsd/src -c $< -o $@

build/video/aevum_video.o: src/kernel/aevum_video.c
	@mkdir -p build/video
	$(CC) $(CFLAGS) -O2 -fno-builtin -Iupstream/minimp4 -Iupstream/h264bsd/src -Iupstream/libhelix/src/libhelix-aac -c $< -o $@

build/video/aevum_hda.o: src/drivers/aevum_hda.c
	mkdir -p build/video
	$(CC) $(CFLAGS) -O2 -fno-builtin -c $< -o $@

# AevumOS native build
include Makefile.x86_64

.PHONY: all run run-legacy
.DEFAULT_GOAL := all

ifeq ($(UNAME_S),Darwin)
all: legacy
run: run-legacy
else
all: build64
run: run64
endif
