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
// shadow.  The control registers INTEN, GPIO and AUDIO are therefore WRITE-ONLY (they read
// as 0); the BIOS keeps shadows.  SDIO reads back the levels of the six card lines.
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
//   It is on from slot NTSC_BURST_START to the end of the first audio step after the leading
//   edge of HSYNC (the audio counter already counts slots from that edge), except during
//   VSYNC.
// * GPIO.MONO: no burst and no chroma.  GPIO.HIRES: 640 pixels a line, four bits each,
//   luminance only; the word of a slot is shown as four nibbles, bits 15..12 first.  The
//   burst stays under MONO's control.
//
// PS/2: there is no holding register.  PS2DATA reads the receive shifter, and CPLD2 holds the
// keyboard's clock low from the stop bit until PS2DATA is read, which is the protocol's own
// way of making a keyboard wait (docs/rev2-plan.md, "Room in CPLD2").  The host checks parity.
//
// Serial lives in a 68681 DUART on the CPU bus (spec revision 2); CPLD2 only routes the
// DUART's IRQ pin into the interrupt encoder (level 3) and INTSTAT.DUARTIRQ.
// Spec revision 4 (1 MB SRAM, 2x 512Kx8): CPLD1 ran out of pins, so the two upper SRAM
// address lines MA18..MA17 come from here: loaded with the CPU's A19..A18 at E4 (the same
// edge at which CPLD1 loads MA16..MA0 with A17..A1) and with FB_PAGE_HI, the fixed bits
// 19..18 of both framebuffer pages, at E1 for the video fetch.
// Spec revision 5: audio is an 8-bit rotating PDM shifter (AUDIO register, byte offset 10).
// Bit 7 drives the pin; the register rotates left at the leading edge of HSYNC and then every
// AUDIO_PDM_STEP_SLOTS bus slots, so a line carries the 8 bits MSB first (seven steps of 29
// slots and one of 25 in a 228-slot line) and a line without a write repeats the byte.  A
// write loads the register at once and wins over a coincident rotate.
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
    // PS/2 (open drain)
    inout  wire        ps2_clk,
    inout  wire        ps2_dat,
    // 68681 DUART interrupt request (open drain, active low)
    input  wire        duart_irq_n,
    // misc
    output wire        audio,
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

localparam [4:0] AUD_STEP    = AUDIO_PDM_STEP_SLOTS;   // slots per audio step (the eighth step is cut by HSYNC)
localparam [4:0] BURST_FIRST = NTSC_BURST_START;       // the burst starts this many subcarrier cycles after the sync edge

wire e0 = (ph2 == 3'd7);               // the coming edge is E0

// ---------------------------------------------------------------- bus interface
wire        sel_intstat = (a[3:1] == IO_INTSTAT_OFF[2:0]);
wire        sel_inten   = (a[3:1] == IO_INTEN_OFF[2:0]);
wire        sel_sdio    = (a[3:1] == IO_SDIO_OFF[2:0]);
wire        sel_gpio    = (a[3:1] == IO_GPIO_OFF[2:0]);
wire        sel_ps2data = (a[3:1] == IO_PS2DATA_OFF[2:0]);
wire        sel_id      = (a[3:1] == IO_ID_OFF[2:0]);
wire        sel_audio   = (a[3:1] == IO_AUDIO_OFF[2:0]);

wire        io_rd  = ~iocs_n &  rw;        // CPLD2 drives D while this is true (F5..F7)
wire        wr_en  = e0 & ~iocs_n & ~rw;   // capture write data at E0
wire        rd_end = e0 & ~iocs_n &  rw;   // read side effects at E0

// ---------------------------------------------------------------- registers
reg [3:0]  inten;
reg [5:0]  sdio;                        // DAT3, CLK, CMD, DAT0, DAT1, DAT2 drive bits (1 = released)
reg [5:0]  gpio;                        // PS2CLK, PS2DAT, MONO, LED0, LED1, HIRES
reg [7:0]  aud_sh;                      // PDM shifter; bit 7 is the pin
reg [4:0]  aud_cnt;                     // bus slots since the last rotate
reg        aud_first;                   // the first step of the line (the burst is in it)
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
assign ps2_clk = (gpio[GPIO_PS2CLK_BIT] & ~f_ps2rdy) ? 1'bz : 1'b0;   // held low while a byte waits
assign ps2_dat = gpio[GPIO_PS2DAT_BIT] ? 1'bz : gpio[GPIO_PS2DAT_BIT];
assign audio   = aud_sh[7];
assign led     = {gpio[GPIO_LED1_BIT], gpio[GPIO_LED0_BIT]};

// ---------------------------------------------------------------- chroma
wire       mono  = gpio[GPIO_MONO_BIT];
wire       hires = gpio[GPIO_HIRES_BIT];
wire [2:0] cphase   = ph2 + pix[7:5];                      // subcarrier phase + hue
wire       cwave    = cphase[2];
wire       burst    = aud_first & (aud_cnt >= BURST_FIRST) & ~vs & ~mono;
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
        rd_data[INTSTAT_PS2CLK_BIT]    = ps2_clk;
        rd_data[INTSTAT_PS2DAT_BIT]    = ps2_dat;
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
reg        ps2c_s1, ps2c_s2;            // synchroniser
reg        ps2c_q;
wire       ps2_edge = ps2c_q & ~ps2c_s2;         // falling edge of the synchronised clock
reg        ps2_busy;
reg [9:0]  ps2_sh;
reg [1:0]  ps2_wd;                      // HSYNC periods since the last PS/2 clock edge
wire       ps2_dat_s = ps2_dat;         // data is stable around the clock edge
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
        gpio     <= 6'b000011;          // GPIO reset 0x0003: PS/2 released, colour, 320 wide
        aud_sh   <= 8'd0; aud_cnt <= 5'd0; aud_first <= 1'b0;
        chroma   <= 3'b011; csync_n <= 1'b1;
        f_ps2err <= 1'b0;
        f_vblank <= 1'b0; f_hsync <= 1'b0; f_ps2rdy <= 1'b0; dirq_s <= 1'b0;
        hs_q     <= 1'b0; vs_q <= 1'b0; nmi_s <= 1'b0;
        ipl_n    <= 3'b111;
        ps2c_s1  <= 1'b1; ps2c_s2 <= 1'b1; ps2c_q <= 1'b1;
        ps2_busy <= 1'b0; ps2_sh <= 10'd0; ps2_wd <= 2'd0;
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
        ps2c_s1 <= ps2_clk;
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
            if (sel_gpio)   gpio    <= d[5:0];
            if (sel_audio)  aud_sh  <= d[7:0];
        end
        // -------- read side effects
        if (rd_end & sel_ps2data) f_ps2rdy <= 1'b0;

        // -------- interrupt flags (set wins over clear)
        if (vs_rise) f_vblank <= 1'b1;
        if (hs_rise) f_hsync  <= 1'b1;

        // -------- PDM audio: rotate at the HSYNC leading edge and every AUD_STEP slots after it
        // (8 bits per line, MSB first); a write in the same clock wins (it is above)
        if (hs_rise) begin
            aud_cnt <= 5'd0; aud_first <= 1'b1;
            if (!(wr_en & sel_audio)) aud_sh <= {aud_sh[6:0], aud_sh[7]};
        end else if (e0) begin
            if (aud_cnt == AUD_STEP - 5'd1) begin
                aud_cnt <= 5'd0; aud_first <= 1'b0;
                if (!(wr_en & sel_audio)) aud_sh <= {aud_sh[6:0], aud_sh[7]};
            end else aud_cnt <= aud_cnt + 5'd1;
        end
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
//PIN: audio          : 4
//PIN: D_15           : 5
//PIN: D_11           : 6
//PIN: D_12           : 8
//PIN: D_8            : 9
//PIN: vsync          : 11
//PIN: de             : 12
//PIN: D_13           : 15
//PIN: csync_n        : 16
//PIN: D_10           : 17
//PIN: sd_clk         : 18
//PIN: sd_dat1        : 20
//PIN: sd_cmd         : 21
//PIN: sd_dat3        : 22
//PIN: chroma_1       : 24
//PIN: A_2            : 25
//PIN: chroma_0       : 27
//PIN: sd_dat0        : 28
//PIN: ps2_dat        : 29
//PIN: sd_dat2        : 30
//PIN: chroma_2       : 31
//PIN: ipl_n_0        : 33
//PIN: ipl_n_1        : 34
//PIN: D_1            : 35
//PIN: D_0            : 36
//PIN: D_2            : 37
//PIN: led_0          : 39
//PIN: led_1          : 40
//PIN: ipl_n_2        : 41
//PIN: A_1            : 44
//PIN: A_0            : 45
//PIN: iocs_n         : 46
//PIN: rw             : 48
//PIN: luma_2         : 49
//PIN: luma_3         : 50
//PIN: luma_0         : 51
//PIN: luma_1         : 52
//PIN: a19            : 54
//PIN: D_14           : 55
//PIN: D_7            : 56
//PIN: ma17           : 57
//PIN: ma18           : 58
//PIN: D_3            : 60
//PIN: D_5            : 61
//PIN: LATCH          : 63
//PIN: hsync          : 64
//PIN: a18            : 65
//PIN: duart_irq_n    : 67
//PIN: D_6            : 68
//PIN: D_9            : 69
//PIN: D_4            : 70
//PIN: nmibtn         : 77
//PIN: ps2_clk        : 81
//PIN: fclk           : 83
// ---- end pin block ----
