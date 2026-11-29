// tb_system.v -- whole-board simulation: CPLD1 + CPLD2 + 2 SRAM + 2 74AHCT245 + 2 flash
// + behavioural 68000 bus master, with a video/frame monitor, a bus-contention checker
// and nineteen self-checking tests.  Prints "RESULT: PASS" or "RESULT: FAIL".
// The parameter CPU_SLOW picks the bus master's delays (tb_m68k_bus.v); `make sim` runs
// both values (iverilog -Ptb_system.CPU_SLOW=0).
`timescale 1ns/1ps

// ---------------------------------------------------------------------------------
// SST39SF040-70 flash, one byte lane (U4 = D15..D8, U5 = D7..D0).  /CE is tied low on the
// board, so reads are gated by /OE alone: tACC 70 from address, tOE 35 from OE low, outputs
// float tDF 20 after OE high.  Writes: address latched at the WE falling edge, data at the
// rising edge; the datasheet rules tWP >= 40, tAH 30 (address stable after WE falls),
// tDS 40 (data stable before WE rises), tOEH/tOES (OE high around the pulse) are checked
// and counted in `errors`.  The JEDEC command sequence (addresses compared on A14..A0)
// implements byte program (AND into the array, tBP 20 us), sector erase (4 KB, tSE 25 ms),
// chip erase (tSCE 100 ms), software ID (0xBF / 0xB7) and reset (0xF0).  While busy, reads
// return DQ7 inverted and DQ6 toggling, like the real part.
module tb_flash #(parameter NAME = "flash") (
    input  wire [18:0] a,
    input  wire        oe_n,
    input  wire        we_n,
    inout  wire [7:0]  d,
    output wire        driving
);
    localparam real T_ACC = 70.0, T_OE = 35.0, T_DF = 20.0;
    localparam real T_WP = 40.0, T_AH = 30.0, T_DS = 40.0, T_OEH = 10.0;
    localparam real T_BP = 20_000.0, T_SE = 25_000_000.0, T_SCE = 100_000_000.0;
    reg [7:0] mem [0:524287];
    integer errors = 0, writes = 0, programs = 0, erases = 0, busy_reads = 0;
    integer state = 0;                         // JEDEC sequence state
    reg     id_mode = 0;
    reg     busy = 0;
    reg [7:0] busy_data = 8'hFF;               // what the location will read when done
    reg     toggle = 0;
    time    min_twp = 1_000_000;
    // ---- read path
    integer a_seq = 0, a_seq_d = 0;
    always @(a) begin a_seq = a_seq + 1; a_seq_d <= #(T_ACC) a_seq; end
    reg drive = 0, ok_oe = 0;
    always @(oe_n) if (!oe_n) begin drive <= 1'b1; ok_oe <= #(T_OE) 1'b1; end
                   else       begin drive <= #(T_DF) 1'b0; ok_oe <= 1'b0; end
    wire ok = ok_oe && (a_seq == a_seq_d) && !oe_n;
    reg [7:0] rd;
    reg mem_tick = 0;                          // toggled after every array change (explicit
    always @(a or busy or id_mode or toggle or busy_data or mem_tick) begin   // sensitivity: @* on a 512 KB array is unusably slow)
        if (busy)          rd = {~busy_data[7], toggle, busy_data[5:0]};
        else if (id_mode)  rd = (a[14:0] == 15'h0000) ? 8'hBF : (a[14:0] == 15'h0001) ? 8'hB7 : mem[a];
        else               rd = mem[a];
    end
    assign d = drive ? (ok ? rd : 8'hxx) : 8'bzzzzzzzz;
    assign driving = drive;
    // a completed read of status toggles DQ6 (modelled per OE pulse while busy)
    always @(posedge oe_n) if (busy) begin toggle = ~toggle; busy_reads = busy_reads + 1; end
    // ---- write path
    time t_fall, t_achg = 0, t_dchg = 0;
    reg [18:0] a_lat;
    always @(a) t_achg = $time;
    always @(d) t_dchg = $time;
    task err; input [8*64:1] msg; begin
        errors = errors + 1;
        if (errors < 10) $display("%0t %0s: %0s", $time, NAME, msg);
    end endtask
    reg we_low = 0;                            // a real falling edge was seen (filters the x->1 at reset)
    always @(negedge we_n) begin
        t_fall = $time; a_lat = a; we_low = (we_n === 1'b0);
        if (!oe_n) err("OE low at WE falling edge");
        if (busy) err("WE while busy (ignored by the part)");
    end
    always @(posedge we_n) if (we_low) begin
        we_low = 0;
        writes = writes + 1;
        if ($time - t_fall < T_WP) err("tWP < 40 ns");
        if ($time - t_fall < min_twp) min_twp = $time - t_fall;
        if (t_achg > t_fall && t_achg - t_fall < T_AH) err("address moved within tAH of WE falling");
        if ($time - t_dchg < T_DS || d === 8'bzzzzzzzz || ^d === 1'bx) err("tDS < 40 ns or data not driven at WE rising");
        if (!oe_n) err("OE low at WE rising edge");
        if (!busy) command(a_lat, d);
    end
    task command; input [18:0] ad; input [7:0] dt; begin
        if (dt == 8'hF0 && state != 3) begin state = 0; id_mode = 0; end
        else case (state)
        0: state = (ad[14:0] == 15'h5555 && dt == 8'hAA) ? 1 : 0;
        1: state = (ad[14:0] == 15'h2AAA && dt == 8'h55) ? 2 : 0;
        2: begin
            if (ad[14:0] != 15'h5555) state = 0;
            else if (dt == 8'hA0) state = 3;
            else if (dt == 8'h80) state = 4;
            else if (dt == 8'h90) begin id_mode = 1; state = 0; end
            else state = 0;
        end
        3: begin                                   // byte program
            programs = programs + 1;
            mem[ad] = mem[ad] & dt; busy_data = mem[ad]; state = 0; mem_tick = ~mem_tick;
            start_busy(T_BP);
        end
        4: state = (ad[14:0] == 15'h5555 && dt == 8'hAA) ? 5 : 0;
        5: state = (ad[14:0] == 15'h2AAA && dt == 8'h55) ? 6 : 0;
        6: begin
            state = 0;
            if (dt == 8'h30) begin erase_sector(ad[18:12]); start_busy(T_SE); end
            else if (dt == 8'h10 && ad[14:0] == 15'h5555) begin erase_chip; start_busy(T_SCE); end
        end
        default: state = 0;
        endcase
    end endtask
    task erase_sector; input [6:0] sec; integer i; begin
        erases = erases + 1;
        for (i = 0; i < 4096; i = i + 1) mem[{sec, i[11:0]}] = 8'hFF;
        busy_data = 8'hFF; mem_tick = ~mem_tick;
    end endtask
    task erase_chip; integer i; begin
        erases = erases + 1;
        for (i = 0; i < 524288; i = i + 1) mem[i] = 8'hFF;
        busy_data = 8'hFF; mem_tick = ~mem_tick;
    end endtask
    event ev_busy; real t_busy;
    always @(ev_busy) begin #(t_busy); busy = 0; end
    task start_busy; input real t; begin
        busy = 1; toggle = 0; t_busy = t; -> ev_busy;
    end endtask
endmodule

// ---------------------------------------------------------------------------------
// 74AHCT245: dir=1 drives A->B, dir=0 drives B->A; 10 ns propagation and enable/disable.
module tb_ahct245 (
    inout  wire [7:0] a,
    inout  wire [7:0] b,
    input  wire       dir,
    input  wire       oe_n,
    output wire       drv_a,          // this chip is driving its A side
    output wire       drv_b
);
    wire en_ab = ~oe_n &  dir;
    wire en_ba = ~oe_n & ~dir;
    assign #10 b = en_ab ? a : 8'bzzzzzzzz;
    assign #10 a = en_ba ? b : 8'bzzzzzzzz;
    assign #10 drv_b = en_ab;
    assign #10 drv_a = en_ba;
endmodule

// ---------------------------------------------------------------------------------
// 68681 bus-interface stub: open-drain DTACK about 2.5 X1 periods (3.6864 MHz) after CS,
// released after CS; reads return 8'hA0 | RS; writes are recorded.  IRQ is driven by the tb.
module tb_duart (
    input  wire       cs_n,
    input  wire       rw,
    input  wire [4:1] rs,
    inout  wire [7:0] d,
    output wire       dtack_n,         // open drain
    output wire       driving
);
    localparam real T_X1 = 271.27;
    localparam real T_CSWH = 90.0;            // chip select high between cycles, minimum
    real    t_cs_rise = -1.0, min_cswh = 1.0e9;
    integer errors = 0;
    always @(posedge cs_n) t_cs_rise = $realtime;
    always @(negedge cs_n) if (t_cs_rise >= 0.0) begin
        if ($realtime - t_cs_rise < min_cswh) min_cswh = $realtime - t_cs_rise;
        if ($realtime - t_cs_rise < T_CSWH) begin
            errors = errors + 1;
            if (errors < 5) $display("%0t DUART: chip select high for only %0.1f ns (tCSWH 90)", $time, $realtime - t_cs_rise);
        end
    end
    reg ack = 1'b0;
    reg [7:0] last_wr = 8'h00; reg [4:1] last_wr_rs = 4'h0; integer writes = 0, reads = 0;
    assign dtack_n = ack ? 1'b0 : 1'bz;
    wire   rd = ~cs_n & rw;
    assign d = rd ? (8'hA0 | {4'b0000, rs}) : 8'bzzzzzzzz;
    assign driving = rd;
    always @(negedge cs_n) begin
        #(2.5 * T_X1);
        if (!cs_n) begin
            ack = 1'b1;
            if (rw) reads = reads + 1;
            else begin writes = writes + 1; last_wr = d; last_wr_rs = rs; end
        end
    end
    always @(posedge cs_n) begin #100; ack = 1'b0; end     // tDAH: DTACK may stay 100 ns
endmodule

// ---------------------------------------------------------------------------------
// A PS/2 device that obeys the rule a shared receiver relies on: it does not start while the
// clock line is low, and if it finds the line low where it left it high before the eleventh
// clock pulse (the host is holding it), it lets go of both lines and sends the byte again
// from the start once the line has been high for 50 us.  send() returns when the byte has
// gone out whole.  recv() is the other direction: eleven clock pulses for a byte from the
// host, with the acknowledge.
module tb_ps2_dev (inout wire clk, inout wire dat);
    reg clk_drv = 1'b1, dat_drv = 1'b1;
    assign clk = clk_drv ? 1'bz : 1'b0;
    assign dat = dat_drv ? 1'bz : 1'b0;
    integer sent = 0, aborts = 0;
    reg [9:0] rx = 10'd0;
    task send; input [7:0] b; reg [10:0] frame; integer i; reg done, ok; begin
        frame = {1'b1, ~(^b), b, 1'b0};
        done = 0;
        while (!done) begin
            ok = 0;
            while (!ok) begin wait (clk === 1'b1); #50000; ok = (clk === 1'b1); end
            for (i = 0; i < 11 && ok; i = i + 1) begin
                dat_drv = frame[i];
                #10000;
                if (clk !== 1'b1) ok = 0;               // held by the host: give the frame up
                else begin
                    clk_drv = 0; #40000; clk_drv = 1; #30000;
                end
            end
            dat_drv = 1;
            if (ok) done = 1; else aborts = aborts + 1;
        end
        sent = sent + 1;
    end endtask
    task recv; integer j; begin
        #500000;                                    // clocking starts 0.5 ms after the request
        for (j = 0; j < 11; j = j + 1) begin
            clk_drv = 0; #40000;
            if (j < 10) rx[j] = dat;                // taken at the rising edge
            clk_drv = 1; #20000;
            if (j == 9) dat_drv = 0;                // acknowledge
            #20000;
        end
        dat_drv = 1;
    end endtask
endmodule

// ---------------------------------------------------------------------------------
module tb_system;
parameter CPU_SLOW = 1;

`ifdef BOARD_PARAMS_VH
`undef BOARD_PARAMS_VH
`endif
`include "board_params.vh"

localparam real T_FCLK  = 1.0e9 / OSC_HZ;   // 34.92 ns: 28.636 MHz, 8 x the colour subcarrier
localparam real T_PIN   = 7.5;             // CPLD output delay

// ---- clocks and reset -----------------------------------------------------------
reg fclk = 1'b0;
always #(T_FCLK/2.0) fclk = ~fclk;
reg sysreset_n = 1'b0;

// ---- CPLD1 ---------------------------------------------------------------------
wire        cpuclk, berr_n, vpa_n, ramoe_n, weu_n, wel_n, romoe_n, romwe_n, iocs_n, bufen_n, duartcs_n;
tri1        dtack_n;                     // open-drain bus: CPLD1 and the DUART, 4.7k pull-up
wire        latch, de, hsync, vsync, audstep, burst;
wire [16:0] ma;                          // CPLD1: MA16..MA0
wire        ma17, ma18;                  // CPLD2: MA18..MA17 (spec rev 4)
wire [23:1] a;
wire        as_n, uds_n, lds_n, rw;

cpld1_mmu u1 (
    .fclk(fclk), .sysreset_n(sysreset_n),
    .a(a), .as_n(as_n), .uds_n(uds_n), .lds_n(lds_n), .rw(rw),
    .cpuclk(cpuclk), .dtack_n(dtack_n), .berr_n(berr_n), .vpa_n(vpa_n),
    .ma(ma), .ramoe_n(ramoe_n), .weu_n(weu_n), .wel_n(wel_n),
    .romoe_n(romoe_n), .romwe_n(romwe_n), .iocs_n(iocs_n), .bufen_n(bufen_n), .duartcs_n(duartcs_n),
    .latch(latch), .de(de), .hsync(hsync), .vsync(vsync), .audstep(audstep), .burst(burst)
);

// CPLD outputs reach the board T_PIN after the internal clock edge
wire        #(T_PIN) cpuclk_p = cpuclk;
wire        #(T_PIN) dtack_p  = dtack_n;
wire        #(T_PIN) berr_p   = berr_n;
wire        #(T_PIN) vpa_p    = vpa_n;
wire        #(T_PIN) ramoe_p  = ramoe_n;
wire        #(T_PIN) weu_p    = weu_n;
wire        #(T_PIN) wel_p    = wel_n;
wire        #(T_PIN) romoe_p  = romoe_n;
wire        #(T_PIN) romwe_p  = romwe_n;
wire        #(T_PIN) iocs_p   = iocs_n;
wire        #(T_PIN) bufen_p  = bufen_n;
wire        #(T_PIN) duartcs_p = duartcs_n;
wire        #(T_PIN) latch_p  = latch;
wire        #(T_PIN) de_p     = de;
wire        #(T_PIN) hsync_p  = hsync;
wire        #(T_PIN) vsync_p  = vsync;
wire        #(T_PIN) audstep_p = audstep;
wire        #(T_PIN) burst_p  = burst;
wire [18:0] #(T_PIN) ma_p     = {ma18, ma17, ma};   // full 19-bit SRAM address at the chips

// ---- buses ---------------------------------------------------------------------
wire [15:0] cpu_d;          // CPU bus: 68000, flash, DUART, A side of the transceivers
wire [15:0] sram_d;         // SRAM-side bus: SRAMs, CPLD2, B side

// ---- 68000 ---------------------------------------------------------------------
wire cpu_drv;
tb_m68k_bus #(.SLOW(CPU_SLOW)) cpu (
    .clk(cpuclk_p), .reset_n(sysreset_n),
    .a(a), .as_n(as_n), .uds_n(uds_n), .lds_n(lds_n), .rw(rw), .d(cpu_d),
    .dtack_n(dtack_p), .berr_n(berr_p), .vpa_n(vpa_p),
    .fast_phase(u1.ph), .driving(cpu_drv)
);

// ---- DUART (bus interface only) ----------------------------------------------------
wire duart_drv;
reg  duart_irq_n = 1'b1;
tb_duart duart (.cs_n(duartcs_p), .rw(rw), .rs(a[4:1]), .d(cpu_d[7:0]), .dtack_n(dtack_n), .driving(duart_drv));

// ---- flash (CE tied low; OE and WE from CPLD1) -----------------------------------
wire rom_drv, rom_drv_lo;
tb_flash #(.NAME("flash-hi")) flash_hi (.a(a[19:1]), .oe_n(romoe_p), .we_n(romwe_p), .d(cpu_d[15:8]), .driving(rom_drv));
tb_flash #(.NAME("flash-lo")) flash_lo (.a(a[19:1]), .oe_n(romoe_p), .we_n(romwe_p), .d(cpu_d[7:0]),  .driving(rom_drv_lo));

// ---- transceivers ----------------------------------------------------------------
wire xh_da, xh_db, xl_da, xl_db;
tb_ahct245 xh (.a(cpu_d[15:8]), .b(sram_d[15:8]), .dir(~rw), .oe_n(bufen_p), .drv_a(xh_da), .drv_b(xh_db));
tb_ahct245 xl (.a(cpu_d[7:0]),  .b(sram_d[7:0]),  .dir(~rw), .oe_n(bufen_p), .drv_a(xl_da), .drv_b(xl_db));

// ---- SRAMs -----------------------------------------------------------------------
wire sh_drv, sl_drv;
tb_sram #(.NAME("SRAM-hi")) sram_hi (.a(ma_p), .d(sram_d[15:8]), .ce_n(1'b0), .oe_n(ramoe_p), .we_n(weu_p), .driving(sh_drv));
tb_sram #(.NAME("SRAM-lo")) sram_lo (.a(ma_p), .d(sram_d[7:0]),  .ce_n(1'b0), .oe_n(ramoe_p), .we_n(wel_p), .driving(sl_drv));

// ---- CPLD2 -----------------------------------------------------------------------
wire [2:0] ipl_n;
wire [3:0] luma;                              // luminance DAC pins
wire [2:0] chroma;                            // chroma pins A, B, C (conductances a, b, a+b)
wire       csync_n;
wire       audio;
wire [1:0] led;
reg        nmibtn = 1'b0;
tri1       ps2_clk, ps2_dat;              // port A: the keyboard
tri1       ps2b_clk, ps2b_dat;            // port B: the mouse
// SD card lines: open drain with the board's 3.3 V pull-ups (tri1); the "card" side drives
// each line low through sd_card_drv (1 = released), like the PS/2 lines below
tri1       sd_dat3, sd_clk, sd_cmd, sd_dat0, sd_dat1, sd_dat2;
reg [5:0]  sd_card_drv = 6'h3F;               // {DAT2, DAT1, DAT0, CMD, CLK, DAT3}, card side
assign sd_dat3 = sd_card_drv[0] ? 1'bz : 1'b0;
assign sd_clk  = sd_card_drv[1] ? 1'bz : 1'b0;
assign sd_cmd  = sd_card_drv[2] ? 1'bz : 1'b0;
assign sd_dat0 = sd_card_drv[3] ? 1'bz : 1'b0;
assign sd_dat1 = sd_card_drv[4] ? 1'bz : 1'b0;
assign sd_dat2 = sd_card_drv[5] ? 1'bz : 1'b0;
wire [5:0] sd_lines = {sd_dat2, sd_dat1, sd_dat0, sd_cmd, sd_clk, sd_dat3};
reg        ps2_clk_drv = 1'b1, ps2_dat_drv = 1'b1;   // tb side of the open-drain lines
assign ps2_clk = ps2_clk_drv ? 1'bz : 1'b0;
assign ps2_dat = ps2_dat_drv ? 1'bz : 1'b0;
// port B has a device model that follows the protocol's rule about a held clock
tb_ps2_dev mouse (.clk(ps2b_clk), .dat(ps2b_dat));

// ---- audio input: the ramp and the comparator ------------------------------------------
// CPLD2 holds AIN_RAMP low except while a conversion runs.  The model's comparator output
// goes high ain_k - 1/2 fast clocks after the clock edge that releases the pin (it changes
// on the falling edges of the clock) and low again when the pin is pulled down; ain_rel
// counts the clocks the pin was released in the last conversion.  CPLD2 takes the comparator
// on the next rising edge and stops the count on the one after, so the count is the number
// of whole clocks to the comparator's edge, rounded up, plus one (spec audio_in.count_offset).
wire       ain_ramp;
pullup (ain_ramp);
reg        ain_cmp = 1'b0;
integer    ain_k = 40, ain_t = 0, ain_rel = 0, ain_convs = 0;
always @(negedge fclk) begin
    if (ain_ramp === 1'b0) begin
        if (ain_t != 0) begin ain_rel = ain_t; ain_convs = ain_convs + 1; end
        ain_t = 0;
    end else ain_t = ain_t + 1;
    ain_cmp <= (ain_ramp !== 1'b0) && (ain_t >= ain_k);
end
task ain_line; begin                     // wait out one conversion, to a point after its count
    @(posedge u2.run); @(negedge audstep_p); #(24 * T_FCLK);
end endtask

cpld2_io u2 (
    .fclk(fclk), .sysreset_n(sysreset_n),
    .a(a[3:1]), .iocs_n(iocs_p), .rw(rw),
    .latch(latch_p), .de(de_p), .hsync(hsync_p), .vsync(vsync_p), .audstep(audstep_p), .burst_in(burst_p),
    .d(sram_d), .ipl_n(ipl_n), .luma(luma), .chroma(chroma), .csync_n(csync_n),
    .sd_dat3(sd_dat3), .sd_clk(sd_clk), .sd_cmd(sd_cmd), .sd_dat0(sd_dat0), .sd_dat1(sd_dat1), .sd_dat2(sd_dat2),
    .ps2_clk(ps2_clk), .ps2_dat(ps2_dat), .ps2b_clk(ps2b_clk), .ps2b_dat(ps2b_dat),
    .duart_irq_n(duart_irq_n),
    .audio(audio), .ain_cmp(ain_cmp), .ain_ramp(ain_ramp), .led(led), .nmibtn(nmibtn),
    .a18(a[18]), .a19(a[19]), .ma17(ma17), .ma18(ma18)
);

// ---- MA18..MA17 edge checker ------------------------------------------------------
// CPLD2's two address bits must only change at the E1 and E4 clock edges, the edges at
// which CPLD1 loads MA16..MA0 (ph has already advanced when the change is seen: 1 or 4),
// and must carry FB_PAGE_HI after E1 and the CPU's A19..A18 after E4.
time    t_fclk = 0;
integer mahi_err = 0, mahi_changes = 0;
always @(posedge fclk) t_fclk = $time;
always @(ma17 or ma18) if (sysreset_n) begin
    mahi_changes = mahi_changes + 1;
    if ($time != t_fclk || !(u1.ph == 3'd1 || u1.ph == 3'd4)) begin
        mahi_err = mahi_err + 1;
        if (mahi_err < 5) $display("%0t MAHI: MA18..17 changed off the E1/E4 edge (ph=%0d)", $time, u1.ph);
    end
    if (u1.ph == 3'd1 && {ma18, ma17} !== FB_PAGE_HI) begin
        mahi_err = mahi_err + 1;
        if (mahi_err < 5) $display("%0t MAHI: MA18..17 = %b after E1, expected FB_PAGE_HI", $time, {ma18, ma17});
    end
    if (u1.ph == 3'd4 && {ma18, ma17} !== a[19:18]) begin
        mahi_err = mahi_err + 1;
        if (mahi_err < 5) $display("%0t MAHI: MA18..17 = %b after E4, CPU A19..18 = %b", $time, {ma18, ma17}, a[19:18]);
    end
end

// ---- bus contention checker ------------------------------------------------------
// Driver counts on both buses; an overlap must persist >= 1 ns to count (filters the
// zero-width ordering artefacts of same-timestep events).
wire [2:0] cpu_bus_drivers  = cpu_drv + rom_drv + xh_da + duart_drv;
wire [2:0] sram_bus_drivers = sh_drv + xh_db + u2.io_rd;
wire [2:0] #1 cpu_bus_drivers_f  = cpu_bus_drivers;
wire [2:0] #1 sram_bus_drivers_f = sram_bus_drivers;
integer contention = 0;
integer ev_cpu = 0, ev_rom = 0, ev_xa = 0, ev_xb = 0, ev_sram = 0, ev_cpld2 = 0;   // drive events (non-vacuity)
always @(posedge cpu_drv)  ev_cpu   = ev_cpu + 1;
always @(posedge rom_drv)  ev_rom   = ev_rom + 1;
always @(posedge xh_da)    ev_xa    = ev_xa + 1;
always @(posedge xh_db)    ev_xb    = ev_xb + 1;
always @(posedge sh_drv)   ev_sram  = ev_sram + 1;
always @(posedge u2.io_rd) ev_cpld2 = ev_cpld2 + 1;
always @(cpu_bus_drivers_f) if (cpu_bus_drivers_f > 1) begin
    contention = contention + 1;
    if (contention < 10) $display("%0t CONTENTION on CPU bus: cpu=%b rom=%b xcvr=%b", $time, cpu_drv, rom_drv, xh_da);
end
always @(sram_bus_drivers_f) if (sram_bus_drivers_f > 1) begin
    contention = contention + 1;
    if (contention < 10) $display("%0t CONTENTION on SRAM bus: sram=%b xcvr=%b cpld2=%b", $time, sh_drv, xh_db, u2.io_rd);
end
// the two byte halves must agree
always @(posedge fclk) if (sysreset_n && (xh_da !== xl_da || xh_db !== xl_db || sh_drv !== sl_drv || rom_drv !== rom_drv_lo)) begin
    contention = contention + 1;
    $display("%0t byte halves disagree", $time);
end

// ---- CPUCLK must keep running while reset is asserted (the 68000 needs it) -------------
// ph has no reset; the power-on state of the flip-flops is modelled here.
initial u1.ph = 3'd0;
integer reset_clk_edges = 0;
always @(posedge cpuclk_p) if (!sysreset_n) reset_clk_edges = reset_clk_edges + 1;

// ---- phase lock check: CPLD2's counter must follow CPLD1's ---------------------------
integer phase_err = 0;
always @(negedge fclk) if (sysreset_n && $time > 2000 && u1.ph !== u2.ph2) begin
    phase_err = phase_err + 1;
    if (phase_err < 5) $display("%0t PHASE: cpld1 ph=%0d cpld2 ph2=%0d", $time, u1.ph, u2.ph2);
end

// ---- video / frame monitor -------------------------------------------------------
// Uses CPLD1's counters hierarchically.  Per line: slots and fetches; per frame: lines,
// active lines, vsync lines.  Every fetch address is checked against page base +
// v*160 + h, and (when pix_check is set) the luminance and chroma pins on every fast clock
// against the SRAM models' contents; the burst and composite sync have their own monitors
// below.
integer mon_slots = 0, mon_fetches = 0, mon_lines = 0, mon_active = 0, mon_vsync_lines = 0;
integer mon_fetch_err = 0, mon_slot_err = 0, mon_addr_err = 0, mon_pix_err = 0;
integer fr_lines, fr_active, fr_vsync_lines, fr_fetch_err, fr_slot_err, fr_addr_err, fr_pix_err;
integer frames = 0;
reg        mon_line_valid = 0;     // the current line started after a frame start
reg        pix_check = 0;
reg        fetched_now = 0;
reg [18:0] fetch_addr = 0;
reg [18:0] mon_base = {FB_PAGE_HI, FB_PAGE0_WORD};
reg [18:0] first_fetch_ma = 19'h7FFFF;
localparam [18:0] FB0_WORD19 = {FB_PAGE_HI, FB_PAGE0_WORD};    // 19-bit SRAM word addresses
localparam [18:0] FB1_WORD19 = {FB_PAGE_HI, FB_PAGE1_WORD};
localparam [23:0] FB0_ADDR   = {4'b0000, FB0_WORD19, 1'b0};    // CPU byte addresses
localparam integer BURST_END = NTSC_BURST_START + NTSC_BURST_SLOTS, BURST_CYCLES = NTSC_BURST_SLOTS;
event      frame_start;
event      line_start;

always @(posedge fclk) if (sysreset_n) begin
    case (u1.ph)
    3'd7: begin                                            // this edge is E0
        mon_slots = mon_slots + 1;
        if (u1.h == NTSC_H_SYNC_START - 1) begin           // HSYNC begins: a line ends
            if (mon_line_valid) begin
                if (mon_slots != NTSC_H_TOTAL) begin
                    mon_slot_err = mon_slot_err + 1;
                    if (mon_slot_err < 5) $display("%0t MON: line %0d had %0d slots (expected %0d)", $time, u1.v, mon_slots, NTSC_H_TOTAL);
                end
                if (mon_fetches == NTSC_H_ACTIVE) mon_active = mon_active + 1;
                else if (mon_fetches != 0) begin
                    mon_fetch_err = mon_fetch_err + 1;
                    if (mon_fetch_err < 5) $display("%0t MON: line %0d had %0d fetches", $time, u1.v, mon_fetches);
                end
                if (u1.vsync_i) mon_vsync_lines = mon_vsync_lines + 1;
                mon_lines = mon_lines + 1;
            end
            mon_slots = 0; mon_fetches = 0; mon_line_valid = 1;
            -> line_start;
            if (u1.v == NTSC_V_TOTAL - 1) begin            // frame start (v wraps to 0)
                fr_lines = mon_lines; fr_active = mon_active; fr_vsync_lines = mon_vsync_lines;
                fr_fetch_err = mon_fetch_err; fr_slot_err = mon_slot_err;
                fr_addr_err = mon_addr_err; fr_pix_err = mon_pix_err;
                mon_lines = 0; mon_active = 0; mon_vsync_lines = 0;
                mon_fetch_err = 0; mon_slot_err = 0; mon_addr_err = 0; mon_pix_err = 0;
                frames = frames + 1;
                mon_base = u1.page ? FB1_WORD19 : FB0_WORD19;
                -> frame_start;
            end
        end
    end
    3'd1: begin                                            // this edge is E2: MA holds VA
        fetched_now = u1.de;
        if (u1.de) begin
            mon_fetches = mon_fetches + 1;
            fetch_addr = ma_p;
            if (u1.v == 0 && u1.h == 0) first_fetch_ma = ma_p;
            // (in the part frame after reset the first slot may start too late to fetch, and
            // the addresses are then one behind until the frame start: counted, not printed)
            if (ma_p !== mon_base + u1.v * NTSC_H_ACTIVE + u1.h) begin
                mon_addr_err = mon_addr_err + 1;
                if (mon_addr_err < 5 && frames > 0) $display("%0t MON: fetch address %h, expected %h (v=%0d h=%0d)", $time, ma_p, mon_base + u1.v*NTSC_H_ACTIVE + u1.h, u1.v, u1.h);
            end
        end
    end
    default: ;
    endcase
end

// ---- video pins -------------------------------------------------------------------
// At a clock edge where u1.ph == n the pins still show the interval Fn.  The luminance pins
// come straight from CPLD2's pixel register.  The chroma pins are registered, so in Fn they
// show the pixel and the subcarrier phase of the interval before.  cur_word is the word
// CPLD2 latched at the last E4 (zero outside the fetch): in the 320-wide mode its upper
// byte is on show in F4..F7 and its lower byte in F0..F3 of the next slot; in the 640-wide
// mode the four nibbles take two fast clocks each from F4.  mon_mono and mon_hires are set
// by the tests along with the GPIO register (with pix_check off across the change).
reg        mon_mono = 0, mon_hires = 0;
reg [15:0] cur_word = 16'h0000;
reg [7:0]  shown, shown_q = 8'h00;
reg [2:0]  ph_q = 3'd0;
reg        q_valid = 0, on_q, w_q;
real       t_hs_pin = 0;                    // leading edge of HSYNC at the pin
integer    n_colour = 0, n_grey = 0;        // intervals checked with and without chroma (non-vacuity)
// the burst may only be on for NTSC_BURST_SLOTS slots from BURST_START; one slot of
// guard each side, where the chroma pins are left to the burst monitor
reg        burst_zone;
always @(posedge fclk) if (sysreset_n) begin
    if (!mon_hires) shown = (u1.ph >= 3'd4) ? cur_word[15:8] : cur_word[7:0];
    else case (u1.ph[2:1])
        2'd2:    shown = {4'd0, cur_word[15:12]};
        2'd3:    shown = {4'd0, cur_word[11:8]};
        2'd0:    shown = {4'd0, cur_word[7:4]};
        default: shown = {4'd0, cur_word[3:0]};
    endcase
    burst_zone = ($realtime - t_hs_pin > (NTSC_BURST_START - 1) * 8 * T_FCLK) &&
                 ($realtime - t_hs_pin < (BURST_END + 1) * 8 * T_FCLK);
    if (pix_check) begin
        if (luma !== shown[3:0]) begin
            mon_pix_err = mon_pix_err + 1;
            if (mon_pix_err < 5) $display("%0t MON: luminance %h expected %h (v=%0d h=%0d ph=%0d)", $time, luma, shown[3:0], u1.v, u1.h, u1.ph);
        end
        if (q_valid && !burst_zone) begin
            on_q = shown_q[4] & ~mon_mono & ~mon_hires;
            w_q  = (ph_q + shown_q[7:5]) >> 2;             // bit 2 of subcarrier phase + hue
            if (chroma !== {on_q & w_q, ~on_q | w_q, ~on_q | w_q}) begin
                mon_pix_err = mon_pix_err + 1;
                if (mon_pix_err < 5) $display("%0t MON: chroma %b for pixel %h at phase %0d (v=%0d h=%0d)", $time, chroma, shown_q, ph_q, u1.v, u1.h);
            end
            if (on_q) n_colour = n_colour + 1; else n_grey = n_grey + 1;
        end
    end
    shown_q = shown; ph_q = u1.ph; q_valid = 1;
    if (u1.ph == 3'd3)                                     // this edge is E4: CPLD2 latches the word
        cur_word = fetched_now ? {sram_hi.mem[fetch_addr], sram_lo.mem[fetch_addr]} : 16'h0000;
end

// ---- burst and composite sync ---------------------------------------------------------
// A line is taken from one leading edge of HSYNC to the next (VSYNC changes on that edge, so
// it is constant across such a line).  The burst is counted as rising edges of the C pin in
// the 40 slots after the edge, which end before the picture begins.  Expected: BURST_CYCLES
// of them, the first NTSC_BURST_START slots and five fast clocks after the edge inside
// CPLD1 (the burst is switched on at E1 with half a cycle low first), none on a VSYNC line
// and none with MONO.
integer    burst_err = 0, burst_lines = 0, noburst_lines = 0, csync_err = 0;
integer    b_n = 0;
real       b_first = 0;
reg        line_vs = 0, burst_check = 0, hv_q = 0;
always @(posedge chroma[2]) if ($realtime - t_hs_pin < 40 * 8 * T_FCLK) begin
    if (b_n == 0) b_first = $realtime - t_hs_pin;
    b_n = b_n + 1;
end
always @(negedge hsync_p) if (sysreset_n) begin
    if (burst_check) begin
        if (line_vs || mon_mono) begin
            noburst_lines = noburst_lines + 1;
            if (b_n != 0) begin
                burst_err = burst_err + 1;
                if (burst_err < 5) $display("%0t MON: %0d burst cycles on a line that should have none (vsync=%b mono=%b)", $time, b_n, line_vs, mon_mono);
            end
        end else begin
            burst_lines = burst_lines + 1;
            if (b_n != BURST_CYCLES || b_first < (NTSC_BURST_START * 8 + 5) * T_FCLK - T_PIN - 1.0
                                    || b_first > (NTSC_BURST_START * 8 + 5) * T_FCLK - T_PIN + 1.0) begin
                burst_err = burst_err + 1;
                if (burst_err < 5) $display("%0t MON: burst of %0d cycles, first rising edge %0.1f ns after HSYNC (expected %0d cycles at %0.1f ns)",
                                            $time, b_n, b_first, BURST_CYCLES, (NTSC_BURST_START * 8 + 5) * T_FCLK - T_PIN);
            end
        end
    end
    b_n = 0; t_hs_pin = $realtime;
    #100 line_vs = ~vsync_p;                               // VSYNC (active low at the pin) for the line now starting
end
// CSYNC is HSYNC xor VSYNC, registered once in CPLD2, low for sync
always @(posedge fclk) if (sysreset_n) begin
    if ($time > 2000 && csync_n !== ~hv_q) begin
        csync_err = csync_err + 1;
        if (csync_err < 5) $display("%0t MON: CSYNC %b with HSYNC xor VSYNC %b", $time, csync_n, hv_q);
    end
    hv_q <= hsync_p ^ vsync_p;                             // both active low: the xor is the same
end

// ---- audio pulse monitor ----------------------------------------------------------------
// Every pulse on the audio pin is measured in fast clocks.  It must be (value + 1) wide, where
// value is what the test last wrote (aud_next), or what it wrote before that (aud_expect) if
// the write came too late for this count; and it must end when AUDSTEP does (seen at CPLD2's
// pin, one clock later on the audio pin).
reg [7:0]  aud_expect = 8'h00, aud_next = 8'h00;
reg        aud_q = 0, aud_step_q = 0;
integer    aud_w = 0, aud_last_w = 0, aud_checked = 0, aud_bad = 0, aud_wmin = 1000, aud_wmax = 0;
real       t_a0;
event      aud_pulse_done;
always @(posedge fclk) if (sysreset_n) begin
    aud_q <= audio; aud_step_q <= audstep;
    if (audio) aud_w = aud_w + 1;
    if (aud_q & ~audio) begin
        aud_last_w = aud_w; aud_w = 0; aud_checked = aud_checked + 1;
        if (aud_last_w == aud_next + 1) aud_expect = aud_next;
        if (aud_last_w != aud_expect + 1) begin
            aud_bad = aud_bad + 1;
            if (aud_bad < 8) $display("%0t MON: audio pulse of %0d clocks, expected %0d (or %0d)", $time, aud_last_w, aud_expect + 1, aud_next + 1);
        end
        -> aud_pulse_done;
    end
end
// the pin must be low whenever CPLD2 has seen AUDSTEP low for a clock
reg        aud_step_p_q = 0;
always @(posedge fclk) if (sysreset_n) begin
    aud_step_p_q <= audstep_p;
    #(T_PIN + 1.0);
    if (!aud_step_p_q && audio !== 1'b0) begin
        aud_bad = aud_bad + 1;
        if (aud_bad < 8) $display("%0t MON: audio pin high outside the count", $time);
    end
end
task aud_pulse; output integer w; begin @(aud_pulse_done); w = aud_last_w; end endtask
task aud_write; input [7:0] v; begin
    aud_next = v;
    cpu.write_word(io_addr(IO_AUDIO_OFF), {8'h00, v});
    if (cpu.last_clocks < aud_wmin) aud_wmin = cpu.last_clocks;
    if (cpu.last_clocks > aud_wmax) aud_wmax = cpu.last_clocks;
end endtask

// ---- test bookkeeping --------------------------------------------------------------
integer errors = 0, test_errors = 0, tests_run = 0, tests_failed = 0;
reg [8*96:1] test_name;

task begin_test; input [8*96:1] name; begin
    test_name = name; test_errors = 0; tests_run = tests_run + 1;
    $display("---- test %0d: %0s", tests_run, name);
end endtask

task end_test; begin
    if (test_errors == 0) $display("PASS: %0s", test_name);
    else begin $display("FAIL: %0s (%0d errors)", test_name, test_errors); tests_failed = tests_failed + 1; end
end endtask

task check; input cond; input [8*96:1] msg; begin
    if (!cond) begin
        errors = errors + 1; test_errors = test_errors + 1;
        $display("%0t   ERROR: %0s", $time, msg);
    end
end endtask

task check_eq; input [31:0] got; input [31:0] exp; input [8*64:1] msg; begin
    if (got !== exp) begin
        errors = errors + 1; test_errors = test_errors + 1;
        $display("%0t   ERROR: %0s: got %h expected %h", $time, msg, got, exp);
    end
end endtask

// Expected length of a slot-aligned (RAM/IO) cycle as a function of the fast phase of
// S0.  Derived from the slot schedule: AS is low a strobe delay and a pin delay after S2;
// it is sampled at E4; DTACK is seen at the following falling edge; the cycle ends at E0.
function integer exp_ram_clocks; input integer phase; begin
    case (phase)
    0: exp_ram_clocks = 4;      // serviced this slot, zero wait
    2: exp_ram_clocks = 7;      // S2 is E4 itself, so AS is low after the decision -> next slot
    4: exp_ram_clocks = 6;      // next slot
    6: exp_ram_clocks = 5;      // serviced this slot, DTACK seen at E5
    default: exp_ram_clocks = -1;
    endcase
end endfunction

// 68681 register offsets (byte registers at odd addresses; board_params.vh only carries CPLD blocks)
localparam [4:0] DUART_SRA_OFFSET = 5'd3, DUART_TBA_OFFSET = 5'd7, DUART_RBA_OFFSET = 5'd7;

// flash command constants, as spec/board.json "flash" / generated/hw.h define them
// (board_params.vh does not carry the flash section): chip byte address N = ROM_BASE + 2N

// flash helpers: word i of the ROM window across the two byte lanes
function [15:0] rom_word; input [18:0] i; begin rom_word = {flash_hi.mem[i], flash_lo.mem[i]}; end endfunction
task set_rom; input [18:0] i; input [15:0] v; begin flash_hi.mem[i] = v[15:8]; flash_lo.mem[i] = v[7:0]; end endtask
reg oe_low_seen = 0;                       // ROMOE asserted since last cleared (for the write test)
always @(negedge romoe_n) oe_low_seen = 1;

// address helpers
function [23:0] io_addr;  input [3:0] off; begin io_addr = IO_BASE + {off, 1'b0}; end endfunction
function [23:0] sw_addr;  input [3:0] off; begin sw_addr = SWITCHES_BASE + {off, 1'b0}; end endfunction

// ---- peripheral stimulus tasks -------------------------------------------------------
task ps2_send_frame; input [10:0] frame; integer i; begin   // bit 0 (start) first
    for (i = 0; i < 11; i = i + 1) begin
        ps2_dat_drv = frame[i];
        #10000; ps2_clk_drv = 0;
        #40000; ps2_clk_drv = 1;
        #30000;
    end
    ps2_dat_drv = 1;
end endtask

task ps2_send; input [7:0] b; input good_parity; reg p; begin
    p = ~(^b);                              // odd parity
    if (!good_parity) p = ~p;
    ps2_send_frame({1'b1, p, b, 1'b0});
end endtask

task ps2_send_partial; input integer nbits; integer i; begin   // start + some data bits, then silence
    for (i = 0; i < nbits; i = i + 1) begin
        ps2_dat_drv = (i == 0) ? 0 : 1;
        #10000; ps2_clk_drv = 0;
        #40000; ps2_clk_drv = 1;
        #30000;
    end
    ps2_dat_drv = 1;
end endtask


// The keyboard's side of a host-to-device frame.  After the host's request (data low with
// the clock released) it makes eleven clock pulses of 40 us low and 40 us high, takes a bit
// from the data line at each of the first ten rising edges (eight data bits, parity, stop)
// and pulls the data line low itself through the eleventh pulse: the acknowledge.
reg [9:0] kbd_rx = 10'd0;
reg       kbd_rx_done = 1'b0;
event     kbd_rx_go;
always @(kbd_rx_go) begin : kbd_rx_frame
    integer j;
    kbd_rx_done = 1'b0;
    #500000;                                    // the keyboard starts clocking 0.5 ms after the request
    for (j = 0; j < 11; j = j + 1) begin
        ps2_clk_drv = 0;
        #40000;
        if (j < 10) kbd_rx[j] = ps2_dat;        // taken at the rising edge
        ps2_clk_drv = 1;
        #20000;
        if (j == 9) ps2_dat_drv = 0;            // acknowledge, before the eleventh pulse
        #20000;
    end
    ps2_dat_drv = 1;
    kbd_rx_done = 1'b1;
end

// The BIOS's side (fw/kbd.c): clock low for 350 us, data low, clock released, then a new bit
// about 10 us after each of the keyboard's falling edges.  GPIO bit 0 is the clock, bit 1 the
// data, of port A (PS2SEL 0); bit 7 (PS2INH) holds port B quiet throughout.
task host_send_ps2; input [7:0] b; reg [9:0] bits; integer j; begin
    bits = {1'b1, ~(^b), b};
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0082);
    #350000;
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0080);
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0081);
    -> kbd_rx_go;
    for (j = 0; j < 10; j = j + 1) begin
        @(negedge ps2_clk);
        #10000;
        cpu.write_word(io_addr(IO_GPIO_OFF), bits[j] ? 16'h0083 : 16'h0081);
    end
    @(negedge ps2_clk);                         // the eleventh pulse
    #10000;
end endtask

// ---- the tests -------------------------------------------------------------------
integer i, j, k, n;
reg [15:0] w;
reg [23:0] addr;
reg [15:0] exp;
integer t0;

initial begin
    // memory contents
    for (i = 0; i < 524288; i = i + 1) begin w = (i * 16'h1F3) ^ 16'hA5C3; flash_hi.mem[i] = w[15:8]; flash_lo.mem[i] = w[7:0]; end
    set_rom(0, 16'h0000); set_rom(1, 16'h4000);            // SSP 0x00004000
    set_rom(2, 16'h00E0); set_rom(3, 16'h0100);            // PC  0xE00100
    for (i = 0; i < 524288; i = i + 1) begin
        sram_hi.mem[i] = (i * 7 + 3) & 8'hFF;
        sram_lo.mem[i] = (i * 13 + 5) & 8'hFF;
    end
    sram_hi.mem[0] = 8'h12; sram_lo.mem[0] = 8'h34;

    if ($test$plusargs("vcd")) begin                       // first 2 ms unless +vcd_all (huge)
        $dumpfile("build/tb_system.vcd");
        $dumpvars(0, tb_system);
    end

    #500 sysreset_n = 1;
    #200;

    // ------------------------------------------------------------------ 0
    begin_test("CPUCLK runs during reset");
    check(reset_clk_edges >= 5, "at least 5 CPUCLK rising edges in the 500 ns of reset");
    end_test;

    // ------------------------------------------------------------------ 1
    begin_test("reset vector fetch via overlay, then overlay clear");
    check(u1.overlay === 1'b1, "overlay set after reset");
    cpu.read_word(24'h000000); check_eq(cpu.last_data, 16'h0000, "vector word 0 (SSP hi)");
    check(cpu.last_status == 0, "DTACK on overlay read");
    cpu.read_word(24'h000002); check_eq(cpu.last_data, 16'h4000, "vector word 1 (SSP lo)");
    cpu.read_word(24'h000004); check_eq(cpu.last_data, 16'h00E0, "vector word 2 (PC hi)");
    cpu.read_word(24'h000006); check_eq(cpu.last_data, 16'h0100, "vector word 3 (PC lo)");
    check_eq(cpu.last_clocks, 4, "overlay ROM read is 4 clocks");
    check(u1.overlay === 1'b1, "overlay still set after RAM-region reads");
    cpu.write_word(24'h000000, 16'hBEEF);                  // write under overlay: DTACK, ignored
    #30;
    check(cpu.last_status == 0, "DTACK on write under overlay");
    check_eq(cpu.last_clocks, 4, "write under overlay is 4 clocks");
    check(sram_hi.mem[0] == 8'h12 && sram_lo.mem[0] == 8'h34, "write under overlay ignored");
    check(flash_hi.writes == 0 && flash_lo.writes == 0, "write under overlay does not pulse ROMWE");
    cpu.read_word(24'hE00100);                             // first real ROM access clears the overlay
    check_eq(cpu.last_data, rom_word(19'h0080), "ROM word at E00100");
    #100;
    check(u1.overlay === 1'b0, "overlay cleared after ROM-region access");
    cpu.read_word(24'h000000); check_eq(cpu.last_data, 16'h1234, "RAM visible at 0 after overlay clear");
    end_test;

    // ------------------------------------------------------------------ 2
    begin_test("RAM word/byte read/write at all four S0 alignments");
    for (n = 0; n < 2; n = n + 1) begin
        cpu.t_rel = (n == 0) ? 0.0 : 60.0;                 // write-data release: fastest and slowest
        cpu.read_word(24'h001000);                         // realign: serviced cycles end at E0
        for (k = 0; k < 4; k = k + 1) begin
            addr = 24'h002000 + k * 16 + n * 256;
            w    = 16'hC0DE + k * 16'h1111 + n;
            cpu.idle(k);
            cpu.write_word(addr, w);
            #30;                                           // let WE rise and the SRAM model write
            check(cpu.last_status == 0, "DTACK on RAM write");
            check_eq(cpu.last_s0_fast, 2*k, "write S0 fast phase");
            check_eq(cpu.last_clocks, exp_ram_clocks(2*k), "write cycle clocks");
            cpu.read_word(24'h001000);                     // realign to E0 again
            check(sram_hi.mem[addr[17:1]] == w[15:8] && sram_lo.mem[addr[17:1]] == w[7:0], "word written to SRAM");
            cpu.idle(k);
            cpu.read_word(addr);
            check_eq(cpu.last_s0_fast, 2*k, "read S0 fast phase");
            check_eq(cpu.last_clocks, exp_ram_clocks(2*k), "read cycle clocks");
            check_eq(cpu.last_data, w, "word read back");
            cpu.idle(k);
            cpu.write_byte(addr + 3, 8'h5A ^ k);           // odd address: lower byte of word 1
            #30;
            check_eq(cpu.last_clocks, exp_ram_clocks(2*k), "byte write clocks");
            cpu.read_word(24'h001000);
            check(sram_lo.mem[addr[17:1] + 1] == (8'h5A ^ k), "odd byte written");
            check(sram_hi.mem[addr[17:1] + 1] == (((addr[17:1]+1) * 7 + 3) & 8'hFF), "even byte untouched");
            cpu.idle(k);
            cpu.write_byte(addr + 2, 8'hA5 ^ k);           // even address: upper byte
            #30;
            cpu.read_word(24'h001000);
            check(sram_hi.mem[addr[17:1] + 1] == (8'hA5 ^ k), "even byte written");
            cpu.idle(k);
            cpu.read_byte(addr + 2); check_eq(cpu.last_data, 8'hA5 ^ k, "even byte read");
            cpu.idle(k);
            cpu.read_byte(addr + 3); check_eq(cpu.last_data, 8'h5A ^ k, "odd byte read");
            check_eq(cpu.last_clocks, exp_ram_clocks(2*k), "byte read clocks");
        end
    end
    cpu.t_rel = 0.0;
    // back-to-back writes and reads (as MOVEM would do)
    for (k = 0; k < 8; k = k + 1) cpu.write_word(24'h003000 + 2*k, 16'h1000 + k);
    for (k = 0; k < 8; k = k + 1) begin
        cpu.read_word(24'h003000 + 2*k);
        check_eq(cpu.last_data, 16'h1000 + k, "back-to-back word");
        check_eq(cpu.last_clocks, 4, "back-to-back aligned cycle is 4 clocks");
    end
    end_test;

    // ------------------------------------------------------------------ 2b (spec rev 4)
    begin_test("RAM above 256 KB: 1 MB decode, MA18..17 from CPLD2, no aliasing");
    cpu.t_rel = 0.0;
    // one word in each 256 KB quarter: the CPLD1 bits alone would alias them
    cpu.write_word(24'h000100, 16'h0A0A);
    cpu.write_word(24'h040100, 16'h1B1B);
    cpu.write_word(24'h080100, 16'h2C2C);
    cpu.write_word(24'h0C0100, 16'h3D3D);
    check(cpu.last_status == 0 && cpu.last_clocks <= 7, "write at 0xC0100 serviced");
    #30;                                                   // let WE rise and the SRAM model write
    check(sram_hi.mem[19'h00080] == 8'h0A && sram_lo.mem[19'h00080] == 8'h0A, "0x00100 landed at SRAM word 0x00080");
    check(sram_hi.mem[19'h20080] == 8'h1B && sram_lo.mem[19'h20080] == 8'h1B, "0x40100 landed at SRAM word 0x20080");
    check(sram_hi.mem[19'h40080] == 8'h2C && sram_lo.mem[19'h40080] == 8'h2C, "0x80100 landed at SRAM word 0x40080");
    check(sram_hi.mem[19'h60080] == 8'h3D && sram_lo.mem[19'h60080] == 8'h3D, "0xC0100 landed at SRAM word 0x60080");
    cpu.read_word(24'h000100); check_eq(cpu.last_data, 16'h0A0A, "read back 0x00100");
    cpu.read_word(24'h040100); check_eq(cpu.last_data, 16'h1B1B, "read back 0x40100 (differs from 0x00100: no aliasing)");
    cpu.read_word(24'h080100); check_eq(cpu.last_data, 16'h2C2C, "read back 0x80100");
    cpu.read_word(24'h0C0100); check_eq(cpu.last_data, 16'h3D3D, "read back 0xC0100");
    // top of the array, word and bytes, at two alignments
    for (k = 0; k < 2; k = k + 1) begin
        cpu.idle(k);
        cpu.write_word(24'h0FFFFE, 16'hBEEF ^ k);
        check(cpu.last_status == 0, "write at the top word of RAM serviced");
        #30;
        check(sram_hi.mem[19'h7FFFF] == 8'hBE && sram_lo.mem[19'h7FFFF] == (8'hEF ^ k), "top word in SRAM");
        cpu.read_word(24'h0FFFFE);  check_eq(cpu.last_data, 16'hBEEF ^ k, "top word read back");
        cpu.write_byte(24'h0FFFFF, 8'h77 ^ k);                 // odd: lower byte
        #30;
        check(sram_lo.mem[19'h7FFFF] == (8'h77 ^ k) && sram_hi.mem[19'h7FFFF] == 8'hBE, "odd byte at top written, even untouched");
        cpu.write_byte(24'h080000, 8'h99 ^ k);                 // even: upper byte, first word of the upper half
        #30;
        check(sram_hi.mem[19'h40000] == (8'h99 ^ k), "even byte at 0x80000 written");
        cpu.read_byte(24'h0FFFFF); check_eq(cpu.last_data, 8'h77 ^ k, "odd byte at top read back");
        cpu.read_byte(24'h080000); check_eq(cpu.last_data, 8'h99 ^ k, "even byte at 0x80000 read back");
        exp = {sram_hi.mem[19'h5FFFF], sram_lo.mem[19'h5FFFF]};
        check(exp == ((((19'h5FFFF * 7 + 3) & 8'hFF) << 8) | ((19'h5FFFF * 13 + 5) & 8'hFF)), "SRAM word 0x5FFFF still holds its init pattern");
        cpu.read_word(24'h0BFFFE); check_eq(cpu.last_data, exp, "untouched word at 0xBFFFE reads its init pattern");
    end
    // the framebuffer pages live in the top quarter: a CPU write there is what the fetch sees
    cpu.write_word(FB0_ADDR, 16'h5AA5);
    #30;
    check(sram_hi.mem[FB0_WORD19] == 8'h5A && sram_lo.mem[FB0_WORD19] == 8'hA5, "page 0 word 0 written at SRAM word {FB_PAGE_HI,FB_PAGE0_WORD}");
    check_eq(mahi_err, 0, "MA18..17 edge/value checks clean so far");
    end_test;

    // ------------------------------------------------------------------ 3
    begin_test("ROM reads take 4 clocks at any alignment");
    for (k = 0; k < 4; k = k + 1) begin
        cpu.read_word(24'h001000);                         // realign to E0
        cpu.idle(k);
        cpu.read_word(24'hE00000 + 2 * (16'h100 + k));
        check_eq(cpu.last_s0_fast, 2*k, "ROM S0 fast phase");
        check_eq(cpu.last_clocks, 4, "ROM cycle clocks");
        check_eq(cpu.last_data, rom_word(19'h100 + k), "ROM data");
        cpu.read_byte(24'hE00000 + 2 * (16'h200 + k) + 1);
        check_eq(cpu.last_data, rom_word(19'h200 + k) & 16'h00FF, "ROM odd byte");
        check_eq(cpu.last_clocks, 4, "ROM byte cycle clocks");
    end
    // a stray write to ROM: DTACK in 4 clocks, one WE pulse per lane, OE high throughout,
    // and the array untouched (no command sequence)
    k = flash_hi.writes; n = flash_lo.writes;
    w = rom_word(19'h100);
    oe_low_seen = 0;
    cpu.write_word(24'hE00200, 16'h0000);
    #60;
    check(cpu.last_status == 0, "DTACK on ROM write");
    check_eq(cpu.last_clocks, 4, "ROM write is 4 clocks");
    check(flash_hi.writes == k + 1 && flash_lo.writes == n + 1, "one ROMWE pulse per lane");
    check(oe_low_seen == 0, "ROMOE stayed high during the write cycle");
    check(flash_hi.min_twp >= 40 && flash_lo.min_twp >= 40, "ROMWE pulse >= 40 ns");
    check_eq(rom_word(19'h100), w, "stray write did not change the array");
    cpu.read_word(24'hE00200); check_eq(cpu.last_data, rom_word(19'h100), "ROM reads back after stray write");
    end_test;

    // ------------------------------------------------------------------ 3b
    begin_test("flash: software ID, program a word, sector erase, program again");
    // software ID
    cpu.write_word(FLASH_CMD1, 16'hAAAA); cpu.write_word(FLASH_CMD2, 16'h5555); cpu.write_word(FLASH_CMD1, 16'h9090);
    cpu.read_word(ROM_BASE);     check_eq(cpu.last_data, {FLASH_MFR_ID, FLASH_MFR_ID}, "manufacturer ID on both lanes");
    cpu.read_word(ROM_BASE + 2); check_eq(cpu.last_data, {FLASH_DEV_ID, FLASH_DEV_ID}, "device ID on both lanes");
    cpu.write_word(ROM_BASE, 16'hF0F0);
    cpu.read_word(ROM_BASE);     check_eq(cpu.last_data, rom_word(0), "array visible again after reset command");
    // program (clears bits only): word 0x1200 of the window, in chip sector 1
    addr = ROM_BASE + 24'h002400;
    exp  = rom_word(addr[19:1]) & 16'h0F0F;
    k = flash_hi.programs;
    cpu.write_word(FLASH_CMD1, 16'hAAAA); cpu.write_word(FLASH_CMD2, 16'h5555); cpu.write_word(FLASH_CMD1, 16'hA0A0);
    cpu.write_word(addr, exp);
    n = 0;
    cpu.read_word(addr);
    while (cpu.last_data !== exp && n < 200) begin n = n + 1; cpu.read_word(addr); end
    check(n > 0, "busy status seen while programming");
    check(n < 200, "programming completed");
    check_eq(cpu.last_data, exp, "programmed word reads back");
    check(flash_hi.programs == k + 1, "one program operation");
    w = ((addr[19:1] + 1) * 16'h1F3) ^ 16'hA5C3;
    check_eq(rom_word(addr[19:1] + 1), w, "neighbour untouched");
    // sector erase: chip sector 1 = CPU 0xE02000..0xE03FFF
    cpu.write_word(FLASH_CMD1, 16'hAAAA); cpu.write_word(FLASH_CMD2, 16'h5555); cpu.write_word(FLASH_CMD1, 16'h8080);
    cpu.write_word(FLASH_CMD1, 16'hAAAA); cpu.write_word(FLASH_CMD2, 16'h5555); cpu.write_word(addr, 16'h3030);
    #100;                                                  // WE rises after DS negates, after the task returns
    check(flash_hi.busy && flash_lo.busy, "both lanes busy after the erase command");
    n = 0;
    cpu.read_word(addr);
    while (cpu.last_data !== 16'hFFFF && n < 200000) begin n = n + 1; cpu.read_word(addr); end
    check(n < 200000, "erase completed");
    check(rom_word(19'h1000) == 16'hFFFF && rom_word(19'h1FFF) == 16'hFFFF, "whole sector erased");
    check(rom_word(19'h0FFF) != 16'hFFFF && rom_word(19'h2000) != 16'hFFFF, "neighbouring sectors untouched");
    check(rom_word(0) == 16'h0000 && rom_word(1) == 16'h4000, "sector 0 (vectors) untouched");
    // program the full value back
    cpu.write_word(FLASH_CMD1, 16'hAAAA); cpu.write_word(FLASH_CMD2, 16'h5555); cpu.write_word(FLASH_CMD1, 16'hA0A0);
    cpu.write_word(addr, 16'h1234);
    n = 0; cpu.read_word(addr);
    while (cpu.last_data !== 16'h1234 && n < 200) begin n = n + 1; cpu.read_word(addr); end
    check_eq(cpu.last_data, 16'h1234, "word programmed after erase");
    check(flash_hi.errors == 0 && flash_lo.errors == 0, "no flash write-timing violations");
    end_test;

    // ------------------------------------------------------------------ 4
    begin_test("BERR on unmapped, VPA on IACK");
    cpu.read_word(24'h800000);  check(cpu.last_status == 1, "BERR on read of 0x800000");
    cpu.write_word(24'h100000, 16'h0000); check(cpu.last_status == 1, "BERR on write just above RAM (1 MB)");
    cpu.read_word(24'hDFFFFE);  check(cpu.last_status == 1, "BERR just below ROM");
    cpu.read_word(24'hEFFFFE);  check(cpu.last_status == 0, "top of the 1 MB ROM window is mapped");
    cpu.read_word(24'hF30000);  check(cpu.last_status == 1, "BERR just above DUART");
    cpu.read_word(24'hFFFFF3);  check(cpu.last_status == 2, "VPA on IACK level 1");
    cpu.read_word(24'hFFFFFF);  check(cpu.last_status == 2, "VPA on IACK level 7");
    cpu.read_word(24'h0FFFFE);  check(cpu.last_status == 0, "top of RAM (1 MB) is mapped");
    cpu.read_word(24'hF1FFFE);  check(cpu.last_status == 0, "SWITCHES read gets DTACK");
    end_test;

    // ------------------------------------------------------------------ 5
    begin_test("IO register write/read, ID, pins, NMI");
    cpu.read_word(io_addr(IO_ID_OFF));      check_eq(cpu.last_data, ID_VALUE, "ID register");
    cpu.read_word(io_addr(IO_INTEN_OFF));   check_eq(cpu.last_data, 16'h0000, "INTEN is write-only (reads 0)");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h003F, "SDIO reset: all six card lines released, read high");
    cpu.read_word(io_addr(IO_GPIO_OFF));    check_eq(cpu.last_data, 16'h0000, "GPIO is write-only (reads 0)");
    cpu.read_word(24'hF0000C);              check_eq(cpu.last_data, 16'h0000, "former USERIO offset reads 0 (rev 7)");
    check(sd_lines === 6'h3F, "SDIO reset value on the pins (released)");
    check(ps2_clk === 1'b1 && ps2_dat === 1'b1 && led === 2'b00, "GPIO reset value on the pins");
    cpu.write_word(io_addr(IO_INTEN_OFF), 16'hFFFF);
    cpu.read_word(io_addr(IO_INTEN_OFF));   check_eq(cpu.last_data, 16'h0000, "INTEN still reads 0 after write");
    check_eq(u2.inten, 4'hF, "INTEN written (4 bits)");
    cpu.write_word(io_addr(IO_INTEN_OFF), 16'h0000);
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'hFFFF);
    check(led === 2'b11, "LEDs follow GPIO");
    aud_expect = 8'h00; aud_next = 8'h00;    // reset value: a pulse of one fast clock in every period
    aud_pulse(n);
    check_eq(n, 1, "AUDIO resets to 0 (one-clock pulses); GPIO does not reach the audio pin");
    check_eq(u2.gpio, 8'hFF, "GPIO holds eight bits (MONO 2, HIRES 5, PS2SEL 6, PS2INH 7)");
    @(negedge audstep_p); #(16 * T_FCLK);
    cpu.read_word(io_addr(IO_AUDIO_OFF));   check_eq(cpu.last_data, 16'h0000, "AUDIO reads its value between counts (0 after reset)");
    cpu.read_word(io_addr(IO_AUDCTL_OFF));  check_eq(cpu.last_data, 16'h0000, "AUDCTL is write-only (reads 0)");
    cpu.read_word(io_addr(IO_GPIO_OFF));    check_eq(cpu.last_data, 16'h0000, "GPIO reads 0");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0000);        // pull PS/2 lines low, LEDs off
    #100;                                                  // (the clock drive is registered)
    check(ps2_clk === 1'b0 && ps2_dat === 1'b0 && led === 2'b00, "PS/2 open-drain pulled low (port A: PS2SEL is 0)");
    check(ps2b_clk === 1'b1 && ps2b_dat === 1'b1, "port B's lines are left alone");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2CLK_BIT] == 0 && cpu.last_data[INTSTAT_PS2DAT_BIT] == 0, "INTSTAT shows PS/2 pins low");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);
    #100;
    check(ps2_clk === 1'b1 && ps2_dat === 1'b1, "PS/2 lines released");
    cpu.write_word(24'hF0000C, 16'h000A);                  // former USERIO: ignored
    cpu.read_word(24'hF0000C);              check_eq(cpu.last_data, 16'h0000, "former USERIO offset ignores writes");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[12] == 0 && cpu.last_data[8] == 0 && cpu.last_data[INTSTAT_DUARTIRQ_BIT] == 0, "INTSTAT bits 12 (once PALJMP) and 8 (once SDMISO) read 0");
    // IO cycles are slot aligned like RAM
    cpu.read_word(24'h001000);
    for (k = 0; k < 4; k = k + 1) begin
        cpu.idle(k);
        cpu.read_word(io_addr(IO_ID_OFF));
        check_eq(cpu.last_clocks, exp_ram_clocks(2*k), "IO cycle clocks");
        check_eq(cpu.last_data, ID_VALUE, "ID at every alignment");
    end
    // mirror: A5..A15 ignored
    cpu.read_word(io_addr(IO_ID_OFF) + 24'h00FFF0); check_eq(cpu.last_data, ID_VALUE, "IO mirror");
    // NMI button
    nmibtn = 1; #200; check_eq(ipl_n, 3'b000, "IPL = 7 while NMI pressed");
    nmibtn = 0; #200; check_eq(ipl_n, 3'b111, "IPL idle");
    end_test;

    // ------------------------------------------------------------------ 6
    begin_test("soft switch PAGE1 -> VA reload at next frame");
    check(u1.page === 1'b0, "page 0 after reset");
    cpu.write_word(sw_addr(SW_PAGE1_OFF), 16'h0000);
    check(cpu.last_status == 0 && cpu.last_clocks == 4, "switch write is an immediate 4-clock cycle");
    #100;
    check(u1.page === 1'b1, "PAGE flop set");
    @(frame_start);
    @(line_start);                                         // line 0 fetched
    check_eq(first_fetch_ma, FB1_WORD19, "first fetch of the frame from page 1 (incl. MA18..17)");
    check_eq(fr_addr_err, 0, "fetch addresses before the switch (page 0) were right");
    cpu.write_word(sw_addr(SW_PAGE0_OFF), 16'h0000);
    #100;
    check(u1.page === 1'b0, "PAGE flop cleared");
    @(frame_start);
    @(line_start);
    check_eq(first_fetch_ma, FB0_WORD19, "first fetch of the frame from page 0 again");
    check_eq(fr_addr_err, 0, "fetch addresses during the page-1 frame were right");
    end_test;

    // ------------------------------------------------------------------ 7
    begin_test("one full frame: fetches, lines, syncs, luminance and chroma pins, burst");
    // put a recognisable pattern into line 5 of page 0 through the bus
    for (k = 0; k < 16; k = k + 1) cpu.write_word(FB0_ADDR + 5*320 + 2*k, {8'hE0 + k, 8'h03 + k});
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    cpu.write_word(io_addr(IO_INTSTAT_OFF), 16'hFFFF);     // clear VBLANK/HSYNC flags
    @(frame_start);
    pix_check = 1; burst_check = 1;
    n_colour = 0; n_grey = 0; burst_lines = 0; noburst_lines = 0;
    @(frame_start);
    pix_check = 0; burst_check = 0;
    check_eq(fr_lines, NTSC_V_TOTAL, "lines per frame");
    check_eq(fr_active, NTSC_V_ACTIVE, "active lines (160 fetches each)");
    check_eq(fr_vsync_lines, NTSC_V_SYNC_END - NTSC_V_SYNC_START, "VSYNC lines");
    check_eq(fr_fetch_err, 0, "no line with a wrong fetch count");
    check_eq(fr_slot_err, 0, "every line has H_TOTAL slots");
    check_eq(fr_addr_err, 0, "every fetch address correct");
    check_eq(fr_pix_err, 0, "luminance and chroma pins match the SRAM contents on every fast clock");
    check(n_colour > 100000 && n_grey > 100000, "pixels with and without colour were both checked");
    check_eq(burst_err, 0, "burst: 10 cycles at the right place on every line outside VSYNC, none inside");
    check_eq(burst_lines, NTSC_V_TOTAL - (NTSC_V_SYNC_END - NTSC_V_SYNC_START), "lines with a burst");
    check_eq(noburst_lines, NTSC_V_SYNC_END - NTSC_V_SYNC_START, "VSYNC lines without one");
    check_eq(csync_err, 0, "CSYNC is HSYNC xor VSYNC");
    check(hsync === 1'b1, "HSYNC pin idles high (active-low)");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_VBLANK_BIT] == 1, "VBLANK flag set during the frame");
    check(cpu.last_data[INTSTAT_HSYNC_BIT] == 1, "HSYNC flag set during the frame");
    cpu.write_word(io_addr(IO_INTEN_OFF), 1 << INTEN_VBLANK_BIT);
    #200; check_eq(~ipl_n & 3'b111, IRQ_VBLANK_LEVEL, "IPL = VBLANK level");
    cpu.write_word(io_addr(IO_INTSTAT_OFF), 1 << INTSTAT_VBLANK_BIT);
    #200; check_eq(ipl_n, 3'b111, "IPL idle after W1C");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_VBLANK_BIT] == 0, "VBLANK flag cleared by W1C");
    check(cpu.last_data[INTSTAT_HSYNC_BIT] == 1, "HSYNC flag not affected by VBLANK W1C");
    cpu.write_word(io_addr(IO_INTEN_OFF), 1 << INTEN_HSYNC_BIT);
    #200; check_eq(~ipl_n & 3'b111, IRQ_HSYNC_LEVEL, "IPL = HSYNC level");
    cpu.write_word(io_addr(IO_INTEN_OFF), 0);
    cpu.write_word(io_addr(IO_INTSTAT_OFF), 16'hFFFF);
    end_test;

    // ------------------------------------------------------------------ 7b
    begin_test("GPIO.HIRES: 640 pixels a line as four nibbles a slot; GPIO.MONO: no burst, no chroma");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003 | (1 << GPIO_HIRES_BIT));
    mon_hires = 1;
    @(frame_start);
    pix_check = 1; burst_check = 1;
    n_colour = 0; n_grey = 0; burst_lines = 0; noburst_lines = 0;
    @(frame_start);
    pix_check = 0; burst_check = 0;
    check_eq(fr_pix_err, 0, "640 wide: every nibble on the luminance pins, chroma pins steady in the picture");
    check(n_colour == 0 && n_grey > 100000, "640 wide: no chroma in the picture");
    check_eq(fr_addr_err, 0, "640 wide: the fetch is the same");
    check_eq(burst_err, 0, "640 wide: the burst stays (it is MONO that removes it)");
    check(burst_lines > 250, "640 wide: lines with a burst");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003 | (1 << GPIO_MONO_BIT));
    mon_hires = 0; mon_mono = 1;
    repeat (2) @(line_start);
    pix_check = 1; burst_check = 1;
    n_colour = 0; n_grey = 0; burst_lines = 0; noburst_lines = 0; k = mon_pix_err;
    repeat (24) @(line_start);
    pix_check = 0; burst_check = 0;
    check_eq(mon_pix_err, k, "MONO: luminance as in colour, chroma pins steady");
    check(n_colour == 0 && n_grey > 10000, "MONO: no chroma in the picture");
    check_eq(burst_err, 0, "MONO: no burst");
    check(burst_lines == 0 && noburst_lines >= 20, "MONO: lines without a burst were checked");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);
    mon_mono = 0;
    repeat (2) @(line_start);
    pix_check = 1; burst_check = 1; burst_lines = 0; k = mon_pix_err;
    repeat (4) @(line_start);
    pix_check = 0; burst_check = 0;
    check(mon_pix_err == k && burst_err == 0 && burst_lines >= 3, "colour and burst are back when MONO is cleared");
    end_test;

    // ------------------------------------------------------------------ 8
    begin_test("PS/2 frame -> PS2DATA/PS2RDY and IPL 2, clock held until the read");
    cpu.write_word(io_addr(IO_INTEN_OFF), 1 << INTEN_PS2_BIT);
    ps2_send(8'h1C, 1);
    #1000;
    check_eq(~ipl_n & 3'b111, IRQ_PS2_LEVEL, "IPL = PS2 level after frame");
    check(ps2_clk === 1'b0, "CPLD2 holds the keyboard clock low while the byte waits");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1, "PS2RDY set");
    check(cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "PS2ERR clear");
    check(cpu.last_data[INTSTAT_PS2CLK_BIT] == 0, "INTSTAT shows the clock held");
    #300000;                                               // longer than the receiver's watchdog
    check(ps2_clk === 1'b0 && u2.ps2_busy == 0, "still held, and the hold is not taken for a new frame");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h001C, "PS2DATA (read from the shifter; the parity bit of 0x1C is 0)");
    #200; check_eq(ipl_n, 3'b111, "IPL idle after PS2DATA read");
    check(ps2_clk === 1'b1, "clock released by the PS2DATA read");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 0, "PS2RDY cleared by read");
    // parity is the host's to check: the parity bit is PS2DATA bit 8 and PS2ERR ignores it
    ps2_send(8'hF0, 1);                                    // four ones: the parity bit is 1
    #1000;
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "good frame: PS2RDY, no PS2ERR");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h01F0, "PS2DATA: parity bit 1 beside 0xF0");
    ps2_send(8'hF0, 0);                                    // bad parity
    #1000;
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "bad parity: PS2RDY and no PS2ERR (CPLD2 does not check)");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h00F0, "PS2DATA shows the wrong parity bit for the host to find");
    ps2_send_frame({1'b0, 1'b0, 8'h1C, 1'b0});             // stop bit 0: a framing error
    #1000;
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 1, "PS2RDY and PS2ERR when the stop bit is 0");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h001C, "PS2DATA of the bad frame");
    cpu.write_word(io_addr(IO_INTSTAT_OFF), 1 << INTSTAT_PS2ERR_BIT);
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "PS2ERR W1C");
    // watchdog: a truncated frame followed by silence must not desynchronise the receiver
    ps2_send_partial(3);
    #400000;                                               // > 4 HSYNC periods (~254 us)
    check(u2.ps2_busy == 0, "receiver reset by watchdog");
    ps2_send(8'hA7, 1);
    #1000;
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h00A7, "byte after resync (five ones: parity bit 0)");
    #200; check(ps2_clk === 1'b1, "clock released at the end of the test");
    cpu.write_word(io_addr(IO_INTEN_OFF), 0);
    end_test;

    // ------------------------------------------------------------------ 8b
    begin_test("host to keyboard: a byte bit-banged through GPIO, and what the receiver makes of it");
    // the request alone (clock low for more than four lines) must leave the receiver idle
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0082);
    #350000;
    check(u2.ps2_busy == 0 && u2.f_ps2rdy == 0, "the host's clock-low request starts no frame");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);
    #100000;
    for (n = 0; n < 2; n = n + 1) begin
        w = n ? 16'h0000 : 16'h00ED;                           // set LEDs, then its data byte
        host_send_ps2(w[7:0]);
        check(ps2_dat === 1'b0, "the keyboard's acknowledge bit is on the data line");
        check(ps2b_clk === 1'b0, "port B was held quiet throughout");
        cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);
        wait (kbd_rx_done);
        #2000;
        check_eq(kbd_rx[7:0], w[7:0], "the keyboard received the byte");
        check(kbd_rx[8] == ~(^w[7:0]) && kbd_rx[9] == 1'b1, "with odd parity and a stop bit");
        // CPLD2's receiver took the frame for one from the keyboard
        check(ps2_dat === 1'b1, "data line released after the frame");
        check(ps2_clk === 1'b0, "CPLD2 holds the clock: its receiver counted eleven edges");
        cpu.read_word(io_addr(IO_INTSTAT_OFF));
        check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 1,
              "PS2RDY and PS2ERR are set (the acknowledge sits where a stop bit would)");
        cpu.read_word(io_addr(IO_PS2DATA_OFF));                // the BIOS throws this byte away
        cpu.write_word(io_addr(IO_INTSTAT_OFF), 1 << INTSTAT_PS2ERR_BIT);
        #200;
        check(ps2_clk === 1'b1, "reading PS2DATA lets the clock go");
        cpu.read_word(io_addr(IO_INTSTAT_OFF));
        check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 0 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "flags clear");
        // and the keyboard's reply arrives as any byte does
        #100000;
        ps2_send(8'hFA, 1);
        #1000;
        cpu.read_word(io_addr(IO_INTSTAT_OFF));
        check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "the keyboard's 0xFA is received");
        cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h01FA, "PS2DATA = 0xFA with its parity bit");
        #100000;
    end
    end_test;

    // ------------------------------------------------------------------ 9
    begin_test("DUART cycles: DUARTCS, DTACK from the chip, CPLD1 releases DTACK");
    check(duartcs_n === 1'b1, "DUARTCS idle high");
    cpu.read_byte(DUART_BASE + DUART_SRA_OFFSET);
    check(cpu.last_status == 0, "DUART byte read gets DTACK");
    check(cpu.last_clocks > 4, "DUART read waited for the chip");
    check_eq(cpu.last_data[7:0], 8'hA0 | DUART_SRA_OFFSET[4:1], "DUART read data (RS = A4..A1)");
    check_eq(duart.reads, 1, "one DUART read strobe");
    cpu.write_byte(DUART_BASE + DUART_TBA_OFFSET, 8'h5A);
    check(cpu.last_status == 0, "DUART byte write gets DTACK");
    check_eq(duart.writes, 1, "one DUART write strobe");
    check_eq(duart.last_wr, 8'h5A, "DUART write data");
    check_eq(duart.last_wr_rs, DUART_TBA_OFFSET[4:1], "DUART write register select");
    cpu.read_byte(DUART_BASE + 24'h00FF00 + DUART_RBA_OFFSET);   // A5..A15 ignored
    check(cpu.last_status == 0 && cpu.last_data[7:0] == (8'hA0 | DUART_RBA_OFFSET[4:1]), "DUART mirror");
    check(iocs_n === 1'b1 && bufen_n === 1'b1 && romoe_n === 1'b1 && romwe_n === 1'b1, "no IOCS/BUFEN/ROMOE/ROMWE during DUART cycles");
    cpu.read_word(24'h001000);  check(cpu.last_status == 0, "RAM still answers after DUART cycles");
    // The 68681 wants 90 ns between selects.  Two DUART cycles in a row, with the strobes
    // negated as late and asserted as early as the 68000 may (#12 maximum, #9 minimum),
    // leave AS high for about 78 ns: CPLD1 has to hold the second select back.
    check(duart.min_cswh >= 90.0, "selects so far were at least 90 ns apart");
    cpu.t_assert = 3.0;
    k = duart.reads; n = duart.writes;
    cpu.read_byte(DUART_BASE + DUART_SRA_OFFSET);
    t0 = $time;
    cpu.read_byte(DUART_BASE + DUART_RBA_OFFSET);          // straight after: no cycle between
    check(cpu.last_status == 0 && cpu.last_data[7:0] == (8'hA0 | DUART_RBA_OFFSET[4:1]), "second of two DUART reads in a row");
    cpu.write_byte(DUART_BASE + DUART_TBA_OFFSET, 8'hC3);  // and a third, a write
    check(cpu.last_status == 0 && duart.last_wr == 8'hC3, "a DUART write straight after a read");
    cpu.t_assert = CPU_SLOW ? 55.0 : 30.0;
    check(duart.reads == k + 2 && duart.writes == n + 1, "three DUART cycles in a row all answered");
    check_eq(duart.errors, 0, "no select came within 90 ns of the one before");
    check(duart.min_cswh >= 104.0 && duart.min_cswh < 150.0, "CPLD1 spaced them by four fast clocks");
    $display("     DUART selects in a row: %0.1f ns apart at the least (AS itself was high for about %0.1f ns)",
             duart.min_cswh, 1.5 * 2 * T_FCLK - (CPU_SLOW ? 50.0 : 30.0) + 3.0);
    cpu.read_word(24'h001000);  check(cpu.last_status == 0, "RAM answers after them");
    end_test;

    // ------------------------------------------------------------------ 9b
    begin_test("two PS/2 ports, one receiver: who is heard, who waits, sending to either");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2PORT_BIT] == 1 && cpu.last_data[INTSTAT_PS2RDY_BIT] == 0, "idle: the receiver rests on port B");
    // a byte from port B
    mouse.send(8'h08);
    #1000;
    check(ps2_clk === 1'b0 && ps2b_clk === 1'b0, "both clocks held while the byte waits");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2PORT_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "PS2RDY with PS2PORT = 1");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h0008, "the byte from port B (one 1 bit: parity bit 0)");
    #200; check(ps2_clk === 1'b1 && ps2b_clk === 1'b1, "both clocks let go by the read");
    // a byte from port A is marked as such
    #100000; ps2_send(8'h1C, 1); #1000;
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2PORT_BIT] == 0, "PS2RDY with PS2PORT = 0 for port A");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h001C, "the byte from port A");
    // both at once: B starts 200 us into A's frame.  A is heard; B is stopped by the hold
    // that follows A's byte, before its own eleventh clock, and sends again.
    #200000; k = mouse.aborts;
    fork
        ps2_send(8'h2A, 1);
        begin #200000; mouse.send(8'h55); end
        begin
            wait (u2.f_ps2rdy); #2000;
            cpu.read_word(io_addr(IO_INTSTAT_OFF));
            check(cpu.last_data[INTSTAT_PS2PORT_BIT] == 0, "collision: port A, which started first, is heard");
            #300000;                                       // the BIOS takes its time
            cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h002A, "A's byte whole (three 1 bits: parity bit 0)");
            wait (!u2.f_ps2rdy); wait (u2.f_ps2rdy); #2000;
            cpu.read_word(io_addr(IO_INTSTAT_OFF));
            check(cpu.last_data[INTSTAT_PS2PORT_BIT] == 1 && cpu.last_data[INTSTAT_PS2ERR_BIT] == 0, "then port B's, sent again");
            cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h0155, "B's byte whole");
        end
    join
    check(mouse.aborts == k + 1, "port B gave its first try up when the clock was held");
    // the other way round: A starts 200 us into B's frame
    #200000;
    fork
        mouse.send(8'h33);
        begin #200000; ps2_send(8'h1C, 1); end
        begin
            wait (u2.f_ps2rdy); #2000;
            cpu.read_word(io_addr(IO_INTSTAT_OFF));
            check(cpu.last_data[INTSTAT_PS2PORT_BIT] == 1, "collision: port B first this time");
            cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h0133, "B's byte whole");
        end
    join
    #400000;                                               // (the tb's port A sender does not retry)
    check(u2.ps2_busy == 0 && u2.f_ps2rdy == 0, "the receiver is idle again after A's unheard frame");
    // PS2INH keeps the other port quiet; PS2SEL chooses whose lines the host drives and sees
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0083);        // port A selected, port B held
    #200; check(ps2b_clk === 1'b0 && ps2_clk === 1'b1, "PS2INH holds the unselected port's clock (B)");
    fork
        mouse.send(8'h66);                                 // waits for its clock
        begin #300000; check(mouse.sent == 3, "port B does not send while held"); cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003); end
    join
    #1000; cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2PORT_BIT] == 1, "and sends when let go");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h0166, "that byte");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h00C3);        // port B selected, port A held
    #200; check(ps2_clk === 1'b0 && ps2b_clk === 1'b1, "PS2SEL swaps them: A's clock held");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2CLK_BIT] == 1 && cpu.last_data[INTSTAT_PS2DAT_BIT] == 1, "INTSTAT shows the selected port's lines (B, high)");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h00C0);        // selected port's clock and data low
    #200; check(ps2b_clk === 1'b0 && ps2b_dat === 1'b0 && ps2_dat === 1'b1, "the drive bits act on port B only");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2CLK_BIT] == 0 && cpu.last_data[INTSTAT_PS2DAT_BIT] == 0, "and INTSTAT shows them low");
    // a byte from the host to port B, port A held throughout: the receiver hears none of it
    #350000;
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h00C1);        // release the clock, data low: the request
    w = {6'd0, 1'b1, ~(^8'hF4), 8'hF4};                    // stop, parity, 0xF4 (enable reporting)
    fork
        mouse.recv;
        begin
            for (k = 0; k < 10; k = k + 1) begin
                @(negedge ps2b_clk); #10000;
                cpu.write_word(io_addr(IO_GPIO_OFF), w[k] ? 16'h00C3 : 16'h00C1);
            end
            @(negedge ps2b_clk); #10000;
            check(ps2b_dat === 1'b0, "port B's device acknowledges");
        end
    join
    check_eq(mouse.rx, w[9:0], "port B's device received 0xF4 with parity and stop");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 0, "the receiver did not take that frame for a byte (it was turned to the held port)");
    check(u2.ps2_busy == 0, "and is idle");
    cpu.write_word(io_addr(IO_GPIO_OFF), 16'h0003);        // back to rest
    #100000;
    mouse.send(8'hFA); #1000;
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_PS2RDY_BIT] == 1 && cpu.last_data[INTSTAT_PS2PORT_BIT] == 1, "port B's reply is received");
    cpu.read_word(io_addr(IO_PS2DATA_OFF)); check_eq(cpu.last_data, 16'h01FA, "0xFA");
    end_test;

    // ------------------------------------------------------------------ 10
    begin_test("DUART IRQ -> INTSTAT.DUARTIRQ and IPL 3");
    duart_irq_n = 0; #300;
    check_eq(ipl_n, 3'b111, "IPL idle while INTEN.DUART clear");
    cpu.read_word(io_addr(IO_INTSTAT_OFF));
    check(cpu.last_data[INTSTAT_DUARTIRQ_BIT] == 1, "INTSTAT.DUARTIRQ follows the pin");
    cpu.write_word(io_addr(IO_INTEN_OFF), 1 << INTEN_DUART_BIT);
    #300; check_eq(~ipl_n & 3'b111, IRQ_DUART_LEVEL, "IPL = DUART level");
    duart_irq_n = 1; #300;
    check_eq(ipl_n, 3'b111, "IPL idle when the DUART releases IRQ");
    cpu.write_word(io_addr(IO_INTEN_OFF), 0);
    end_test;

    // ------------------------------------------------------------------ 10b
    begin_test("AUDIO pulse width: (value + 1) clocks four times a line, a write waits for the count to end");
    // The monitor above checks every pulse against the value it was told to expect.  Here:
    // values at both ends and between, held over more than a line without a write.
    aud_checked = 0;
    aud_write(8'hB1);
    for (k = 0; k < 2 * AUDIO_PWM_PERIODS + 1; k = k + 1) aud_pulse(n);
    check_eq(n, 16'h00B2, "0xB1: pulses of 0xB2 clocks, repeated without a write");
    aud_write(8'hFF); aud_pulse(n); aud_pulse(n); check_eq(n, 256, "0xFF: the whole count, 256 clocks");
    aud_write(8'h00); aud_pulse(n); aud_pulse(n); check_eq(n, 1,   "0x00: one clock");
    aud_write(8'h80); aud_pulse(n); aud_pulse(n); check_eq(n, 129, "0x80: 129 clocks");
    // four periods to a line, each AUDIO_PWM_PERIOD_SLOTS long, the first count beginning in
    // slot AUDIO_PWM_FIRST_SLOT
    @(posedge audstep); t_a0 = $realtime;
    check_eq(u1.h, AUDIO_PWM_FIRST_SLOT + (u1.h / AUDIO_PWM_PERIOD_SLOTS) * AUDIO_PWM_PERIOD_SLOTS, "a count begins on a period boundary");
    @(negedge audstep);
    check(($realtime - t_a0) > 255.5 * T_FCLK && ($realtime - t_a0) < 256.5 * T_FCLK, "AUDSTEP is high for 256 fast clocks");
    @(posedge audstep);
    check(($realtime - t_a0) > (8 * AUDIO_PWM_PERIOD_SLOTS - 0.5) * T_FCLK &&
          ($realtime - t_a0) < (8 * AUDIO_PWM_PERIOD_SLOTS + 0.5) * T_FCLK, "one period is AUDIO_PWM_PERIOD_SLOTS slots");
    @(negedge hsync_p); #(80 * T_FCLK); n = 0;        // one line, from a point where AUDSTEP does not change
    repeat (NTSC_H_TOTAL * 8) begin @(posedge fclk); if (audstep & ~aud_step_q) n = n + 1; end
    check_eq(n, AUDIO_PWM_PERIODS, "periods in one line");
    // a write that begins while the register counts is not answered until the count is over,
    // the pulse in progress is not disturbed, and the next one has the new width
    @(posedge audstep); #(40 * T_FCLK);
    t_a0 = $realtime;
    aud_write(8'h40);
    check(audstep_p === 1'b0, "write begun in the count ends after it");
    check(($realtime - t_a0) > 200 * T_FCLK, "it waited for the rest of the count");
    check(cpu.last_status == 0, "and was answered (no timeout)");
    aud_pulse(n); check_eq(n, 16'h0041, "the next pulse has the new width");
    // a write in the idle stretch takes the usual time
    @(negedge audstep); #(16 * T_FCLK);
    aud_write(8'h23);
    check(cpu.last_clocks <= 7, "write in the idle stretch is not delayed");
    aud_pulse(n); check_eq(n, 16'h0024, "and sets the next pulse");
    // the boundary: writes begun at every fast clock from 80 before a count begins to 16
    // after.  Each is either let through in time for that count or held to the next; the
    // monitor checks that no pulse has any other width than the old or the new one's.
    for (i = 0; i < 96; i = i + 1) begin
        @(negedge audstep);
        #((8 * (AUDIO_PWM_PERIOD_SLOTS - AUDIO_PWM_COUNT_SLOTS) - 80 + i) * T_FCLK);
        aud_write(8'h30 + i);
        aud_pulse(n); aud_pulse(n);
        check_eq(n, 16'h0031 + i, "write near the start of a count");
    end
    check(aud_checked > 200, "pulses were checked by the monitor");
    check_eq(aud_bad, 0, "every pulse had the width of the value written, and ended with AUDSTEP");
    $display("        audio: %0d pulses checked; writes near a count's start took %0d to %0d CPU clocks", aud_checked, aud_wmin, aud_wmax);
    aud_write(8'h00);
    end_test;

    // ------------------------------------------------------------------ 10c
    begin_test("audio input: with AUDCTL.REC the AUDIO register counts one conversion a line");
    // playing: the register reads back what was written, and the ramp is never released
    aud_write(8'h5A); aud_pulse(n); aud_pulse(n);
    @(negedge audstep_p); #(16 * T_FCLK);
    cpu.read_word(io_addr(IO_AUDIO_OFF)); check_eq(cpu.last_data, 16'h005A, "AUDIO reads back the sample while playing");
    check_eq(ain_convs, 0, "the ramp is held while playing");
    check(ain_ramp === 1'b0, "AIN_RAMP is low");
    // recording: the pin goes quiet, and each line the register advances by the clocks the ramp ran
    cpu.write_word(io_addr(IO_AUDCTL_OFF), 16'h0001 << AUDCTL_REC_BIT);
    ain_line; aud_checked = 0;
    cpu.read_word(io_addr(IO_AUDIO_OFF)); j = cpu.last_data;
    for (i = 0; i < 7; i = i + 1) begin
        ain_k = 3 + 41 * i;                               // 3 .. 249
        ain_line;
        cpu.read_word(io_addr(IO_AUDIO_OFF)); k = cpu.last_data;
        check_eq((k - j) & 255, ain_k + 1, "the register advanced by the clocks to the comparator's edge, rounded up, plus one");
        check_eq((k - j) & 255, ain_rel, "which is the number of clocks the ramp was released");
        j = k;
    end
    // one conversion a line and no more: three lines without a read
    ain_k = 60; ain_convs = 0;
    ain_line; cpu.read_word(io_addr(IO_AUDIO_OFF)); j = cpu.last_data;
    ain_convs = 0; ain_line; ain_line; ain_line;
    cpu.read_word(io_addr(IO_AUDIO_OFF));
    check_eq((cpu.last_data - j) & 255, (3 * 61) & 255, "three lines, three conversions");
    check_eq(ain_convs, 3, "the ramp was released three times in three lines");
    // an input above the top of the ramp: the comparator never trips and the count runs out
    ain_k = 100000; ain_line; cpu.read_word(io_addr(IO_AUDIO_OFF)); j = cpu.last_data;
    ain_line; cpu.read_word(io_addr(IO_AUDIO_OFF));
    check_eq((cpu.last_data - j) & 255, 255, "no trip: 255, the whole count less its first clock");
    check(ain_ramp === 1'b0, "and the ramp is pulled down again when the count ends");
    // an input at the bottom of the ramp: the comparator goes high half a clock after the release
    ain_k = 0; ain_line; cpu.read_word(io_addr(IO_AUDIO_OFF)); j = cpu.last_data;
    ain_line; cpu.read_word(io_addr(IO_AUDIO_OFF));
    check_eq((cpu.last_data - j) & 255, 2, "tripped at once: one clock to see it and one to stop");
    check_eq(aud_checked, 0, "the audio pin did not move while recording");
    // a write while recording sets the register; back to playing, the pulses return
    @(negedge audstep_p); #(16 * T_FCLK);
    cpu.write_word(io_addr(IO_AUDIO_OFF), 16'h0077);
    cpu.read_word(io_addr(IO_AUDIO_OFF)); check_eq(cpu.last_data, 16'h0077, "a write while recording sets the register");
    ain_k = 40; ain_convs = 0;
    cpu.write_word(io_addr(IO_AUDCTL_OFF), 16'h0000);
    aud_write(8'h21); aud_pulse(n); aud_pulse(n); check_eq(n, 16'h0022, "playing again: pulses of the written width");
    repeat (NTSC_H_TOTAL * 8) @(posedge fclk);
    check_eq(ain_convs, 0, "and no conversion in a line");
    aud_write(8'h00);
    end_test;

    // ------------------------------------------------------------------ 15 (spec rev 7)
    begin_test("SDIO: six open-drain card lines, drive low / release, read back the pin levels");
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'h0000);
    check(sd_lines === 6'h00, "SDIO 0x00 drives DAT3, CLK, CMD, DAT0..2 low");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h0000, "SDIO reads the low levels");
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'hFFFF);
    check(sd_lines === 6'h3F, "SDIO 0x3F releases every line (pull-ups read high)");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h003F, "SDIO reads 0x003F released (upper bits 0)");
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'h002A);                 // DAT2, DAT0, CLK low... pattern 101010
    check(sd_lines === 6'h2A, "SDIO 0x2A: mixed drive pattern on the pins");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h002A, "SDIO reads back 0x2A");
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'h003F);                 // host releases everything
    sd_card_drv = 6'b11_0_0_11;                                       // card drives DAT0 (bit 3) and CMD (bit 2) low
    #100;
    check(sd_lines === 6'b110011 && sd_cmd === 1'b0 && sd_dat0 === 1'b0, "card pulls CMD and DAT0 low while the host has released them");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h0033, "SDIO reads the card's levels (CMD=0, DAT0=0)");
    sd_card_drv = 6'b000_0_0_0;                                       // card (test) pulls all low
    #100;
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h0000, "SDIO reads all low when the card drives all low");
    sd_card_drv = 6'h3F;
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'h003D);                 // host drives CLK low only
    #100;
    check(sd_clk === 1'b0 && sd_lines === 6'h3D, "wired-AND: host CLK low, everything else high");
    cpu.read_word(io_addr(IO_SDIO_OFF));    check_eq(cpu.last_data, 16'h003D, "SDIO reads 0x3D");
    cpu.write_word(io_addr(IO_SDIO_OFF), 16'h003F);
    end_test;

    // ------------------------------------------------------------------ 11
    begin_test("no bus contention, no SRAM timing violations, phase lock");
    #1000;
    check_eq(contention, 0, "bus contention events");
    check_eq(sram_hi.errors, 0, "SRAM-hi timing violations");
    check_eq(sram_lo.errors, 0, "SRAM-lo timing violations");
    check_eq(duart.errors, 0, "68681 chip selects closer than 90 ns");
    check_eq(flash_hi.errors + flash_lo.errors, 0, "flash timing violations");
    check_eq(phase_err, 0, "CPLD2 phase counter locked to CPLD1");
    check_eq(mahi_err, 0, "MA18..17 only change at E1/E4 with the right values");
    check(mahi_changes > 100, "MA18..17 toggled (CPU half vs video fetch)");
    check(ev_cpu > 0 && ev_rom > 0 && ev_xa > 0 && ev_xb > 0 && ev_sram > 0 && ev_cpld2 > 0, "every bus driver was exercised");
    $display("     (%0d SRAM-hi writes, %0d SRAM-lo writes, %0d SRAM-hi read enables, %0d bus cycles, %0d frames)",
             sram_hi.writes, sram_lo.writes, sram_hi.reads, cpu.cycles, frames);
    $display("     drive events: cpu %0d rom %0d xcvr->cpu %0d xcvr->sram %0d sram %0d cpld2 %0d",
             ev_cpu, ev_rom, ev_xa, ev_xb, ev_sram, ev_cpld2);
    $display("     SRAM write timing minima: tWP %0t ps (>= 45 ns), tDW %0t ps (>= 25 ns)", sram_hi.min_twp, sram_hi.min_tdw);
    $display("     flash: %0d WE pulses, min tWP %0t ps (>= 40 ns), %0d programs, %0d erases, %0d busy polls", flash_hi.writes, flash_hi.min_twp, flash_hi.programs, flash_hi.erases, flash_hi.busy_reads);
    end_test;

    $display("");
    $display("%0d tests, %0d failed, %0d errors", tests_run, tests_failed, errors);
    if (tests_failed == 0 && errors == 0) $display("RESULT: PASS");
    else $display("RESULT: FAIL");
    $finish;
end

// VCD: stop dumping after 2 ms unless +vcd_all
initial if ($test$plusargs("vcd") && !$test$plusargs("vcd_all")) begin
    #2_000_000 $dumpoff;
end

// global timeout
initial begin
    #200_000_000;
    $display("TIMEOUT");
    $display("RESULT: FAIL");
    $finish;
end

endmodule
