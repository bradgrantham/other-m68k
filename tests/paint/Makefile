# Paint tests: the paint program driven in the emulator by typed keys, mouse steps and a
# held joystick, and the files it saves compared with pictures drawn by the graphics
# library on the PC (check.c). Needs fw/build/flash.img with paint on C: and
# emu/build/m68k-emu from the top-level build, and mkfs.vfat and mcopy for the card image.
.PHONY: check clean
check:
	sh run.sh
clean:
	rm -rf build
