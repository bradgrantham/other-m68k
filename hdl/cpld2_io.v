// cpld2_io.v -- CPLD2 "I/O + shifter" for the other-m68k board (ATF1508AS, 5 V).
//
// Single clock fclk (posedge; the 28.636 MHz oscillator, 8 x the NTSC colour subcarrier),
// asynchronous active-low reset sysreset_n.  The 3-bit phase counter ph2 is resynchronised
// by LATCH from CPLD1 (high during F3 only), so the edge at which LATCH is sampled high is E4
// and ph2 == n during Fn thereafter.  One bus slot (8 fast clocks) is one subcarrier cycle,
// so ph2 is also the subcarrier phase in steps of 45 degrees.
//
// Register map, bit positions, interrupt levels, the audio step and the burst position come
// from generated/board_params.vh; see docs/architecture.md section 5 and hdl/README.md.
//
// Written to fit the Atmel fitter (docs/atf15xx.md): one clock, GCLR reset, a sentinel
// shifter instead of a bit counter, and a read mux that only carries what the CPU cannot
// shadow.  The control registers INTEN and GPIO are therefore WRITE-ONLY (they read
// as 0); the BIOS keeps shadows.  AUDIO reads back, for the audio input (below).  SDIO reads back the levels of the six card lines.
//
// Video (spec revision 13: no encoder chip).  A pixel byte is H3 S1 L4: hue in bits 7..5,
// saturation in bit 4, luminance in bits 3..0.
// * LUMA[3:0] go to a resistor DAC.  CSYNC_N is composite sync (low = sync), HSYNC xor VSYNC.
// * Chroma is a square wave at the subcarrier frequency whose phase is ph2 + hue, on three
//   pins CHROMA[2:0] through resistors of conductance a, b and a+b (0 = A, 1 = B, 2 = C).
//   Every state has the same mean, so switching the colour on and off does not move the
//   luminance:
//       no colour   A=1  B=1  C=0   (nothing toggles)
//       burst       A=w  B=~w C=w   (amplitude 2a)
//       colour      A=w  B=w  C=w   (amplitude 2a+2b)
//   The burst is hue 0, which costs nothing because a pixel is 0 outside the active line.
//   CPLD1 says when: BURST is high from slot NTSC_BURST_START after the slot where HSYNC
//   begins to the end of the first audio step, except on the lines of vertical sync.
// * GPIO.MONO: no burst and no chroma.  GPIO.HIRES: 640 pixels a line, four bits each,
//   luminance only; the word of a slot is shown as four nibbles, bits 15..12 first.  The
//   burst stays under MONO's control.
//
// The audio periods and the burst window are timed by CPLD1's slot counter (AUDSTEP, BURST):
// this chip has no counter of its own for them, which made room for a second PS/2 port.
//
// PS/2: two ports (A the keyboard, B the mouse) and one receiver; see "PS/2 receiver" below.
// There is no holding register.  PS2DATA reads the receive shifter, and CPLD2 holds the
// keyboard's clock low from the stop bit until PS2DATA is read, which is the protocol's own
// way of making a keyboard wait (docs/rev2-plan.md, "Room in CPLD2").  The host checks parity.
//
// Serial lives in a 68681 DUART on the CPU bus (spec revision 2); CPLD2 only routes the
// DUART's IRQ pin into the interrupt encoder (level 3) and INTSTAT.DUARTIRQ.
// Spec revision 4 (1 MB SRAM, 2x 512Kx8): CPLD1 ran out of pins, so the two upper SRAM
// address lines MA18..MA17 come from here: loaded with the CPU's A19..A18 at E4 (the same
// edge at which CPLD1 loads MA16..MA0 with A17..A1) and with FB_PAGE_HI, the fixed bits
// 19..18 of both framebuffer pages, at E1 for the video fetch.
// Audio is a pulse of variable width (AUDIO register, byte offset 10; board revision 2,
// 2026-11-28; it was an 8-bit rotating pulse-density shifter from spec revision 5).  CPLD1
// holds AUDSTEP high for 256 fast clocks of each audio period (four periods of 57 slots to a
// line).  While it is high the AUDIO register counts up on every clock, so it goes once round
// and holds the written value again; the pin goes high when the count passes 0xFF and low
// when AUDSTEP falls: (value + 1) clocks at the end of the window.  The register is the only
// counter.  A write while it counts would spoil the value; CPLD1 does not let one through.
// Audio input (2026-11-29, spec audio_in): the same register as a single-slope converter.
// With AUDCTL.REC set the pin stays low and the register counts only during a conversion:
// in the audio period that begins with HSYNC, AIN_RAMP (open drain) lets go of the ramp
// capacitor and the register counts until AIN_CMP, the comparator, says the ramp has passed
// the input.  So the register advances once a line by the conversion's count, and the CPU
// reads it once a line and takes the difference.  Three flip-flops: the AUDCTL bit (bit 4,
// because the chip fits with it taken from D3, D4 or D5 and not from the others), the
// comparator synchronised, and `run`, which is also the ramp pin's output enable.
// Spec revision 7: the SD card is on its native 4-bit bus.  SDIO holds six open-drain
// drivers (DAT3, CLK, CMD, DAT0, DAT1, DAT2: 0 drives the pin low, 1 releases it to the
// board's 3.3 V pull-up) and a read of SDIO returns the pin LEVELS in the same bit
// positions, so the CPU sees the card's responses on CMD and its data on DAT3..0.
`timescale 1ns/1ps

module cpld2_io #(
    parameter SYNC_ACTIVE_LOW = 1     // polarity of the hsync/vsync pins (must match CPLD1)
) (
    input  wire        fclk,
    input  wire        sysreset_n,
    // CPU-side control (A1..A3 straight from the CPU, IOCS from CPLD1)
    input  wire [3:1]  a,
    input  wire        iocs_n,
    input  wire        rw,
    // from CPLD1
    input  wire        latch,
    input  wire        de,
    input  wire        hsync,
    input  wire        vsync,
    input  wire        audstep,       // high while the audio register counts (256 fast clocks a period)
    input  wire        burst_in,      // high in the slots of the colour burst
    // SRAM-side data bus
    inout  wire [15:0] d,
    // 68000 interrupt priority
    output reg  [2:0]  ipl_n,
    // video: luminance DAC, three chroma pins (see the head of the file), composite sync (low = sync)
    output wire [3:0]  luma,
    output reg  [2:0]  chroma,
    output reg         csync_n,
    // SD card, native 4-bit bus, all lines open drain (bit-banged through SDIO)
    inout  wire        sd_dat3,
    inout  wire        sd_clk,
    inout  wire        sd_cmd,
    inout  wire        sd_dat0,
    inout  wire        sd_dat1,
    inout  wire        sd_dat2,
    // PS/2 (open drain): port A, the keyboard, and port B, the mouse
    inout  wire        ps2_clk,
    inout  wire        ps2_dat,
    inout  wire        ps2b_clk,
    inout  wire        ps2b_dat,
    // 68681 DUART interrupt request (open drain, active low)
    input  wire        duart_irq_n,
    // misc
    output wire        audio,
    // audio input: the comparator's output (1 = the ramp has passed the input) and the ramp
    // capacitor's pin (open drain: low except while a conversion runs)
    input  wire        ain_cmp,
    inout  wire        ain_ramp,
    output wire [1:0]  led,
    input  wire        nmibtn,        // 1 = pressed
    // upper SRAM address bits (spec rev 4): CPU A19..A18 in the CPU half of a slot,
    // FB_PAGE_HI during the video fetch
    input  wire        a18,
    input  wire        a19,
    output reg         ma17,
    output reg         ma18
);

`ifdef BOARD_PARAMS_VH
`undef BOARD_PARAMS_VH
`endif
`include "board_params.vh"

// ---------------------------------------------------------------- phase and pixel path
reg [2:0] ph2;
reg [7:0] pix;                          // lores: the pixel shown; hires: {next nibble, nibble shown}
reg [7:0] lo;
assign luma = pix[3:0];


wire e0 = (ph2 == 3'd7);               // the coming edge is E0

// ---------------------------------------------------------------- bus interface
wire        sel_intstat = (a[3:1] == IO_INTSTAT_OFF[2:0]);
wire        sel_inten   = (a[3:1] == IO_INTEN_OFF[2:0]);
wire        sel_sdio    = (a[3:1] == IO_SDIO_OFF[2:0]);
wire        sel_gpio    = (a[3:1] == IO_GPIO_OFF[2:0]);
wire        sel_ps2data = (a[3:1] == IO_PS2DATA_OFF[2:0]);
wire        sel_id      = (a[3:1] == IO_ID_OFF[2:0]);
wire        sel_audio   = (a[3:1] == IO_AUDIO_OFF[2:0]);
wire        sel_audctl  = (a[3:1] == IO_AUDCTL_OFF[2:0]);

wire        io_rd  = ~iocs_n &  rw;        // CPLD2 drives D while this is true (F5..F7)
wire        wr_en  = e0 & ~iocs_n & ~rw;   // capture write data at E0
wire        rd_end = e0 & ~iocs_n &  rw;   // read side effects at E0

// ---------------------------------------------------------------- registers
reg [3:0]  inten;
reg [5:0]  sdio;                        // DAT3, CLK, CMD, DAT0, DAT1, DAT2 drive bits (1 = released)
reg [7:0]  gpio;                        // PS2CLK, PS2DAT, MONO, LED0, LED1, HIRES, PS2SEL, PS2INH
reg [7:0]  aud_sh;                      // AUDIO register, and the pulse-width counter
reg        aud_pin;
reg        rec;                         // AUDCTL.REC: the AUDIO register records
reg        cmp_s;                       // AIN_CMP, synchronised
reg        run;                         // a conversion is running: the ramp is released and the register counts
reg        f_ps2err;
reg        f_vblank, f_hsync, f_ps2rdy;
reg        dirq_s;                      // DUART IRQ, synchronised, positive logic

// sync inputs (positive logic inside)
wire hs = SYNC_ACTIVE_LOW ? ~hsync : hsync;
wire vs = SYNC_ACTIVE_LOW ? ~vsync : vsync;
reg  hs_q, vs_q;
wire hs_rise = hs & ~hs_q;
wire vs_rise = vs & ~vs_q;
reg  nmi_s;

// pin drivers.  Open-drain pins: the flop that holds the bit also drives the pin
// (value 0) and its complement is the output enable, so pin and register share a cell.
assign sd_dat3 = sdio[SDIO_DAT3_BIT] ? 1'bz : 1'b0;
assign sd_clk  = sdio[SDIO_CLK_BIT]  ? 1'bz : 1'b0;
assign sd_cmd  = sdio[SDIO_CMD_BIT]  ? 1'bz : 1'b0;
assign sd_dat0 = sdio[SDIO_DAT0_BIT] ? 1'bz : 1'b0;
assign sd_dat1 = sdio[SDIO_DAT1_BIT] ? 1'bz : 1'b0;
assign sd_dat2 = sdio[SDIO_DAT2_BIT] ? 1'bz : 1'b0;
// The two PS/2 ports.  GPIO.PS2CLK and PS2DAT drive the port GPIO.PS2SEL selects; the other
// port's data line is released, and its clock is held low while GPIO.PS2INH is set.  Both
// clocks are held low while a received byte waits to be read.  rel_a and rel_b ("clock
// released") are flip-flops, so each pin's enable is one literal and the lines do not glitch.
wire       psel = gpio[GPIO_PS2SEL_BIT];
reg        rel_a, rel_b;
assign ps2_clk  = rel_a ? 1'bz : rel_a;
assign ps2b_clk = rel_b ? 1'bz : rel_b;
assign ps2_dat  = (gpio[GPIO_PS2DAT_BIT] |  psel) ? 1'bz : 1'b0;
assign ps2b_dat = (gpio[GPIO_PS2DAT_BIT] | ~psel) ? 1'bz : 1'b0;
assign audio   = aud_pin;
assign ain_ramp = run ? 1'bz : run;     // as the PS/2 clocks: the flop is the pin's value and its enable
assign led     = {gpio[GPIO_LED1_BIT], gpio[GPIO_LED0_BIT]};

// ---------------------------------------------------------------- chroma
wire       mono  = gpio[GPIO_MONO_BIT];
wire       hires = gpio[GPIO_HIRES_BIT];
wire [2:0] cphase   = ph2 + pix[7:5];                      // subcarrier phase + hue
wire       cwave    = cphase[2];
wire       burst    = burst_in & ~mono;                    // CPLD1 keeps it off the lines of vertical sync
wire       colour   = pix[4] & ~hires & ~mono;             // pix is 0 outside the active line

// ---------------------------------------------------------------- read mux
reg [15:0] rd_data;
always @* begin
    rd_data = 16'h0000;
    case (1'b1)
    sel_intstat: begin
        rd_data[INTSTAT_VBLANK_BIT]    = f_vblank;
        rd_data[INTSTAT_HSYNC_BIT]     = f_hsync;
        rd_data[INTSTAT_PS2RDY_BIT]    = f_ps2rdy;
        rd_data[INTSTAT_DUARTIRQ_BIT]  = dirq_s;
        rd_data[INTSTAT_PS2ERR_BIT]    = f_ps2err;
        rd_data[INTSTAT_NMIBTN_BIT]    = nmibtn;
        rd_data[INTSTAT_PS2PORT_BIT]   = ps2_port;
        rd_data[INTSTAT_PS2CLK_BIT]    = psel ? ps2b_clk : ps2_clk;      // the selected port's lines
        rd_data[INTSTAT_PS2DAT_BIT]    = psel ? ps2b_dat : ps2_dat;
        rd_data[INTSTAT_VSYNCPIN_BIT]  = vs;
        rd_data[INTSTAT_DEPIN_BIT]     = de;
        rd_data[INTSTAT_HSYNCPIN_BIT]  = hs;
    end
    sel_ps2data: rd_data[8:0] = ps2_sh[9:1];           // PS2DATA.PARITY (bit 8) and PS2DATA.DATA
    sel_sdio: begin                                // card line levels, same bits as the drivers
        rd_data[SDIO_DAT3_BIT] = sd_dat3;
        rd_data[SDIO_CLK_BIT]  = sd_clk;
        rd_data[SDIO_CMD_BIT]  = sd_cmd;
        rd_data[SDIO_DAT0_BIT] = sd_dat0;
        rd_data[SDIO_DAT1_BIT] = sd_dat1;
        rd_data[SDIO_DAT2_BIT] = sd_dat2;
    end
    sel_id:      rd_data = ID_VALUE;
    sel_audio:   rd_data[7:0] = aud_sh;
    default:     rd_data = 16'h0000;
    endcase
end
assign d = io_rd ? rd_data : 16'bz;

// ---------------------------------------------------------------- PS/2 receiver
// 10-bit shifter loaded with a sentinel in bit 9 when the start bit is seen; data and
// parity shift in from the top, so the sentinel reaching bit 0 marks the stop-bit edge
// and the byte is then in bits 8..1 (bit 9 is the parity bit).  Parity is not checked here
// (glue revision 3 on): PS2DATA shows the parity bit beside the byte and the host checks it.
// PS2ERR is the stop bit alone.
//
// One receiver serves both ports.  While it is idle ps2_port follows port A's clock line: 1
// (port B) while that line is high, 0 once it falls (and 0 throughout while the host holds
// port B quiet with PS2INH, so that a byte the host sends to port A is clocked through the
// receiver whole, as with one port, and one it sends to port B is not seen at all).  The receiver's clock and data are those
// of ps2_port, so whichever port's clock falls first is the one received, and a frame or a
// waiting byte freezes ps2_port (INTSTAT.PS2PORT).  A device that starts a frame while the
// other port's is in progress is not heard; it is stopped by the hold that follows that
// frame (both clocks low until PS2DATA is read), which comes before its own eleventh clock,
// and the protocol has it send the byte again.
reg        ps2c_s1, ps2c_s2;            // synchroniser
reg        ps2c_q;
wire       ps2_edge = ps2c_q & ~ps2c_s2;         // falling edge of the synchronised clock
reg        ps2_busy;
reg        ps2_port;                    // 0 = port A, 1 = port B
reg [9:0]  ps2_sh;
reg [1:0]  ps2_wd;                      // HSYNC periods since the last PS/2 clock edge
reg        ps2_dat_s;                   // the data line of ps2_port, registered (stable around the clock edge)
localparam [9:0] PS2_SENTINEL = 10'b10_0000_0000;

// ---------------------------------------------------------------- IPL encoder
function [2:0] max3;
    input [2:0] x, y;
    begin max3 = (x > y) ? x : y; end
endfunction
wire [2:0] l_vb  = (f_vblank & inten[INTEN_VBLANK_BIT]) ? IRQ_VBLANK_LEVEL : 3'd0;
wire [2:0] l_hs  = (f_hsync  & inten[INTEN_HSYNC_BIT])  ? IRQ_HSYNC_LEVEL  : 3'd0;
wire [2:0] l_ps2 = (f_ps2rdy & inten[INTEN_PS2_BIT])    ? IRQ_PS2_LEVEL    : 3'd0;
wire [2:0] l_du  = (dirq_s   & inten[INTEN_DUART_BIT])  ? IRQ_DUART_LEVEL  : 3'd0;
wire [2:0] l_nmi = nmi_s ? IRQ_NMI_LEVEL : 3'd0;
wire [2:0] level = max3(l_nmi, max3(max3(l_vb, l_hs), max3(l_ps2, l_du)));

// ---------------------------------------------------------------- the one process
always @(posedge fclk or negedge sysreset_n) begin
    if (!sysreset_n) begin
        ph2      <= 3'd0;
        pix      <= 8'd0;
        lo       <= 8'd0;
        inten    <= 4'd0;
        sdio     <= 6'h3F;              // SDIO reset 0x003F: every card line released
        gpio     <= 8'b00000011;        // GPIO reset 0x0003: PS/2 released, colour, 320 wide, port A selected
        aud_sh   <= 8'd0; aud_pin <= 1'b0;
        rec      <= 1'b0; cmp_s <= 1'b0; run <= 1'b0;
        chroma   <= 3'b011; csync_n <= 1'b1;
        f_ps2err <= 1'b0;
        f_vblank <= 1'b0; f_hsync <= 1'b0; f_ps2rdy <= 1'b0; dirq_s <= 1'b0;
        hs_q     <= 1'b0; vs_q <= 1'b0; nmi_s <= 1'b0;
        ipl_n    <= 3'b111;
        ps2c_s1  <= 1'b1; ps2c_s2 <= 1'b1; ps2c_q <= 1'b1;
        ps2_busy <= 1'b0; ps2_sh <= 10'd0; ps2_wd <= 2'd0;
        ps2_port <= 1'b1; ps2_dat_s <= 1'b1; rel_a <= 1'b1; rel_b <= 1'b1;
        {ma18, ma17} <= FB_PAGE_HI;
    end else begin
        // -------- phase counter, synchronised by LATCH
        if (latch) ph2 <= 3'd4; else ph2 <= ph2 + 3'd1;

        // -------- upper SRAM address: E4 (LATCH high) loads the CPU's A19..A18 for the
        // CPU half, E1 loads the framebuffer page bits for the video fetch (same edges as
        // CPLD1's MA16..MA0, both CPLDs on fclk)
        if (latch)                {ma18, ma17} <= {a19, a18};
        else if (ph2 == 3'd0)     {ma18, ma17} <= FB_PAGE_HI;

        // -------- pixel path: E4 captures the word (zero outside DE), E0 emits the low pixel
        // hires: E4 captures the word, and it moves up one nibble at E6, E0 and E2
        if (latch) begin
            pix <= ~de ? 8'd0 : hires ? {d[11:8], d[15:12]} : d[15:8];
            lo  <= de ? d[7:0]  : 8'd0;
        end else if (hires) begin
            if (ph2[0]) begin
                pix <= {lo[7:4], pix[7:4]};
                lo  <= {lo[3:0], 4'd0};
            end
        end else if (e0) begin
            pix <= lo;
        end

        // -------- chroma and sync pins (registered: one fast clock behind the luminance,
        // the burst and the colour alike, so the hue is not affected)
        chroma[0] <= ~(burst | colour) | cwave;
        chroma[1] <= ~(burst | colour) | (cwave ^ burst);
        chroma[2] <=  (burst | colour) & cwave;
        csync_n   <= ~(hs ^ vs);

        // -------- input synchronisers / edge detectors
        hs_q    <= hs;
        vs_q    <= vs;
        nmi_s   <= nmibtn;
        dirq_s  <= ~duart_irq_n;
        ps2c_s1 <= ps2_port ? ps2b_clk : ps2_clk;
        ps2_dat_s <= ps2_port ? ps2b_dat : ps2_dat;
        if (!ps2_busy & !f_ps2rdy)             // idle: B unless A's clock is low or the host holds B quiet
            ps2_port <= ps2_clk & ~(gpio[GPIO_PS2INH_BIT] & ~psel);
        rel_a <= ~f_ps2rdy & (psel ? ~gpio[GPIO_PS2INH_BIT] : gpio[GPIO_PS2CLK_BIT]);
        rel_b <= ~f_ps2rdy & (psel ? gpio[GPIO_PS2CLK_BIT] : ~gpio[GPIO_PS2INH_BIT]);
        ps2c_s2 <= ps2c_s1;
        ps2c_q  <= ps2c_s2;

        // -------- register writes (data captured at E0 of a serviced I/O write)
        if (wr_en) begin
            if (sel_intstat) begin                     // W1C bits
                if (d[INTSTAT_VBLANK_BIT])   f_vblank   <= 1'b0;
                if (d[INTSTAT_HSYNC_BIT])    f_hsync    <= 1'b0;
                if (d[INTSTAT_PS2ERR_BIT])   f_ps2err   <= 1'b0;
            end
            if (sel_inten)  inten   <= d[3:0];
            if (sel_sdio)   sdio    <= d[5:0];
            if (sel_gpio)   gpio    <= d[7:0];
            if (sel_audctl) rec     <= d[AUDCTL_REC_BIT];
            if (sel_audio)  aud_sh  <= d[7:0];
        end
        // -------- read side effects
        if (rd_end & sel_ps2data) f_ps2rdy <= 1'b0;

        // -------- interrupt flags (set wins over clear)
        if (vs_rise) f_vblank <= 1'b1;
        if (hs_rise) f_hsync  <= 1'b1;

        // -------- audio pulse: the register counts through all 256 values while AUDSTEP is
        // high, and the pin is high from the count's wrap to the end of AUDSTEP, which is
        // (value + 1) clocks.  CPLD1 keeps writes out of this time, so the two never meet.
        // Recording (AUDCTL.REC): the pin stays low.  HSYNC and AUDSTEP rise on the same
        // clock (CPLD1 begins a count in the slot where HSYNC begins), so hs_rise marks the
        // first clock of that count: `run` goes high on the next and stays until the
        // comparator has been seen high or the count ends, and the register counts while it is.
        cmp_s <= ain_cmp;
        run   <= rec & audstep & ~cmp_s & (run | hs_rise);
        if (audstep & (~rec | run)) aud_sh <= aud_sh + 8'd1;
        if (!audstep | rec)       aud_pin <= 1'b0;
        else if (aud_sh == 8'hFF) aud_pin <= 1'b1;
        ipl_n <= ~level;

        // -------- PS/2 receiver
        if (ps2_edge) begin
            ps2_wd <= 2'd0;
            if (!ps2_busy) begin                       // start bit must be 0
                if (!ps2_dat_s) begin
                    ps2_busy <= 1'b1;
                    ps2_sh   <= PS2_SENTINEL;
                end
            end else if (ps2_sh[0]) begin              // stop bit: frame complete
                ps2_busy <= 1'b0;
                f_ps2rdy <= 1'b1;
                f_ps2err <= ~ps2_dat_s;                // the stop bit must be 1
            end else begin                             // data bits 1..8 (LSB first), parity
                ps2_sh  <= {ps2_dat_s, ps2_sh[9:1]};
            end
        end else if (hs_rise & ps2_busy) begin         // watchdog: ~3 HSYNC periods idle
            if (&ps2_wd) ps2_busy <= 1'b0;
            else ps2_wd <= ps2_wd + 2'd1;
        end

    end
end

endmodule

// ---- pin block (written by pins.py from a fitter run; see hdl/README.md) ----
//PIN: CHIP "cpld2_io" ASSIGNED TO AN PLCC84
//PIN: sysreset_n     : 1
//PIN: a19            : 2
//PIN: D_13           : 4
//PIN: D_15           : 5
//PIN: D_11           : 6
//PIN: D_12           : 8
//PIN: rw             : 9
//PIN: A_0            : 10
//PIN: A_1            : 11
//PIN: A_2            : 12
//PIN: led_1          : 15
//PIN: led_0          : 16
//PIN: sd_dat0        : 17
//PIN: audstep        : 18
//PIN: hsync          : 20
//PIN: de             : 21
//PIN: iocs_n         : 22
//PIN: D_0            : 24
//PIN: sd_dat1        : 25
//PIN: sd_clk         : 27
//PIN: sd_cmd         : 28
//PIN: sd_dat2        : 29
//PIN: D_7            : 30
//PIN: sd_dat3        : 31
//PIN: luma_1         : 33
//PIN: luma_0         : 34
//PIN: luma_2         : 35
//PIN: luma_3         : 36
//PIN: ps2_clk        : 37
//PIN: nmibtn         : 39
//PIN: vsync          : 40
//PIN: LATCH          : 41
//PIN: a18            : 44
//PIN: ain_cmp        : 45
//PIN: D_14           : 46
//PIN: D_10           : 48
//PIN: D_4            : 49
//PIN: ipl_n_0        : 50
//PIN: D_1            : 51
//PIN: D_2            : 52
//PIN: D_8            : 54
//PIN: D_6            : 55
//PIN: D_9            : 56
//PIN: ma18           : 57
//PIN: ma17           : 58
//PIN: D_5            : 60
//PIN: D_3            : 61
//PIN: ipl_n_1        : 63
//PIN: chroma_2       : 64
//PIN: csync_n        : 65
//PIN: ipl_n_2        : 67
//PIN: chroma_1       : 68
//PIN: chroma_0       : 69
//PIN: audio          : 70
//PIN: burst_in       : 73
//PIN: duart_irq_n    : 74
//PIN: ain_ramp       : 77
//PIN: ps2b_clk       : 79
//PIN: ps2_dat        : 80
//PIN: ps2b_dat       : 81
//PIN: fclk           : 83
// ---- end pin block ----
