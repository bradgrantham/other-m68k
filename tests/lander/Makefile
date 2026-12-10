# Lander tests: the game run in the emulator. With -a it flies itself, and the score it
# prints as it leaves is compared with the same flights made on the PC (check.c); with
# nothing pressed it crashes three times; with the engine held on it does not. Needs
# fw/build/flash.img with lander on C: and emu/build/m68k-emu from the top-level build.
.PHONY: check clean
check:
	sh run.sh
clean:
	rm -rf build
