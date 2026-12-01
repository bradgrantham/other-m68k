# The color chart {ix="colors!chart; hue; grays"}

Each square shows one color with its byte in hex. The first digit of the byte is the row
and the second is the column. Chapter 8 explains how the number is made up.

![The 144 colors. Bytes that begin with 2, 4, 6, 8, a, c or e are the grays of the top row again.](figures/colors.svg){width=100%}

The top row is the sixteen grays, and each row below it is one hue at its sixteen
brightnesses. Along a row the second digit is the brightness, so `7a` is sky blue at
brightness 10, which BASIC writes as `HSL(3, 1, 10)`.

The chart shows what an ideal television would make of each byte. Printed colors and
television colors never match exactly, and one television differs from another, so treat
the chart as a guide and trust your own screen.

Some useful colors:

| Color | Hex | Decimal | In BASIC |
|--------|----|----|--------------|
| Black | `00` | 0 | `HSL(0, 0, 0)` |
| Mid gray | `08` | 8 | `HSL(0, 0, 8)` |
| White | `0f` | 15 | `HSL(0, 0, 15)` |
| Pale yellow | `1f` | 31 | `HSL(0, 1, 15)` |
| Leaf green | `37` | 55 | `HSL(1, 1, 7)` |
| Sea green | `59` | 89 | `HSL(2, 1, 9)` |
| Sky blue | `7a` | 122 | `HSL(3, 1, 10)` |
| The screen's deep blue | `91` | 145 | `HSL(4, 1, 1)` |
| Purple | `b8` | 184 | `HSL(5, 1, 8)` |
| Dark red | `d3` | 211 | `HSL(6, 1, 3)` |
| Rose | `d9` | 217 | `HSL(6, 1, 9)` |
| Brown | `f4` | 244 | `HSL(7, 1, 4)` |
| Orange | `fa` | 250 | `HSL(7, 1, 10)` |
