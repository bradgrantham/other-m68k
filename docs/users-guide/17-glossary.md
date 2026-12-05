# Words used in this guide {ix="glossary"}

Address
:   The number that picks out one byte of memory or one register. Addresses in this guide
    are written in hex.

Argument
:   A word typed after a program's name to tell it what to work on.

Baud
:   Bits a second on a serial line.

BIOS
:   Basic Input/Output System. The program in the ROM chips that starts the Griffin Jr.,
    runs the monitor and does the routine work for other programs.

Bit
:   A single on-or-off value. Eight make a byte.

Bus error
:   What the processor reports when it asks for an address and nothing answers.

Byte
:   Eight bits, enough for a number from 0 to 255. One character of text or one pixel of the
    picture.

CPLD
:   A chip of simple logic whose arrangement is loaded into it. The Griffin Jr. has two,
    which tie all the other chips together.

Cursor
:   The white block that shows where the next character you type will go.

Directory
:   A named group of files on a drive. Also called a folder.

Drive
:   A place where files are kept. C: is in the ROM chips and D: is the SD card.

File
:   A named piece of stored information.

Flash memory
:   Memory that keeps its contents without power and can be rewritten in blocks. The ROM
    chips are flash memory.

Frame
:   One complete drawing of the screen by the television. There are 60 a second.

HDMI
:   The socket modern televisions and monitors use, which carries picture and sound in
    one cable. The Griffin Jr. sends a copy of its picture and sound there.

Hex
:   Hexadecimal: counting in sixteens, with the digits 0 to 9 and a to f.

Hue
:   The kind of color a thing has, such as green or rose, apart from how bright it is.
    The Griffin Jr. has eight.

Interrupt
:   A signal that makes the processor set aside what it is doing to deal with something
    that cannot wait.

KB
:   Kilobyte: 1,024 bytes.

Line level
:   The strength of sound signal that passes between pieces of audio equipment, about
    1 volt. The audio input expects it.

Monitor
:   The part of the BIOS that prints the prompt and carries out the commands you type.

NTSC
:   The color television system used in North America and Japan.

Page
:   One complete picture in memory. The Griffin Jr. has two and shows one at a time.

Pixel
:   One of the small colored squares that make up the picture. The screen is 320 pixels
    wide and 240 high, or 640 wide after `mode 640`.

Program
:   A list of instructions for the computer.

Prompt
:   The `C:/>` that shows the monitor is ready for a command.

RAM
:   Random access memory. The working memory, which forgets everything when the power
    goes off.

Register
:   An address that is connected to a part of the machine instead of to memory. Also one
    of the processor's own places for holding a number.

ROM
:   Read-only memory. Memory that keeps its contents without power.

RP2354B
:   A microcontroller, a small computer in one chip. On the Griffin Jr. it runs the USB
    sockets and the HDMI socket, and takes no part in the computing.

Sample
:   One number in the list of numbers that makes up a recorded sound.

Script
:   A text file of monitor commands, with a name ending in `.CMD`.

SDK
:   Software development kit. The files a programmer needs to write programs for the
    Griffin Jr. in C.

System call
:   A request from a program to the BIOS.

USB
:   The flat socket that keyboards, mice and much else plug into. The Griffin Jr. has two
    for a keyboard and a mouse, and takes its power through a third, smaller one.

Variable
:   In BASIC, a name that stands for a number or a piece of text.

WAV file
:   A sound file that begins with a note of its own sample rate and size. `record` makes
    them and `sdplay` plays them.

Word
:   Two bytes taken together: 16 bits.
