```{=typst}
// The quick-reference card.  It repeats, in short form, appendices A and B, the editor's key
// table, the programs' command lines and a few addresses from chapter 10: when one of those
// changes, change it here too.
#set page(header: none, margin: (inside: 0.8in, outside: 0.45in, top: 0.5in, bottom: 0.65in))
#pagebreak(to: "odd", weak: true)
#{
  show heading: none
  heading(numbering: none)[Quick reference]
}
#ix("quick reference")
#let k = key
#qr-side([Griffin Jr. quick reference], [The monitor])[
  #qr-group("Files and drives",
    [`C:`  `D:`], [Go to that drive],
    [`dir [PATH]`], [List files (also `ls`)],
    [`cd [PATH]`], [Go to a directory. `cd ..` goes back out],
    [`mkdir NAME`], [Make a directory],
    [`rmdir NAME`], [Remove an empty directory],
    [`cat FILE`], [Print a text file (also `type`)],
    [`copy FROM TO`], [Copy files (also `cp`)],
    [`ren OLD NEW`], [Rename or move a file (also `mv`)],
    [`del FILE`], [Delete files. Does not ask (also `rm`)],
    [`*`  `?`], [In a name: any run of characters, any one character],
    [`format C:`], [Erase all of drive C:. Asks first],
    [`sd`], [Start the SD card again and describe it],
  )
  #qr-group("Programs and scripts", w: 44%,
    [`NAME [ARGUMENTS]`], [Run `NAME.ELF` or the script `NAME.CMD`, from here, C: or D:],
    [`run [-v] FILE`], [Run a program by its full name],
    [`go [ADDRESS]`], [Run what is in memory],
    [`srec`], [Receive a program on serial port A],
    [`echo TEXT`], [Print the text],
    [`exit`], [End the script that is running],
    [`date [YYYY-MM-DD HH:MM]`], [Show or set the clock],
    [`history`], [List the lines you have typed],
  )
  #qr-group("The machine", w: 26%,
    [`help [WORD]`  `?`], [The commands; one group; one command],
    [`info [hw]`], [The machine and its settings; `hw`: registers],
    [`cls`], [Clear the screen],
    [`beep`], [Play a short tone],
    [`led N`], [Green lights: 0 off, 1 LED0, 2 LED1, 3 both],
    [`page N`], [Show page 0 or page 1],
    [`mode 320`], [53 columns, in color],
    [`mode 640`], [80 columns, in black and white],
    [`margin ...`], [Pixels to keep clear at left, top, right, bottom (decimal)],
    [`ticks`], [Frames drawn since start-up],
    [`reset`], [Start again, memory test and all],
    [`reboot`], [Start the BIOS again],
    [`ramtest`], [Test the RAM. Loses the screen and any program],
  )
  #colbreak()
  #qr-group("Memory (numbers in hex)", w: 58%,
    [`md [ADDRESS] [LENGTH]`], [Show memory],
    [`mb ADDRESS BYTE ...`], [Write bytes],
    [`mw ADDRESS WORD ...`], [Write 16-bit words],
    [`ml ADDRESS LONG ...`], [Write 32-bit long words],
    [`fill ADDRESS LENGTH BYTE`], [Fill a range with one byte],
    [`regs`], [Print the last fault report again],
    [`flashid`], [Identify the ROM chips],
    [`flash FILE`], [Replace the BIOS. See appendix D],
  )
  #qr-group("Keys at the prompt", w: 40%,
    [#k[←] #k[→]], [Move along the line],
    [#k[Home] #k[End]], [Start or end of the line],
    [#k[Backspace] #k[Delete]], [Rub out before or under the cursor],
    [#k[Ctrl] + #k[U]], [Rub out the whole line],
    [#k[Ctrl] + #k[K]], [Rub out to the end of the line],
    [#k[Ctrl] + #k[W]], [Rub out the word before the cursor],
    [#k[↑] #k[↓]], [Bring back earlier lines],
    [#k[Tab]], [Complete a name. Twice lists the choices],
    [#k[ESC]], [Stop a listing, a copy or a script],
  )
  #qr-group("Starting up", w: 34%,
    [#k[ESC] held], [During the memory test: skip `AUTOEXEC.CMD`],
    [NMI button], [Stop a program and return to the prompt],
    [RESET button], [Start again. RAM is wiped, files are safe],
  )
  #qr-group("The green lights at start-up", w: 30%,
    [LED0 only], [Checking the ROM],
    [Both], [Testing the RAM],
    [LED1 only], [RAM passed, BIOS setting up],
    [Neither], [Ready],
    [Taking turns], [The RAM failed its test],
  )
]
#pagebreak()
#qr-side([Griffin Jr. quick reference], [The editor, the programs and BASIC])[
  #qr-group([The editor: `edit FILE`], w: 44%,
    [#k[←] #k[→] #k[↑] #k[↓]], [Move the cursor],
    [#k[Home] #k[End]], [Start or end of the line],
    [#k[Ctrl] + #k[←] #k[→]], [One word left or right],
    [#k[PgUp] #k[PgDn]], [Up or down a screen],
    [#k[Ctrl] + #k[Home] #k[End]], [Top or bottom of the file],
    [#k[Shift] + the above], [Move and select],
    [#k[Ctrl] + #k[A]], [Select everything],
    [#k[Ctrl] + #k[C] #k[X] #k[V]], [Copy, cut, paste],
    [#k[Ctrl] + #k[Z]], [Undo],
    [#k[Ctrl] + #k[F]], [Find],
    [#k[F3]], [Find the next one],
    [#k[Ctrl] + #k[G]], [Go to a line by number],
    [#k[Ctrl] + #k[S]], [Save],
    [#k[Ctrl] + #k[Q]], [Quit],
  )
  #qr-group("The programs", w: 47%,
    [`basic [FILE]`], [BASIC, or run a BASIC program. `-m` for programs from old books, `-s` to use serial port A],
    [`bmpview FILE [-s]`], [Show a BMP picture. `-s` fills the screen],
    [`sdplay FILE`], [Play 8-bit sound at 15,700 samples a second. `-half` for half that rate],
    [`joytest [-j]`], [Show the paddles. With `-j`, the joystick],
    [`term [-echo]`], [A terminal on serial port A. #k[ESC] leaves],
    [`plasma`  `tune`], [Moving color; a piece of music],
    [`hello`  `abench`], [Facts about the machine; the cost of sound],
    [`sstv [FILE]`], [On the card. Send a picture as sound. `--mode r36`, `r72` or `m1`, `--loop`],
  )
  #qr-group("Colors", w: 26%,
    [byte], [hue × 32, + 16 for color, + brightness (0 to 15)],
    [hue 0 1 2 3], [Yellow-green, green, blue-green, sky blue],
    [hue 4 5 6 7], [Violet-blue, purple, rose, orange],
    [`00`  `08`  `0f`], [Black, gray, white],
    [`38`  `7a`  `fa`], [Green, sky blue, orange],
  )
  #qr-group("Where things are (hex)", w: 32%,
    [`008000`], [Where programs load],
    [`0da800`], [Page 1 of the picture],
    [`0ed400`], [Page 0. Each row is `140` bytes],
    [`e00000`], [The ROM],
    [`f00006`], [GPIO: the lights. Keep bits 0 and 1 set],
    [`f10000`], [Write here to show page 0],
    [`f10002`], [Write here to show page 1],
  )
  #colbreak()
  #qr-group("BASIC: working on a program", w: 44%,
    [`RUN`  `LIST`  `NEW`], [Run, show, throw away],
    [`SAVE "NAME"`], [Write to a file],
    [`LOAD "NAME"`], [Read it back],
    [#k[Ctrl] + #k[C]  `CONT`], [Stop; carry on],
    [`QUIT`], [Leave BASIC],
  )
  #qr-group("BASIC: statements", w: 44%,
    [`PRINT`  `INPUT`  `GET`], [Show, ask, get one key],
    [`IF` ... `THEN` ... `ELSE`], [Choose],
    [`FOR` ... `TO` ... `NEXT`], [Repeat],
    [`GOTO`  `GOSUB`  `RETURN`], [Jump; call and return],
    [`ON n GOTO`], [Jump by number],
    [`DIM`], [A row of variables],
    [`DATA`  `READ`  `RESTORE`], [A list of values],
    [`DEF FN`], [A function of your own],
    [`RANDOMIZE`  `RND(1)`], [Shuffle; random 0 to 1],
    [`REM`  `STOP`  `END`], [Remark; stop],
  )
  #qr-group("BASIC: pictures (320 by 240)", w: 52%,
    [`CLS c`  `COLOR c`], [Clear; set the color],
    [`HSL(h, c, b)`], [Hue 0 to 7, color 0 or 1, brightness 0 to 15],
    [`RGB(r, g, b)`], [The nearest color to a mix],
    [`PSET x, y, c`], [Set a pixel],
    [`POINT(x, y)`], [Read a pixel],
    [`LINE x1, y1, x2, y2, c`], [A line],
    [`RECT x, y, w, h, c`], [Outline. `FRECT` fills],
    [`CIRCLE x, y, r, c`], [Outline. `FCIRCLE` fills],
    [`GPRINT x, y, t$, c`], [Text on the picture],
    [`PAGE draw, show`], [Choose the pages],
    [`VSYNC`], [Wait for a frame],
    [`SPRITE DEFINE n, x, y, w, h`], [Take a sprite],
    [`SPRITE n, x, y`], [Draw it],
    [`TEXT`], [Back to text],
  )
  #qr-group("BASIC: sound, controllers, time", w: 52%,
    [`BEEP`], [A short tone],
    [`SOUND hertz, ms, vol, voice`], [Queue a note],
    [`PLAY a$, b$, c$`], [Queue music, three voices],
    [`PLAYING(0)`], [True while sound waits],
    [`INKEY$`], [A key, or empty text],
    [`JOY(0)`  `JOY(1)`  `JOY(2)`], [Across, down, fire],
    [`PADDLE(0)`  `PADDLE(1)`], [0 to 255, or -1 for none],
    [`TIMER`  `DATE$`  `TIME$`], [The clock],
  )
]
```
