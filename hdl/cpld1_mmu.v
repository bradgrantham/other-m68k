// cpld1_mmu.v -- CPLD1 "MMU" for the other-m68k board (ATF1508AS, 5 V).
//
// Everything runs on the board's oscillator, the "fast clock": 28.636 MHz, eight times the
// NTSC colour subcarrier (OSC_HZ in board_params.vh).  The only clock is fclk (posedge) and
// the only reset is the asynchronous active-low sysreset_n.  Time is described on the
// fast-clock grid as edges E0..E7 (one slot = 8 fast clocks = 4 CPU clocks = one subcarrier
// cycle); the interval after edge En is Fn.  The 3-bit phase counter `ph` holds n during
// Fn, so an action scheduled "at En" is written as `if (ph == n-1)`.
//
// See docs/architecture.md sections 2-4 and hdl/README.md for the slot schedule.
`timescale 1ns/1ps

module cpld1_mmu #(
    parameter SYNC_ACTIVE_LOW = 1     // 1: HSYNC/VSYNC pins are active-low (CPLD2 expects the same)
) (
    input  wire        fclk,
    input  wire        sysreset_n,
    // 68000 side
    input  wire [23:1] a,
    input  wire        as_n,
    input  wire        uds_n,
    input  wire        lds_n,
    input  wire        rw,            // 1 = read
    output wire        cpuclk,        // fclk / 2 (14.318 MHz), high during F0,F2,F4,F6
    output wire        dtack_n,
    output wire        berr_n,
    output wire        vpa_n,
    // SRAM side
    output reg  [16:0] ma,            // multiplexed SRAM word address
    output wire        ramoe_n,
    output wire        weu_n,         // write enable, upper byte (D15..D8)
    output wire        wel_n,         // write enable, lower byte (D7..D0)
    // other chip selects
    output wire        romoe_n,       // flash output enable (reads; chips' CE is tied low)
    output wire        romwe_n,       // flash write enable (writes to the real ROM region)
    output wire        iocs_n,
    output wire        bufen_n,       // 74AHCT245 enable
    output wire        duartcs_n,     // 68681 chip select (CPU bus, byte registers)
    // to CPLD2 (latch, de, hsync, vsync, and audstep and burst below)
    output reg         latch,         // high during F3 of every slot
    output reg         de,            // display enable, in the slot of the fetch
    output wire        hsync,
    output wire        vsync,
    output reg         audstep,       // high while CPLD2's audio register counts: 256 fast clocks of each period
    output reg         burst          // high in the slots of the colour burst
);

`ifdef BOARD_PARAMS_VH
`undef BOARD_PARAMS_VH
`endif
`include "board_params.vh"

// ---------------------------------------------------------------- phase counter
// ph is NOT reset by sysreset_n: it free-runs from power-on, so CPUCLK keeps running while
// reset is asserted.  The 68000 needs its clock during reset (it is a dynamic part with a
// minimum clock frequency, and RESET/HALT are only acted on with the clock running); with ph
// held at 0 in reset the CPU came out of reset in an undefined state about half the time on
// the first rev C3 board (2026-11-22).  Everything else is still reset, so the first slot
// after reset starts at an arbitrary phase with all strobes inactive; CPLD2 picks the phase
// up again from LATCH.
reg [2:0] ph;                          // ph == n during Fn
assign cpuclk = ~ph[0];                // F0,F2,F4,F6 high; E0 is a cpuclk rising edge
always @(posedge fclk) ph <= ph + 3'd1;

// ---------------------------------------------------------------- address decode
wire ram_region = (a[23:24-RAM_DECODE_BITS]      == RAM_BASE[23:24-RAM_DECODE_BITS]);
wire rom_region = (a[23:24-ROM_DECODE_BITS]      == ROM_BASE[23:24-ROM_DECODE_BITS]);
wire io_region  = (a[23:24-IO_DECODE_BITS]       == IO_BASE[23:24-IO_DECODE_BITS]);
wire sw_region  = (a[23:24-SWITCHES_DECODE_BITS] == SWITCHES_BASE[23:24-SWITCHES_DECODE_BITS]);
wire du_region  = (a[23:24-DUART_DECODE_BITS]    == DUART_BASE[23:24-DUART_DECODE_BITS]);
wire iack       = &a[23:4];

reg  overlay;                          // set by reset; RAM region reads the flash while set
wire rom_sel = rom_region | (ram_region & overlay);
wire ram_sel = ram_region & ~overlay;
wire mapped  = ram_region | rom_region | io_region | sw_region | du_region;
wire as_low  = ~as_n;

// ---------------------------------------------------------------- bus-cycle state
reg service;      // this slot services a RAM/IO cycle (set E4, cleared E0)
reg serviced;     // the current AS-low cycle has already been serviced
reg dtack_r;      // slot-aligned DTACK (RAM/IO)
reg dtack_rel;    // DTACK pin released (high-Z): a DUART cycle, sampled on fclk
reg ramoe;        // active-high internal copies of the strobes
reg bufen;
reg iocs;
reg we_phase;     // F6|F7 of a slot servicing a RAM write
reg rom_cyc;      // an AS-low cycle in the real ROM region is in progress (overlay clear)

// Decision at E4: AS low, RAM or IO, not yet serviced.
// A write to AUDIO waits while AUDSTEP is high.  CPLD2's audio register is its own pulse-width
// counter: it counts while AUDSTEP is high and is back at the written value after 256 clocks,
// so a write in that time would leave it off by the counts already made.  AUDSTEP changes at
// E0 only, so a write serviced in a slot where it is low at E4 is loaded by CPLD2 at the next
// E0, before the first count of a window that begins there.  The wait is 32 slots at most.
wire aud_wr  = io_region & ~rw & (a[3:1] == IO_AUDIO_OFF[2:0]);
wire svc_now = as_low & (ram_sel | io_region) & ~serviced & ~(aud_wr & audstep);

// Combinational outputs (per architecture.md): ROMOE, ROMWE, BERR, VPA, immediate DTACK,
// and the UDS/LDS gating inside WE.  ROMWE follows UDS/LDS (asserted at S4 of a write,
// after the data is valid) and only the real ROM region: writes under the overlay are
// ignored, as before.  Both flash chips see every write (word writes only, see the spec).
assign romoe_n = ~(as_low & rom_sel & rw);
assign romwe_n = ~(as_low & rom_region & ~rw & (~uds_n | ~lds_n));
assign berr_n  = ~(as_low & ~mapped & ~iack);
assign vpa_n   = ~(as_low & iack);
// DTACK is shared with the DUART: CPLD1 releases it during DUART cycles and the 68681's
// open-drain DTACK answers.  The release is a REGISTER (dtack_rel, du_cycle sampled on fclk),
// not the combinational du_cycle.  With the combinational enable the Atmel fitter (1918) built
// the pin's output-enable product term from the complement of a foldback node, which the
// device does not have (a foldback enters the AND array in one polarity only), and fused the
// uncomplemented node instead: on the first rev C3 board CPLD1 drove DTACK high through every
// DUART cycle, the 68681 could only pull it to 2 V, and the CPU hung on the first DUART access
// (2026-11-23).  A flip-flop output reaches the enable as a single literal.  hdl/fit.sh now
// refuses any fit whose report uses a foldback node complemented.  The register lags AS by up
// to one fclk period at each end of a DUART cycle; the 68681 answers no sooner than its next
// X1 edge, and at the end CPLD1 drives DTACK high again within one fclk period and a pin delay
// of AS rising.
wire   du_cycle = as_low & du_region;
// The 68681 wants its chip select high for 90 ns between cycles (tCSWH).  AS is high for only
// about 78 ns between two bus cycles at this clock, so a DUART cycle that follows another
// directly (bset or or.b on a register, movep) would break that.  du_gap counts fast clocks
// since the select was last on and the next select waits for the fourth: 105 ns at least,
// 140 at most.  The CPU just waits longer for the 68681's DTACK.  A select that follows any
// other kind of cycle is not delayed: the counter has long been full.
reg  [1:0] du_gap;
reg        du_cs_q;
wire       du_cs = du_cycle & (&du_gap);
assign duartcs_n = ~du_cs;
assign dtack_n = dtack_rel ? 1'bz : ~(dtack_r | (as_low & (rom_sel | sw_region)));
assign weu_n   = ~(we_phase & ~uds_n);
assign wel_n   = ~(we_phase & ~lds_n);
assign ramoe_n = ~ramoe;
assign bufen_n = ~bufen;
assign iocs_n  = ~iocs;

// ---------------------------------------------------------------- video timing
reg  [7:0]  h;          // slot counter within the line
reg  [8:0]  v;          // line counter
reg         vact;       // v < V_ACTIVE
reg         hsync_i;    // positive-logic sync
reg         vsync_i;
reg  [16:0] va;         // video word address
reg         page;       // soft switch: 0 = FB_PAGE0, 1 = FB_PAGE1

// Compare constants.  One television standard only: the line is a whole number of
// subcarrier cycles and CPLD2 makes the colour from the slot phase (spec revision 13).
localparam [7:0] H_TOTAL_M1      = NTSC_H_TOTAL-1;
localparam [7:0] H_ACTIVE_M1     = NTSC_H_ACTIVE-1;
localparam [7:0] H_SYNC_START_M1 = NTSC_H_SYNC_START-1;
localparam [7:0] H_SYNC_END_M1   = NTSC_H_SYNC_END-1;
localparam [8:0] V_TOTAL_M1      = NTSC_V_TOTAL-1;
localparam [8:0] V_ACTIVE_M1     = NTSC_V_ACTIVE-1;
localparam [8:0] V_SYNC_START_M1 = NTSC_V_SYNC_START-1;
localparam [8:0] V_SYNC_END_M1   = NTSC_V_SYNC_END-1;

assign hsync = SYNC_ACTIVE_LOW ? ~hsync_i : hsync_i;
assign vsync = SYNC_ACTIVE_LOW ? ~vsync_i : vsync_i;

// 1 when hh is the slot before slot `off` of one of the line's audio periods (the periods
// begin at AUDIO_PWM_FIRST_SLOT and every AUDIO_PWM_PERIOD_SLOTS after it)
function pwm_at;
    input [7:0] hh;
    input integer off;
    integer k;
    begin
        pwm_at = 1'b0;
        for (k = 0; k < AUDIO_PWM_PERIODS; k = k + 1)
            if (hh == (AUDIO_PWM_FIRST_SLOT + off + k * AUDIO_PWM_PERIOD_SLOTS + NTSC_H_TOTAL - 1) % NTSC_H_TOTAL)
                pwm_at = 1'b1;
    end
endfunction
// h in the slot before the burst begins and ends
localparam [7:0] BURST_ON  = (NTSC_H_SYNC_START + NTSC_BURST_START + NTSC_H_TOTAL - 1) % NTSC_H_TOTAL;
localparam [7:0] BURST_OFF = (NTSC_H_SYNC_START + NTSC_BURST_START + NTSC_BURST_SLOTS + NTSC_H_TOTAL - 1) % NTSC_H_TOTAL;

// ---------------------------------------------------------------- the one process
always @(posedge fclk or negedge sysreset_n) begin
    if (!sysreset_n) begin
        ma       <= 17'd0;
        latch    <= 1'b0;
        service  <= 1'b0;
        serviced <= 1'b0;
        dtack_r  <= 1'b0;
        dtack_rel <= 1'b0;
        du_gap   <= 2'd3;
        du_cs_q  <= 1'b0;
        audstep  <= 1'b0;
        burst    <= 1'b0;
        ramoe    <= 1'b0;
        bufen    <= 1'b0;
        iocs     <= 1'b0;
        we_phase <= 1'b0;
        overlay  <= 1'b1;
        rom_cyc  <= 1'b0;
        h        <= 8'd0;
        v        <= 9'd0;
        vact     <= 1'b1;
        de       <= 1'b1;        // h=0, v=0 is the first active slot
        hsync_i  <= 1'b0;
        vsync_i  <= 1'b0;
        va       <= FB_PAGE0_WORD;
        page     <= 1'b0;
    end else begin
        // -------- cycle bookkeeping sampled on every fast edge
        dtack_rel <= du_cycle;                // see the note at dtack_n
        du_cs_q   <= du_cs;
        if (!du_cs) begin                     // (full while the select is on, so it stays on)
            if (du_cs_q)       du_gap <= 2'd0;
            else if (~&du_gap) du_gap <= du_gap + 2'd1;
        end
        if (as_n) begin
            serviced <= 1'b0;                 // AS seen high: the cycle is over
            if (rom_cyc) overlay <= 1'b0;     // AS rose after a real-ROM access
            rom_cyc <= 1'b0;
        end else begin
            if (rom_region) rom_cyc <= 1'b1;
            // soft switches: any write into the SWITCHES region, A2..A1 select
            if (sw_region & ~rw) begin
                if (a[2:1] == SW_PAGE0_OFF[1:0]) page    <= 1'b0;
                if (a[2:1] == SW_PAGE1_OFF[1:0]) page    <= 1'b1;
            end
        end

        // -------- slot schedule
        case (ph)
        3'd7: begin                            // ---- E0
            we_phase <= 1'b0;
            bufen    <= 1'b0;
            iocs     <= 1'b0;
            dtack_r  <= 1'b0;
            ramoe    <= 1'b0;                  // (not in the doc's E0 list; harmless, see README)
            if (service) serviced <= 1'b1;     // set wins over the AS-high clear above
            service  <= 1'b0;

            // for CPLD2, from the slot counter (it has no counter of its own for these):
            // AUDSTEP high for the first AUDIO_PWM_COUNT_SLOTS slots (256 fast clocks) of each
            // audio period, AUDIO_PWM_PERIODS periods to a line; BURST for NTSC_BURST_SLOTS
            // slots from NTSC_BURST_START slots after the slot where HSYNC begins, except on
            // the lines of vertical sync
            if (pwm_at(h, 0))                     audstep <= 1'b1;
            if (pwm_at(h, AUDIO_PWM_COUNT_SLOTS)) audstep <= 1'b0;
            if (h == BURST_ON)  burst <= ~vsync_i;
            if (h == BURST_OFF) burst <= 1'b0;

            // horizontal counter advances at E0
            if (h == H_TOTAL_M1) begin
                h  <= 8'd0;
                de <= vact;                    // vact already reflects the new line
            end else begin
                h  <= h + 8'd1;
            end
            if (h == H_ACTIVE_M1) de <= 1'b0;
            if (h == H_SYNC_END_M1) hsync_i <= 1'b0;
            if (h == H_SYNC_START_M1) begin
                hsync_i <= 1'b1;
                // vertical counter advances at the slot where HSYNC begins
                if (v == V_TOTAL_M1) begin
                    v    <= 9'd0;
                    vact <= 1'b1;
                    va   <= page ? FB_PAGE1_WORD : FB_PAGE0_WORD;   // frame start
                end else begin
                    v    <= v + 9'd1;
                end
                if (v == V_ACTIVE_M1)     vact    <= 1'b0;
                if (v == V_SYNC_START_M1) vsync_i <= 1'b1;
                if (v == V_SYNC_END_M1)   vsync_i <= 1'b0;
            end
        end
        3'd0: begin                            // ---- E1
            ma <= va;
        end
        3'd1: begin                            // ---- E2
            if (de) ramoe <= 1'b1;             // video read
        end
        3'd2: begin                            // ---- E3
            latch <= 1'b1;
        end
        3'd3: begin                            // ---- E4
            latch <= 1'b0;
            ma    <= a[17:1];
            if (de) va <= va + 17'd1;
            service <= svc_now;
            dtack_r <= svc_now;
            ramoe   <= svc_now & ram_sel & rw; // stays on only for a CPU read of RAM
        end
        3'd4: begin                            // ---- E5
            if (service) begin
                bufen <= 1'b1;
                iocs  <= io_region;
            end
        end
        3'd5: begin                            // ---- E6
            if (service & ram_sel & ~rw) we_phase <= 1'b1;
        end
        default: begin                         // ---- E7: nothing
        end
        endcase
    end
end

endmodule

// ---- pin block (written by pins.py from a fitter run; see hdl/README.md) ----
//PIN: CHIP "cpld1_mmu" ASSIGNED TO AN PLCC84
//PIN: sysreset_n     : 1
//PIN: A_13           : 2
//PIN: ma_0           : 4
//PIN: A_19           : 5
//PIN: A_15           : 6
//PIN: A_20           : 8
//PIN: A_8            : 9
//PIN: A_9            : 10
//PIN: A_21           : 11
//PIN: A_22           : 12
//PIN: de             : 15
//PIN: as_n           : 16
//PIN: A_4            : 17
//PIN: vsync          : 18
//PIN: A_5            : 20
//PIN: A_6            : 21
//PIN: A_7            : 22
//PIN: berr_n         : 24
//PIN: A_17           : 25
//PIN: vpa_n          : 27
//PIN: A_18           : 28
//PIN: A_0            : 29
//PIN: rw             : 30
//PIN: A_16           : 31
//PIN: iocs_n         : 33
//PIN: ramoe_n        : 34
//PIN: dtack_n        : 35
//PIN: romoe_n        : 36
//PIN: duartcs_n      : 37
//PIN: cpuclk         : 39
//PIN: A_14           : 40
//PIN: A_3            : 41
//PIN: A_1            : 44
//PIN: uds_n          : 45
//PIN: weu_n          : 46
//PIN: wel_n          : 48
//PIN: romwe_n        : 49
//PIN: hsync          : 50
//PIN: audstep        : 51
//PIN: burst          : 52
//PIN: ma_8           : 54
//PIN: ma_4           : 55
//PIN: ma_6           : 56
//PIN: ma_5           : 57
//PIN: ma_3           : 58
//PIN: ma_2           : 60
//PIN: ma_1           : 61
//PIN: ma_14          : 63
//PIN: ma_12          : 64
//PIN: ma_13          : 65
//PIN: ma_10          : 67
//PIN: ma_11          : 68
//PIN: ma_9           : 69
//PIN: ma_7           : 70
//PIN: lds_n          : 73
//PIN: A_12           : 74
//PIN: A_11           : 75
//PIN: A_10           : 76
//PIN: LATCH          : 77
//PIN: bufen_n        : 79
//PIN: ma_15          : 80
//PIN: ma_16          : 81
//PIN: fclk           : 83
//PIN: A_2            : 84
// ---- end pin block ----
