# Nuke built-in rules.
.SUFFIXES:

# Delete the target of a failed recipe.
.DELETE_ON_ERROR:

# Target architecture to build for. Default to x86_64.
ARCH := x86_64

# Default user QEMU flags. These are appended to the QEMU command calls.
QEMUFLAGS := -m 2G

# Per-architecture user controllable QEMU flags.
ifeq ($(ARCH),x86_64)
    QEMU_MACHINE := -M q35
    # Uncomment this line and comment out/remove the xHCI/USB keyboard/mouse
    # block below if the kernel does not support xHCI/USB and wants legacy
    # PS/2 keyboard and mouse instead.
    QEMU_DEVICES :=
    #QEMU_DEVICES := \
    #    -device qemu-xhci \
    #    -device usb-kbd \
    #    -device usb-mouse
    # RDRAND: random numbers for TLS (programs/browser/tls.c).
    QEMU_CPU := -cpu qemu64,+rdrand
    # Persistent FAT32 data disk on a legacy IDE controller (q35 only has
    # AHCI, which the ATA PIO driver can't talk to). Created once, never
    # deleted by clean: delete data.img yourself to start from scratch.
    DATA_IMG := data.img
    DATA_SIZE := 64
    QEMU_DATA_DISK := \
        -device piix3-ide,id=ide \
        -drive id=data,file=$(DATA_IMG),format=raw,if=none \
        -device ide-hd,drive=data,bus=ide.0
    # Network card the kernel has a driver for, on QEMU's own little network
    # (NAT to the host's: outgoing connections work, DHCP and DNS included).
    QEMU_NETWORK := \
        -netdev user,id=net0 \
        -device e1000,netdev=net0
else
    QEMU_MACHINE := -M virt
    ifeq ($(ARCH),aarch64)
        QEMU_CPU := -cpu cortex-a72
    endif
    ifeq ($(ARCH),riscv64)
        QEMU_CPU := -cpu rv64
    endif
    ifeq ($(ARCH),loongarch64)
        QEMU_CPU := -cpu la464
    endif
    QEMU_DEVICES := \
        -device ramfb \
        -device qemu-xhci \
        -device usb-kbd \
        -device usb-mouse
endif

override QEMUFLAGS := \
    $(QEMU_MACHINE) \
    $(QEMU_CPU) \
    $(QEMU_DEVICES) \
    $(QEMU_DATA_DISK) \
    $(QEMU_NETWORK) \
    $(QEMUFLAGS)
override QEMU_UEFI_FW := \
    -drive if=pflash,unit=0,format=raw,file=edk2-ovmf-bins/ovmf-code-$(ARCH).fd,readonly=on \
    -drive if=pflash,unit=1,format=raw,file=ovmf-vars-$(ARCH).fd

# Internal per-architecture flags for xorriso and sgdisk calls and for which EFI binaries to use.
ifeq ($(ARCH),x86_64)
    override LIMINE_EFI := BOOTX64.EFI BOOTIA32.EFI
    override XORRISO_BIOS_FLAGS := \
        -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table
    override SGDISK_MBR_FLAGS := -m 1
else
    ifeq ($(ARCH),aarch64)
        override LIMINE_EFI := BOOTAA64.EFI
    endif
    ifeq ($(ARCH),riscv64)
        override LIMINE_EFI := BOOTRISCV64.EFI
    endif
    ifeq ($(ARCH),loongarch64)
        override LIMINE_EFI := BOOTLOONGARCH64.EFI
    endif
    override XORRISO_BIOS_FLAGS :=
    override SGDISK_MBR_FLAGS :=
endif

override IMAGE_NAME := template-$(ARCH)

# User controllable size of the HDD image, in MiB.
HDD_SIZE := 64

# Internal HDD geometry that should not be changed by the user. Older mtools
# require one; 64 heads of 32 sectors make a cylinder exactly 1 MiB in size.
override HDD_HEADS := 64
override HDD_SECTORS_PER_TRACK := 32
override HDD_CYLINDER_SECTORS := $(shell echo $$(( $(HDD_HEADS) * $(HDD_SECTORS_PER_TRACK) )))

# Internal HDD partition layout that should not be changed by the user. sgdisk
# lays the partition out as GPT, even where it then converts the table to MBR,
# so the first and last cylinders are left to the GPT structures.
override HDD_PART_START := $(HDD_CYLINDER_SECTORS)
override HDD_PART_SECTORS := $(shell echo $$(( ($(HDD_SIZE) - 2) * $(HDD_CYLINDER_SECTORS) )))
override HDD_PART_END := $(shell echo $$(( $(HDD_PART_START) + $(HDD_PART_SECTORS) - 1 )))
override HDD_PART_OFFSET := $(shell echo $$(( $(HDD_PART_START) * 512 )))

# Toolchain for building the 'limine' executable for the host.
HOST_CC := cc
HOST_CFLAGS := -g -O2 -pipe
HOST_CPPFLAGS :=
HOST_LDFLAGS :=
HOST_LIBS :=

.PHONY: all
all: $(IMAGE_NAME).iso

.PHONY: all-hdd
all-hdd: $(IMAGE_NAME).hdd

.PHONY: run
run: edk2-ovmf-bins ovmf-vars-$(ARCH).fd $(IMAGE_NAME).iso | $(DATA_IMG)
	qemu-system-$(ARCH) \
		-cdrom $(IMAGE_NAME).iso \
		$(QEMUFLAGS) \
		$(QEMU_UEFI_FW)

.PHONY: run-hdd
run-hdd: edk2-ovmf-bins ovmf-vars-$(ARCH).fd $(IMAGE_NAME).hdd | $(DATA_IMG)
	qemu-system-$(ARCH) \
		-hda $(IMAGE_NAME).hdd \
		$(QEMUFLAGS) \
		$(QEMU_UEFI_FW)

ifeq ($(ARCH),x86_64)
.PHONY: run-bios
run-bios: $(IMAGE_NAME).iso | $(DATA_IMG)
	qemu-system-$(ARCH) \
		-cdrom $(IMAGE_NAME).iso \
		-boot d \
		$(QEMUFLAGS)

.PHONY: run-hdd-bios
run-hdd-bios: $(IMAGE_NAME).hdd | $(DATA_IMG)
	qemu-system-$(ARCH) \
		-hda $(IMAGE_NAME).hdd \
		$(QEMUFLAGS)

$(DATA_IMG):
	dd if=/dev/zero of=$(DATA_IMG) bs=1M count=$(DATA_SIZE)
	mformat -i $(DATA_IMG) -F -v DATA ::

# Self-contained SDK for building programs on any machine, without this
# repo: dist/unholy-sdk/ and dist/unholy-sdk.tar.gz. See sdk/README.md.
SDK_DIST := dist/unholy-sdk

.PHONY: sdk
sdk: kernel/.deps-obtained
	rm -rf $(SDK_DIST) dist/unholy-sdk.tar.gz
	mkdir -p $(SDK_DIST)/bin $(SDK_DIST)/include $(SDK_DIST)/lib $(SDK_DIST)/uhc/std $(SDK_DIST)/licenses
	cp sdk/unholy-cc $(SDK_DIST)/bin/
	cp sdk/README.md $(SDK_DIST)/
	cp sdk/include/*.h $(SDK_DIST)/include/
	cp -R kernel/freestanding-c-hdrs/include $(SDK_DIST)/include/c
	cp -R kernel/freestanding-cxx-hdrs/include $(SDK_DIST)/include/cxx
	cp kernel/freestanding-c-hdrs/LICENSE $(SDK_DIST)/licenses/freestanding-c-hdrs.LICENSE
	cp kernel/freestanding-cxx-hdrs/LICENSE $(SDK_DIST)/licenses/freestanding-cxx-hdrs.LICENSE
	cp kernel/src/std/*.uhc $(SDK_DIST)/uhc/std/
	cp sdk/uhc/runtime.uhc $(SDK_DIST)/uhc/
	$(SDK_DIST)/bin/unholy-cc -c sdk/crt0.c -o $(SDK_DIST)/lib/crt0.o
	$(SDK_DIST)/bin/unholy-cc -c sdk/string.c -o $(SDK_DIST)/lib/string.o
	$(SDK_DIST)/bin/unholy-cc -c sdk/cxxrt.cpp -o $(SDK_DIST)/lib/cxxrt.o
	COPYFILE_DISABLE=1 tar -czf dist/unholy-sdk.tar.gz -C dist unholy-sdk

# Build every programs/<name>/ into <name>.elf with the SDK above (so the
# SDK that gets shipped is the one tested) and copy it to /bin/<name>.elf on
# the data disk, where the shell finds it as `<name>`.
# Program names must fit FAT 8.3: at most 8 characters.
# A program's `flags` file, if it has one, holds more unholy-cc arguments
# (paths from here): include directories, objects to link with...
.PHONY: programs
programs: sdk bearssl | $(DATA_IMG)
	@mdir -i $(DATA_IMG) ::/bin >/dev/null 2>&1 || mmd -i $(DATA_IMG) ::/bin
	@set -e; for d in programs/*/; do \
		n=$$(basename $$d); \
		echo "  PROG $$n"; \
		$(SDK_DIST)/bin/unholy-cc -o $$d$$n.elf $$(ls $$d*.c $$d*.cc $$d*.cpp $$d*.uhc 2>/dev/null) \
			$$(cat $${d}flags 2>/dev/null); \
		mcopy -o -i $(DATA_IMG) $$d$$n.elf ::/bin/$$n.elf; \
	done

# BearSSL (TLS), downloaded and built once for the programs that use it.
.PHONY: bearssl
bearssl: sdk
	ports/bearssl/build $(SDK_DIST)/bin/unholy-cc

# Doom (doomgeneric + the shareware WAD, both downloaded by get-doom). Type
# `doom` in the shell. The WAD and the savegames are in /doom on the data disk.
.PHONY: doom
doom: sdk | $(DATA_IMG)
	ports/doom/get-doom
	$(SDK_DIST)/bin/unholy-cc -o ports/doom/doom.elf -w -Iports/doom/libc -Iports/doom/src \
		ports/doom/*.c ports/doom/libc/*.c ports/doom/src/*.c
	@mdir -i $(DATA_IMG) ::/bin >/dev/null 2>&1 || mmd -i $(DATA_IMG) ::/bin
	@mdir -i $(DATA_IMG) ::/doom >/dev/null 2>&1 || mmd -i $(DATA_IMG) ::/doom
	mcopy -o -i $(DATA_IMG) ports/doom/doom.elf ::/bin/doom.elf
	mcopy -o -i $(DATA_IMG) ports/doom/doom1.wad ::/doom/doom1.wad

# Build everything, boot it in QEMU with no screen and no KVM, and load a page
# in the browser. Never touches $(DATA_IMG). See test/README.md.
.PHONY: headless
headless:
	python3 test/browser.py
endif

.INTERMEDIATE: edk2-ovmf-bins.tar.gz
edk2-ovmf-bins.tar.gz:
	curl -fL -o $@ https://github.com/osdev0/edk2-ovmf-stable-bins/releases/latest/download/edk2-ovmf-bins.tar.gz

# Writable copy of the UEFI variable store. Without one, OVMF saves its
# variables as an "NvVars" file on the first FAT filesystem it finds.
ovmf-vars-$(ARCH).fd: | edk2-ovmf-bins
	cp edk2-ovmf-bins/ovmf-vars-$(ARCH).fd $@

edk2-ovmf-bins: edk2-ovmf-bins.tar.gz
	rm -rf edk2-ovmf-bins
	gunzip < edk2-ovmf-bins.tar.gz | tar -xf -

.INTERMEDIATE: limine-binary.tar.gz
limine-binary.tar.gz:
	curl -fL -o $@ https://github.com/Limine-Bootloader/Limine/releases/latest/download/limine-binary.tar.gz

# Date the source by the tarball, not the release inside it, so that what
# is made from it is remade whenever it is extracted. Not by the clock, as
# some touch use a finer one than file writes, dating it after what follows.
limine-binary/limine.c: limine-binary.tar.gz
	rm -rf limine-binary
	gunzip < limine-binary.tar.gz | tar -xf -
	touch -r limine-binary.tar.gz $@

# The utility depends on records of the variables it is built with, named
# after them, which are compared here and remade when they differ. They are
# made after extracting, which removes them.
override VARSFILES := $(addprefix limine-binary/,HOST_CC HOST_CFLAGS HOST_CPPFLAGS HOST_LDFLAGS HOST_LIBS)
override CHANGED_VARSFILES := $(foreach f,$(VARSFILES),$(shell printf '%s\n' '$(subst ','\'',$($(notdir $(f))))' | cmp -s - $(f) 2>/dev/null || echo $(f)))
.PHONY: FORCE
FORCE:
$(CHANGED_VARSFILES): FORCE
$(VARSFILES): limine-binary/limine.c
	@printf '%s\n' '$(subst ','\'',$($(notdir $@)))' > $@

# Remove the utility first, as its makefile does not track the toolchain.
limine-binary/limine: limine-binary/limine.c $(VARSFILES)
	rm -f $@
	$(MAKE) -C limine-binary \
		CC="$(HOST_CC)" \
		CFLAGS="$(HOST_CFLAGS)" \
		CPPFLAGS="$(HOST_CPPFLAGS)" \
		LDFLAGS="$(HOST_LDFLAGS)" \
		LIBS="$(HOST_LIBS)"

kernel/.deps-obtained:
	./kernel/get-deps

.PHONY: kernel
kernel: kernel/.deps-obtained
	$(MAKE) -C kernel

$(IMAGE_NAME).iso: limine-binary/limine kernel
	rm -rf iso_root
	mkdir -p iso_root/boot
	cp kernel/bin-$(ARCH)/kernel iso_root/boot/
	mkdir -p iso_root/boot/limine
	cp limine.conf limine-binary/limine-uefi-cd.bin iso_root/boot/limine/
ifeq ($(ARCH),x86_64)
	cp limine-binary/limine-bios.sys limine-binary/limine-bios-cd.bin iso_root/boot/limine/
endif
	mkdir -p iso_root/EFI/BOOT
	cp $(addprefix limine-binary/,$(LIMINE_EFI)) iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J $(XORRISO_BIOS_FLAGS) \
		-hfsplus -apm-block-size 2048 \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o $(IMAGE_NAME).iso
ifeq ($(ARCH),x86_64)
	./limine-binary/limine bios-install $(IMAGE_NAME).iso
endif
	rm -rf iso_root

$(IMAGE_NAME).hdd: limine-binary/limine kernel
	rm -f $(IMAGE_NAME).hdd
	dd if=/dev/null bs=1024k seek=$(HDD_SIZE) of=$(IMAGE_NAME).hdd
	PATH=$$PATH:/usr/sbin:/sbin sgdisk $(IMAGE_NAME).hdd -n 1:$(HDD_PART_START):$(HDD_PART_END) -t 1:ef00 $(SGDISK_MBR_FLAGS)
ifeq ($(ARCH),x86_64)
	./limine-binary/limine bios-install $(IMAGE_NAME).hdd
endif
	mformat -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) -T $(HDD_PART_SECTORS) -h $(HDD_HEADS) -s $(HDD_SECTORS_PER_TRACK) ::
	mmd -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) ::/EFI ::/EFI/BOOT ::/boot ::/boot/limine
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) kernel/bin-$(ARCH)/kernel ::/boot
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) limine.conf ::/boot/limine
ifeq ($(ARCH),x86_64)
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) limine-binary/limine-bios.sys ::/boot/limine
endif
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) $(addprefix limine-binary/,$(LIMINE_EFI)) ::/EFI/BOOT

.PHONY: clean
clean:
	$(MAKE) -C kernel clean
	rm -rf iso_root $(IMAGE_NAME).iso $(IMAGE_NAME).hdd dist

.PHONY: distclean
distclean:
	$(MAKE) -C kernel distclean
	rm -rf iso_root *.iso *.hdd limine-binary limine-binary.tar.gz edk2-ovmf-bins edk2-ovmf-bins.tar.gz ovmf-vars-*.fd
