// tb_video.v -- checks cpld2_io.v by itself (no CPU, no CPLD1), on every fast clock: the
// luminance pins in both widths and the PIXHI pins beside them, the chroma pins against hue
// and saturation, the burst window, composite sync, the audio pulse, and the hold of the
// link's clock.  The line has the spec's
// horizontal timing; the frame is ten lines, eight of them active, to keep the run short
// (tb_system.v has the real frame).  Run by `make -C hdl sim` after tb_system.
`timescale 1ns/1ps

module tb_video;
`ifdef BOARD_PARAMS_VH
`undef BOARD_PARAMS_VH
`endif
`include "board_params.vh"

localparam SLOTS = NTSC_H_TOTAL, ACTIVE = NTSC_H_ACTIVE, HS0 = NTSC_H_SYNC_START, HSW = NTSC_H_SYNC_END - NTSC_H_SYNC_START;
localparam BURST0 = NTSC_BURST_START, BURST1 = NTSC_BURST_START + NTSC_BURST_SLOTS, BURST_CYCLES = NTSC_BURST_SLOTS;
localparam LINES = 10, VACT = 8, VSLINE = 8;

reg clk = 0;
always #(0.5e9 / OSC_HZ) clk = ~clk;      // the board's oscillator

reg        rst_n = 0;
reg  [2:0] ph = 0;                       // the same count as the chip's ph2
integer    slot = 0, line = 0, frame = 0;
reg        de = 0, hs = 0, vs = 0;
wire       latch = (ph == 3'd3);

reg [15:0] fb [0:VACT*ACTIVE-1];         // the "frame buffer": one word per active slot
reg        io_drive = 0;
reg [15:0] io_d = 0;
reg  [3:1] a = 0;
reg        iocs_n = 1, rw = 1;
wire       vid_drive = (ph >= 3'd1 && ph <= 3'd3) & ~io_drive;
wire [15:0] d = io_drive ? io_d : vid_drive ? fb[(line % VACT)*ACTIVE + (slot % ACTIVE)] : 16'bz;

reg        rp_clk_low = 0, rp_dat_low = 0;     // the RP2354B's end of the link
wire       link_clk, link_dat;
pullup(link_clk); pullup(link_dat);
assign link_clk = rp_clk_low ? 1'b0 : 1'bz;
assign link_dat = rp_dat_low ? 1'b0 : 1'bz;

wire [3:0] luma;
wire [3:0] pixhi;
wire [2:0] chroma;
wire       csync_n, audio;
wire [2:0] ipl_n;
wire [1:0] led;
wire       ma17, ma18;
wire       sd3, sdc, sdm, sd0, sd1, sd2;
// what CPLD1 sends: AUDSTEP for the first AUDIO_PWM_COUNT_SLOTS slots of each audio period,
// BURST from BURST0 to BURST1 slots after the slot where HSYNC begins, not on the VSYNC line
wire [31:0] since_hs = (slot + SLOTS - HS0) % SLOTS;
wire [31:0] in_period = (slot + SLOTS - AUDIO_PWM_FIRST_SLOT) % AUDIO_PWM_PERIOD_SLOTS;
wire       audstep = in_period < AUDIO_PWM_COUNT_SLOTS;
wire       burst_in = (since_hs >= BURST0) && (since_hs < BURST1) && !vs;
pullup(sd3); pullup(sdc); pullup(sdm); pullup(sd0); pullup(sd1); pullup(sd2);

cpld2_io dut (
    .fclk(clk), .sysreset_n(rst_n), .a(a), .iocs_n(iocs_n), .rw(rw),
    .latch(latch), .de(de), .hsync(~hs), .vsync(~vs), .audstep(audstep), .burst_in(burst_in), .d(d), .ipl_n(ipl_n),
    .luma(luma), .pixhi(pixhi), .chroma(chroma), .csync_n(csync_n),
    .sd_dat3(sd3), .sd_clk(sdc), .sd_cmd(sdm), .sd_dat0(sd0), .sd_dat1(sd1), .sd_dat2(sd2),
    .link_clk(link_clk), .link_dat(link_dat), .duart_irq_n(1'b1),
    .audio(audio), .ain_cmp(1'b0), .ain_ramp(), .led(led), .nmibtn(1'b0),
    .a18(1'b0), .a19(1'b0), .ma17(ma17), .ma18(ma18));

integer errors = 0;
task fail; input [8*80-1:0] msg; begin
    errors = errors + 1;
    if (errors < 20) $display("FAIL line %0d slot %0d ph %0d: %0s", line, slot, ph, msg);
end endtask

// ---------------------------------------------------------------- line timing
always @(posedge clk) if (rst_n) begin
    ph <= ph + 3'd1;
    if (ph == 3'd7) begin
        if (slot == SLOTS-1) begin
            slot <= 0;
            if (line == LINES-1) begin line <= 0; frame <= frame + 1; end else line <= line + 1;
            de <= ((line == LINES-1 ? 0 : line + 1) < VACT);
        end else begin
            slot <= slot + 1;
            if (slot + 1 == ACTIVE) de <= 0;
        end
        hs <= (slot + 1 >= HS0 && slot + 1 < HS0 + HSW);
        if (slot + 1 == HS0) vs <= (line == VSLINE);
    end
end

// ---------------------------------------------------------------- what the pins should do
reg        mono_tb = 0, hires_tb = 0;    // what the test last wrote to GPIO
reg  [7:0] ppix;  reg [2:0] pph;  reg pburst, phs, pvs;
always @(posedge clk) begin
    ppix <= dut.pix; pph <= dut.ph2; phs <= hs; pvs <= vs;
    pburst <= (slot >= HS0 + BURST0 && slot < HS0 + BURST1) && !vs && !mono_tb;
end
wire       xw   = ((pph + ppix[7:5]) & 3'd4) != 0;
wire       xcol = ppix[4] & ~hires_tb & ~mono_tb;
wire       xon  = pburst | xcol;
wire [2:0] xchroma = {xon & xw, ~xon | (xw ^ pburst), ~xon | xw};
reg        checking = 0;
integer    n_pixhi = 0, n_pixhi_wide = 0;  // clocks on which PIXHI was checked and was not 0
integer    burst_edges = 0;              // rising edges of chroma[2] outside the active line
integer    burst_rise_ph = -1, col_rise_ph = -1;
reg        c2_q = 0;
// conductances a = b = 1, c = 2: the mean of the chroma pins must be 2 in every state
integer    csum = 0, cn = 0;
always @(negedge clk) if (checking) begin
    if (chroma !== xchroma)            fail("chroma pins");
    if (csync_n !== ~(phs ^ pvs))      fail("composite sync");
    if (ph != dut.ph2)                 fail("phase mirror");
    c2_q <= chroma[2];
    if (chroma[2] & ~c2_q) begin
        if (slot >= ACTIVE + 2) begin burst_edges = burst_edges + 1; burst_rise_ph = ph; end
        else if (slot > 8 && col_rise_ph < 0) col_rise_ph = ph;
    end
    csum = csum + chroma[0] + chroma[1] + 2*chroma[2]; cn = cn + 1;
    // luminance: the word of slot s is on the pins from F4 of slot s to F3 of slot s+1
    if (line < VACT && slot >= 1 && slot < ACTIVE) begin : lum
        reg [15:0] w;
        w = fb[line*ACTIVE + (ph >= 4 ? slot : slot - 1)];
        if (!hires_tb) begin
            if (luma !== (ph >= 4 ? w[11:8] : w[3:0])) fail("luma, 320 wide");
            if (pixhi !== (ph >= 4 ? w[15:12] : w[7:4])) fail("pixhi, 320 wide: bits 7..4 of the pixel shown");
            if (pixhi !== 4'd0) n_pixhi = n_pixhi + 1;
        end else begin
            case (ph)
            3'd4, 3'd5: if (luma !== w[15:12]) fail("luma, 640 wide, nibble 0");
            3'd6, 3'd7: if (luma !== w[11:8])  fail("luma, 640 wide, nibble 1");
            3'd0, 3'd1: if (luma !== w[7:4])   fail("luma, 640 wide, nibble 2");
            default:    if (luma !== w[3:0])   fail("luma, 640 wide, nibble 3");
            endcase
            // PIXHI in the 640-wide mode: the nibble that comes next, 0 with the last of a word
            case (ph)
            3'd4, 3'd5: if (pixhi !== w[11:8]) fail("pixhi, 640 wide, with nibble 0");
            3'd6, 3'd7: if (pixhi !== w[7:4])  fail("pixhi, 640 wide, with nibble 1");
            3'd0, 3'd1: if (pixhi !== w[3:0])  fail("pixhi, 640 wide, with nibble 2");
            default:    if (pixhi !== 4'd0)    fail("pixhi, 640 wide, with nibble 3");
            endcase
            if (pixhi !== 4'd0) n_pixhi_wide = n_pixhi_wide + 1;
        end
    end
    if (slot >= ACTIVE + 2 && luma !== 4'd0) fail("luma not black in blanking");
    if (slot >= ACTIVE + 2 && pixhi !== 4'd0) fail("pixhi not 0 in blanking");
end

// ---------------------------------------------------------------- bus cycles (CPU half: F4..F7)
task io_write; input [2:0] off; input [15:0] v; begin
    @(negedge clk); while (ph != 3'd4) @(negedge clk);
    a = off; rw = 0; iocs_n = 0; io_d = v; io_drive = 1;
    while (ph != 3'd0) @(negedge clk);
    iocs_n = 1; rw = 1; io_drive = 0;
end endtask
task io_read; input [2:0] off; output [15:0] v; begin
    @(negedge clk); while (ph != 3'd4) @(negedge clk);
    a = off; rw = 1; iocs_n = 0;
    while (ph != 3'd7) @(negedge clk);
    v = d;
    @(negedge clk); iocs_n = 1;
end endtask
task gpio; input m; input h; begin
    io_write(IO_GPIO_OFF[2:0], {10'd0, h, 2'b00, m, 2'b00});
    mono_tb = m; hires_tb = h;
end endtask
task next_frame; integer f; begin
    f = frame; while (frame == f || slot != ACTIVE + 4) @(negedge clk);
end endtask
// start of the line after next, counted from wherever we are
task whole_frame; begin next_frame; csum = 0; cn = 0; burst_edges = 0; next_frame; end endtask

// a frame as the RP2354B sends it: 20 kHz, data changed while the clock is high
task link_bit; input b; begin
    rp_dat_low = ~b; #12500; rp_clk_low = 1; #25000; rp_clk_low = 0; #12500;
end endtask
task link_send; input [7:0] v; integer i; begin
    link_bit(1'b0);
    for (i = 0; i < 8; i = i + 1) link_bit(v[i]);
    link_bit(~^v);
    link_bit(1'b1);
    rp_dat_low = 0;
end endtask

integer i, l, s, t0, t1, t2;
reg [15:0] v;
initial begin
    if ($test$plusargs("vcd")) begin $dumpfile("build/tb_video.vcd"); $dumpvars(0, tb_video); end
    // line l is hue l at full saturation, with every luminance; the low byte has no colour
    for (l = 0; l < VACT; l = l + 1) for (s = 0; s < ACTIVE; s = s + 1)
        fb[l*ACTIVE + s] = {l[2:0], 1'b1, s[3:0], s[2:0], 1'b0, ~s[3:0]};
    #100; @(negedge clk); rst_n = 1;
    gpio(0, 0);

    // ---- 1. colour, 320 wide
    next_frame; checking = 1;
    whole_frame;
    if (burst_edges != (LINES-1)*BURST_CYCLES) begin
        $display("FAIL: %0d burst cycles in a frame, expected %0d (%0d on each line but the VSYNC line)", burst_edges, (LINES-1)*BURST_CYCLES, BURST_CYCLES);
        errors = errors + 1;
    end
    if (csum != 2*cn) begin $display("FAIL: chroma mean %0d/%0d, expected 2", csum, cn); errors = errors + 1; end
    $display("320 wide, colour: %0d burst cycles in %0d lines, chroma mean %0d/%0d", burst_edges, LINES, csum, cn);
    // hue: the rising edge of the wave on line l against the burst's.  (We are in the
    // blanking of line 0 here, so no word of the old picture is still to be shown.)
    for (l = 0; l < VACT; l = l + 1) for (s = 0; s < ACTIVE; s = s + 1)
        fb[l*ACTIVE + s] = {l[2:0], 1'b1, 4'd8, l[2:0], 1'b1, 4'd8};
    for (l = 0; l < VACT; l = l + 1) begin
        while (!(line == l && slot == 4)) @(negedge clk);
        col_rise_ph = -1;
        while (!(line == l && slot == ACTIVE - 2)) @(negedge clk);
        t0 = (burst_rise_ph - col_rise_ph + 16) % 8;
        if (t0 != l) begin $display("FAIL: hue %0d leads the burst by %0d eighths of a cycle", l, t0); errors = errors + 1; end
    end
    $display("hue codes 0..7 lead the burst by 0..7 eighths of a cycle");

    // ---- 2. MONO: no burst, no chroma
    gpio(1, 0);
    whole_frame;
    if (burst_edges != 0) begin $display("FAIL: burst in MONO"); errors = errors + 1; end
    if (csum != 2*cn)     begin $display("FAIL: chroma mean in MONO"); errors = errors + 1; end
    $display("MONO: %0d burst cycles, chroma mean %0d/%0d", burst_edges, csum, cn);

    // ---- 3. 640 wide: four nibbles a slot, no chroma in the picture, burst as in colour
    checking = 0;
    for (i = 0; i < VACT*ACTIVE; i = i + 1) fb[i] = i * 16'h1235 + 16'h0BAD;
    gpio(0, 1); next_frame; checking = 1;
    whole_frame;
    if (burst_edges != (LINES-1)*BURST_CYCLES) begin $display("FAIL: %0d burst cycles, 640 wide", burst_edges); errors = errors + 1; end
    $display("640 wide: %0d burst cycles, chroma mean %0d/%0d", burst_edges, csum, cn);
    checking = 0; gpio(0, 0); next_frame; checking = 1;

    // ---- 4. audio: every value gives a pulse of (value + 1) clocks that ends with AUDSTEP,
    // and the register is back at the value after each count
    for (i = 0; i < 256; i = i + 1) begin
        while (audstep) @(negedge clk);                       // write in the idle stretch
        io_write(IO_AUDIO_OFF[2:0], i);
        for (t2 = 0; t2 < 2; t2 = t2 + 1) begin
            while (!audstep) @(negedge clk);
            t1 = 0;
            while (audstep) begin
                @(negedge clk);
                if (audio) t1 = t1 + 1;
                else if (t1 != 0) begin $display("FAIL: audio pulse for %0d ended before AUDSTEP", i); errors = errors + 1; end
            end
            @(negedge clk);                                   // the pin follows AUDSTEP by a clock
            if (audio) t1 = t1 + 1;
            @(negedge clk);
            if (audio) begin $display("FAIL: audio pin high after the count, value %0d", i); errors = errors + 1; end
            if (t1 != i + 1) begin $display("FAIL: audio pulse of %0d clocks for value %0d", t1, i); errors = errors + 1; end
            if (dut.aud_sh !== i[7:0]) begin $display("FAIL: AUDIO register %0d after a count, written %0d", dut.aud_sh, i); errors = errors + 1; end
        end
    end
    $display("audio: 256 values, each a pulse of (value + 1) clocks at the end of the count, twice");

    // ---- 5. the link: the byte is read from the shifter and the clock is held until then
    if (n_pixhi < 1000 || n_pixhi_wide < 1000) begin $display("FAIL: PIXHI was hardly checked (%0d, %0d)", n_pixhi, n_pixhi_wide); errors = errors + 1; end
    $display("PIXHI: bits 7..4 of the pixel shown at 320 wide (%0d clocks), the next nibble at 640 wide (%0d)", n_pixhi, n_pixhi_wide);
    link_send(8'hA5);
    #5000;
    if (link_clk !== 1'b0) begin $display("FAIL: the link's clock not held after a byte"); errors = errors + 1; end
    io_read(IO_INTSTAT_OFF[2:0], v);
    if (!v[INTSTAT_LINKRDY_BIT] || v[INTSTAT_LINKERR_BIT]) begin $display("FAIL: INTSTAT %04x after a byte", v); errors = errors + 1; end
    #300000;                                   // longer than the receiver's watchdog
    if (link_clk !== 1'b0) begin $display("FAIL: the link's clock released before the read"); errors = errors + 1; end
    io_write(IO_LINKDATA_OFF[2:0], 16'hFFFF);  // a command for the RP2354B: CPLD2 does nothing with it
    #2000;
    if (link_clk !== 1'b0 || !dut.f_linkrdy) begin $display("FAIL: a write to LINKDATA took the waiting byte"); errors = errors + 1; end
    io_read(IO_LINKDATA_OFF[2:0], v);
    if (v[LINKDATA_DATA_BIT +: 8] !== 8'hA5) begin $display("FAIL: LINKDATA %02x, expected a5", v[LINKDATA_DATA_BIT +: 8]); errors = errors + 1; end
    #2000;
    if (link_clk !== 1'b1) begin $display("FAIL: the link's clock not released after the read"); errors = errors + 1; end
    link_send(8'h3C);
    #5000; io_read(IO_LINKDATA_OFF[2:0], v);
    if (v[LINKDATA_DATA_BIT +: 8] !== 8'h3C) begin $display("FAIL: second byte %02x, expected 3c", v[LINKDATA_DATA_BIT +: 8]); errors = errors + 1; end
    io_read(IO_ID_OFF[2:0], v);
    if (v !== 16'h6805) begin $display("FAIL: ID %04x, expected 6805", v); errors = errors + 1; end
    $display("link: two bytes read from the shifter, clock held low between the stop bit and the read; ID 6805");

    #1000;
    if (errors == 0) $display("RESULT: PASS");
    else             $display("RESULT: FAIL (%0d errors)", errors);
    $finish;
end

initial begin #200_000_000; $display("RESULT: FAIL (timeout)"); $finish; end
endmodule
