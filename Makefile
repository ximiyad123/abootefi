CC = clang
LD = lld-link
CFLAGS = --target=aarch64-unknown-windows -ffreestanding -fno-builtin -fshort-wchar -fno-stack-protector -mgeneral-regs-only -mstack-probe-size=65536 -O2 -Wall

BOOTAA64.EFI: main.o
	$(LD) -subsystem:efi_application -entry:efi_main -nodefaultlib -out:$@ $^

main.o: main.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f main.o BOOTAA64.EFI
