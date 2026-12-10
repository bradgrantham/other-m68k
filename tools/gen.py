#!/usr/bin/env python3
"""Generate headers, linker scripts, Verilog parameters, syscall stubs and docs from spec/board.json.

Usage: tools/gen.py [--spec spec/board.json] [--out generated]
Stdlib only. Output is deterministic; files are rewritten only if their content changed.
"""
import argparse, json, os, sys, collections

HDR = "Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`."

def hx(v, width=6):
    return "0x%0*X" % (width, int(v, 0) if isinstance(v, str) else v)

def n(v):
    return int(v, 0) if isinstance(v, str) else int(v)

def cident(s):
    return "".join(c if c.isalnum() else "_" for c in s).upper()

def write(path, text):
    old = None
    if os.path.exists(path):
        with open(path) as f:
            old = f.read()
    if old != text:
        with open(path, "w") as f:
            f.write(text)
        return True
    return False

def block_prefix(blk_name):
    return {"io": "IO", "switches": "SW"}.get(blk_name, blk_name.upper())

def field_items(reg):
    for f in reg.get("fields", []):
        w = f.get("width", 1)
        mask = ((1 << w) - 1) << f["bit"]
        yield f, w, mask

def is_pointer(ctype):
    return "*" in ctype

# ---------------------------------------------------------------- C header
def gen_hw_h(d):
    o = []
    A = o.append
    A("/* %s */" % HDR)
    A("#ifndef HW_H\n#define HW_H\n#include <stdint.h>\n")
    b = d["board"]
    A('#define BOARD_NAME "%s"' % b["name"])
    A("#define BOARD_REVISION %d" % b["revision"])
    A("#define OSC_HZ %dUL" % b["osc_hz"])
    A("#define CPU_CLOCK_HZ %dUL" % b["cpu_clock_hz"])
    A("#define SLOT_CPU_CLOCKS %d" % b["slot_cpu_clocks"])
    A("\n/* ---- memory regions ---- */")
    for r in d["memory_map"]:
        nm = cident(r["name"])
        A("#define %s_BASE %sUL" % (nm, hx(r["base"])))
        A("#define %s_SIZE %sUL" % (nm, hx(r["size"])))
        A("#define %s_END  (%s_BASE + %s_SIZE)" % (nm, nm, nm))
        if "image_size" in r:
            A("#define %s_IMAGE_SIZE %sUL /* bytes of the window the BIOS image occupies */" % (nm, hx(r["image_size"])))
    if "flash" in d:
        A("\n/* ---- flash (see spec \"flash\"): word writes, chip byte address N = ROM_BASE + 2N ---- */")
        for k, v in flash_consts(d):
            A("#define %s %s" % (k, v))
    if "lowpass_r_ohm" in d.get("audio", {}):
        A("\n/* ---- audio output filter (spec \"audio\"): first-order RC after the audio pin ---- */")
        A("#define AUDIO_LP_R_OHM %d" % d["audio"]["lowpass_r_ohm"])
        A("#define AUDIO_LP_C_NF %d" % d["audio"]["lowpass_c_nf"])
    au = d["audio"]
    line_slots = d["video"]["timing"]["ntsc"]["line_clocks"] // d["video"]["slot_clocks"]
    A("#define AUDIO_PWM_PERIODS %d       /* pulses per video line */" % au["pwm_periods"])
    A("#define AUDIO_PWM_PERIOD_SLOTS %d /* bus slots in one period */" % (line_slots // au["pwm_periods"]))
    A("#define AUDIO_PWM_COUNT_SLOTS %d  /* slots of each period in which the AUDIO register counts (256 fast clocks); a write waits for their end */" % au["pwm_count_slots"])
    A("#define AUDIO_PWM_FIRST_SLOT %d    /* slot of the line (0 = first slot of the picture) in which the first count begins */" % au["pwm_first_slot"])
    if "joystick" in d:
        jy = d["joystick"]
        A("\n/* ---- joystick / paddle port on the DUART's IP/OP pins (spec \"joystick\") ---- */")
        for k in ("up", "down", "left", "right", "fire", "spare"):
            A("#define JOY_IP_%s_BIT %d" % (k.upper(), jy["ip_" + k]))
            A("#define JOY_IP_%s (1u << %d)" % (k.upper(), jy["ip_" + k]))
        A("#define JOY_OP_DISCHARGE_BIT %d" % jy["op_discharge"])
        A("#define JOY_OP_DISCHARGE (1u << %d)" % jy["op_discharge"])
        A("#define PADDLE_C_NF %d" % jy["pot_c_nf"])
        A("#define PADDLE_FULL_SCALE_US %d" % jy["pot_full_scale_us"])
        A("#define JOY_ACR_PADDLES %s /* ACR while paddles are measured: counter mode X1/16, IP0/IP1 change interrupts */" % jy["acr_paddles"])
    A("\n/* ---- RAM layout ---- */")
    for r in d["ram_layout"]:
        nm = cident(r["name"])
        A("#define %s_BASE %sUL" % (nm, hx(r["base"])))
        A("#define %s_SIZE %sUL" % (nm, hx(r["size"])))
        A("#define %s_END  (%s_BASE + %s_SIZE)" % (nm, nm, nm))
    A("#define SYS_STACK_TOP SYSDATA_END")
    A("#define USER_STACK_TOP USER_END")
    v = d["video"]
    A("\n/* ---- video ---- */")
    A("#define VIDEO_WIDTH %d" % v["width"])
    A("#define VIDEO_HEIGHT %d" % v["height"])
    A("#define VIDEO_BPP %d" % v["bpp"])
    A("#define VIDEO_BYTES_PER_LINE %d" % v["bytes_per_line"])
    A("#define VIDEO_PAGE_COUNT %d" % len(v["pages"]))
    for i, p in enumerate(v["pages"]):
        A("#define FB_PAGE%d_ADDR %sUL" % (i, hx(p)))
    A("#define FB_SIZE (VIDEO_BYTES_PER_LINE * VIDEO_HEIGHT)")
    sa = v["safe_area"]
    assert all(sa[k] >= 0 for k in ("left", "top", "right", "bottom")), "video.safe_area: no negative margins"
    assert v["width"] - sa["left"] - sa["right"] >= sa["min_width"] and v["height"] - sa["top"] - sa["bottom"] >= sa["min_height"], \
        "video.safe_area: the margins leave less than min_width x min_height"
    A("/* the part of the page the display shows when the BIOS starts (video.safe_area); it is a setting:")
    A(" * programs ask sys_video_safe, the monitor's margin command and sys_set_video_safe change it */")
    A("#define VIDEO_SAFE_X %d" % sa["left"])
    A("#define VIDEO_SAFE_Y %d" % sa["top"])
    A("#define VIDEO_SAFE_WIDTH %d" % (v["width"] - sa["left"] - sa["right"]))
    A("#define VIDEO_SAFE_HEIGHT %d" % (v["height"] - sa["top"] - sa["bottom"]))
    A("#define VIDEO_SAFE_MIN_WIDTH %d   /* the least a rectangle may be: 40 columns and 20 rows of text */" % sa["min_width"])
    A("#define VIDEO_SAFE_MIN_HEIGHT %d" % sa["min_height"])
    assert v["format"] == "HSL314", "the pixel macro below is for the HSL314 format"
    A("#define HSL(h, s, l) ((uint8_t)(((h) << 5) | ((s) << 4) | (l)))   /* a pixel: hue 0..7, saturation 0..1, luminance 0..15 */")
    A("#define VIDEO_HIRES_WIDTH %d   /* with GPIO_HIRES: this many pixels a line, VIDEO_HIRES_BPP bits each, luminance only */" % v["hires_width"])
    A("#define VIDEO_HIRES_BPP %d" % v["hires_bpp"])
    for std, t in v["timing"].items():
        S = std.upper()
        for k in ("line_clocks", "h_active", "h_front", "h_sync", "h_back", "lines", "v_active", "v_bottom", "v_sync", "v_top"):
            A("#define VIDEO_%s_%s %d" % (S, k.upper(), t[k]))
        A("#define VIDEO_%s_FRAME_CLOCKS (%dUL * %dUL)" % (S, t["line_clocks"], t["lines"]))
    A("\n/* ---- registers ---- */")
    for blk_name, blk in d["registers"].items():
        prefix = block_prefix(blk_name)
        ctype = "uint16_t" if blk["width"] == 16 else "uint8_t"
        A("#define %s_BASE %sUL" % (prefix, hx(blk["base"])))
        for r in blk["regs"]:
            rn = cident(r["name"])
            A("#define %s_%s_OFFSET %d" % (prefix, rn, r["offset"]))
            A("#define %s_%s_ADDR (%s_BASE + %d)" % (prefix, rn, prefix, r["offset"]))
            A("#define %s_%s (*(volatile %s *)%s_%s_ADDR)" % (prefix, rn, ctype, prefix, rn))
            if "reset" in r:
                A("#define %s_%s_RESET %s" % (prefix, rn, hx(r["reset"], 4)))
            for f, w, mask in field_items(r):
                fn = "%s_%s" % (rn, cident(f["name"]))
                A("#define %s_BIT %d" % (fn, f["bit"]))
                if w == 1:
                    A("#define %s (1u << %d)" % (fn, f["bit"]))
                else:
                    A("#define %s_SHIFT %d" % (fn, f["bit"]))
                    A("#define %s_WIDTH %d" % (fn, w))
                    A("#define %s_MASK %s" % (fn, hx(mask, 4)))
        if blk_name == "switches":
            A("/* soft switches: writing any value performs the action */")
            for r in blk["regs"]:
                rn = cident(r["name"])
                A("#define SW_%s_SET() do { SW_%s = 0; } while (0)" % (rn, rn))
    A("\n/* ---- interrupts (autovectored) ---- */")
    for i in d["interrupts"]:
        nm = cident(i["name"])
        A("#define IRQ_%s_LEVEL %d" % (nm, i["level"]))
        A("#define IRQ_%s_VECTOR %d" % (nm, 24 + i["level"]))
        A("#define IRQ_%s_VECTOR_ADDR %s" % (nm, hx((24 + i["level"]) * 4, 3)))
    A("\n/* ---- syscall ABI ---- */")
    A("#define SYSCALL_TRAP %d" % d["syscall"]["trap"])
    A("#define SYSCALL_VECTOR %d" % (32 + d["syscall"]["trap"]))
    A("\n/* ---- serial (68681 channel A) ---- */")
    A("#define SERIAL_BAUD %d" % d["serial"]["baud"])
    A("#define DUART_XTAL_HZ %dUL" % d["serial"]["xtal_hz"])
    A("#define SERIAL_CSR_VALUE %s   /* CSRA: RX and TX baud code */" % hx(d["serial"]["csr"], 2))
    A("#define SERIAL_ACR_BRG_SET %d  /* ACR[7] */" % d["serial"]["acr_brg_set"])
    A("#define SERIAL_ACR_VALUE %s   /* ACR: baud set, no counter/timer, no IP interrupts */" % hx(d["serial"]["acr_brg_set"] << 7, 2))
    A("#define SERIAL_MR1_VALUE %s   /* MR1A: 8 bits, no parity, RxRDY interrupt */" % hx(d["serial"]["mr1"], 2))
    A("#define SERIAL_MR2_VALUE %s   /* MR2A: 1 stop bit, normal mode */" % hx(d["serial"]["mr2"], 2))
    for k, v in d["serial"]["cr_commands"].items():
        A("#define DUART_CR_%s %s" % (k, hx(v, 2)))
    A("\n#endif /* HW_H */")
    return "\n".join(o) + "\n"

# ---------------------------------------------------------------- gas include
def flash_consts(d):
    """(name, C/asm literal) pairs for the flash section."""
    f = d["flash"]
    rom = next(r for r in d["memory_map"] if r["name"] == "ROM")
    base = n(rom["base"])
    return [("FLASH_CHIP_SIZE", "%sUL" % hx(f["chip_size"])),
            ("FLASH_SECTOR_BYTES", "%sUL /* CPU view: two chips x %s */" % (hx(2 * n(f["sector_size"])), hx(f["sector_size"]))),
            ("FLASH_VOL_OFFSET", "%sUL /* FAT12 volume (drive C:) offset in the ROM window */" % hx(f["volume_offset"])),
            ("FLASH_VOL_SIZE", "%sUL" % hx(f["volume_size"])),
            ("FLASH_CMD1", "%sUL" % hx(base + 2 * n(f["cmd_addr1"]))),
            ("FLASH_CMD2", "%sUL" % hx(base + 2 * n(f["cmd_addr2"]))),
            ("FLASH_MFR_ID", hx(f["mfr_id"], 2)), ("FLASH_DEV_ID", hx(f["dev_id"], 2)),
            ("FLASH_T_BYTE_PROGRAM_US", str(f["t_byte_program_us"])),
            ("FLASH_T_SECTOR_ERASE_MS", str(f["t_sector_erase_ms"])),
            ("FLASH_T_CHIP_ERASE_MS", str(f["t_chip_erase_ms"]))]

def gen_hw_inc(d):
    o = ["/* %s */" % HDR, ""]
    A = o.append
    def eq(k, v): A("\t.equ %s, %s" % (k, v))
    b = d["board"]
    eq("CPU_CLOCK_HZ", b["cpu_clock_hz"])
    for r in d["memory_map"] + d["ram_layout"]:
        nm = cident(r["name"])
        eq(nm + "_BASE", hx(r["base"])); eq(nm + "_SIZE", hx(r["size"]))
        eq(nm + "_END", hx(n(r["base"]) + n(r["size"])))
        if "image_size" in r:
            eq(nm + "_IMAGE_SIZE", hx(r["image_size"]))
    if "flash" in d:
        for k, v in flash_consts(d):
            eq(k, v.split(" /*")[0].replace("UL", ""))
    eq("SYS_STACK_TOP", hx(n(d["ram_layout"][1]["base"]) + n(d["ram_layout"][1]["size"])))
    v = d["video"]
    eq("VIDEO_WIDTH", v["width"]); eq("VIDEO_HEIGHT", v["height"]); eq("VIDEO_BPP", v["bpp"])
    eq("VIDEO_BYTES_PER_LINE", v["bytes_per_line"]); eq("FB_SIZE", v["bytes_per_line"] * v["height"])
    for i, p in enumerate(v["pages"]):
        eq("FB_PAGE%d_ADDR" % i, hx(p))
    for std, t in v["timing"].items():
        for k in ("line_clocks", "h_active", "h_front", "h_sync", "h_back", "lines", "v_active", "v_bottom", "v_sync", "v_top"):
            eq("VIDEO_%s_%s" % (std.upper(), k.upper()), t[k])
    for blk_name, blk in d["registers"].items():
        prefix = block_prefix(blk_name)
        eq(prefix + "_BASE", hx(blk["base"]))
        for r in blk["regs"]:
            rn = cident(r["name"])
            eq("%s_%s_ADDR" % (prefix, rn), hx(n(blk["base"]) + r["offset"]))
            eq("%s_%s_OFFSET" % (prefix, rn), r["offset"])
            if "reset" in r:
                eq("%s_%s_RESET" % (prefix, rn), hx(r["reset"], 4))
            for f, w, mask in field_items(r):
                fn = "%s_%s" % (rn, cident(f["name"]))
                eq(fn + "_BIT", f["bit"])
                eq(fn + "_MASK", hx(mask, 4))
    for i in d["interrupts"]:
        nm = cident(i["name"])
        eq("IRQ_%s_LEVEL" % nm, i["level"])
        eq("IRQ_%s_VECTOR_ADDR" % nm, hx((24 + i["level"]) * 4, 3))
    eq("SYSCALL_TRAP", d["syscall"]["trap"])
    eq("SERIAL_BAUD", d["serial"]["baud"])
    eq("SERIAL_CSR_VALUE", hx(d["serial"]["csr"], 2))
    eq("SERIAL_ACR_BRG_SET", d["serial"]["acr_brg_set"])
    eq("SERIAL_ACR_VALUE", hx(d["serial"]["acr_brg_set"] << 7, 2))
    eq("SERIAL_MR1_VALUE", hx(d["serial"]["mr1"], 2)); eq("SERIAL_MR2_VALUE", hx(d["serial"]["mr2"], 2))
    for k, v in d["serial"]["cr_commands"].items():
        eq("DUART_CR_" + k, hx(v, 2))
    A("")
    for s in d["syscalls"]:
        eq("SYS_" + s["name"], s["num"])
    return "\n".join(o) + "\n"

# ---------------------------------------------------------------- linker scripts
def gen_memory_ld(d):
    rom = next(r for r in d["memory_map"] if r["name"] == "ROM")
    sysd = next(r for r in d["ram_layout"] if r["name"] == "SYSDATA")
    o = ["/* %s */" % HDR, "MEMORY", "{",
         "    ROM (rx)      : ORIGIN = %s, LENGTH = %s" % (hx(rom["base"]), hx(rom.get("image_size", rom["size"]))),
         "    SYSDATA (rwx) : ORIGIN = %s, LENGTH = %s" % (hx(sysd["base"]), hx(sysd["size"])),
         "}",
         "_sys_stack_top = ORIGIN(SYSDATA) + LENGTH(SYSDATA);",
         "_rom_base = ORIGIN(ROM);", "_rom_size = LENGTH(ROM);", ""]
    return "\n".join(o)

def gen_user_ld(d):
    user = next(r for r in d["ram_layout"] if r["name"] == "USER")
    o = ["/* %s */" % HDR, "MEMORY", "{",
         "    USER (rwx) : ORIGIN = %s, LENGTH = %s" % (hx(user["base"]), hx(user["size"])),
         "}",
         "_user_stack_top = ORIGIN(USER) + LENGTH(USER);", ""]
    return "\n".join(o)

# ---------------------------------------------------------------- video DAC
def dac_levels(d):
    """The composite levels the resistor network in video.dac gives, by superposition.

    Every pin drives a resistor into one node that also has a resistor to VCC and one to
    ground; the node voltage is sum(G_i * V_i) / sum(G).  An emitter follower takes off VBE
    and the series resistor and the load halve what is left.  IRE here are 1/100 of 714 mV at
    the load, measured from the blanking level."""
    import math
    k = d["video"]["dac"]
    g = lambda ohm: 1.0 / ohm
    gl = [g(r) for r in k["luma_ohm"]]                  # bit 0 .. bit 3
    gs, ga, gb, gc = g(k["sync_ohm"]), g(k["chroma_a_ohm"]), g(k["chroma_b_ohm"]), g(k["chroma_c_ohm"])
    gp, gg = g(k["pullup_ohm"]), g(k["ground_ohm"])
    total = sum(gl) + gs + ga + gb + gc + gp + gg
    voh, vcc = k["voh_v"], k["vcc_v"]
    div = k["load_ohm"] / (k["series_ohm"] + k["load_ohm"])
    node = lambda high: (voh * high + vcc * gp) / total  # high = conductance of the pins that are high
    load = lambda high: (node(high) - k["vbe_v"]) * div
    idle = ga + gb                                       # chroma pins at rest: A and B high, C low
    ire = 0.714 / 100.0
    r = {}
    r["node_ohm"] = 1.0 / total
    r["tip_v"], r["blank_v"] = load(idle), load(idle + gs)
    r["white_v"] = load(idle + gs + sum(gl))
    r["sync_mv"] = (r["blank_v"] - r["tip_v"]) * 1000
    r["white_mv"] = (r["white_v"] - r["blank_v"]) * 1000
    # luminance of each code, 0..1 of white
    r["luma"] = [sum(gl[b] for b in range(4) if (code >> b) & 1) / sum(gl) for code in range(16)]
    # the burst is the square wave (w, ~w, w) on A, B, C: it swings 2a.  Colour is (w, w, w):
    # a + b + c.  A set filters the square wave down to its fundamental, 4/pi times as large.
    sq = lambda gsw: voh * gsw / total * div * 1000      # mV peak to peak at the load
    r["burst_sq_mv"], r["colour_sq_mv"] = sq(2 * ga), sq(ga + gb + gc)
    r["burst_ire"] = r["burst_sq_mv"] * 4 / math.pi / 1000 / ire
    r["colour_ire"] = r["colour_sq_mv"] * 4 / math.pi / 1000 / ire
    r["chroma_over_burst"] = (ga + gb + gc) / (2 * ga)
    # switching colour on moves the mean by (c - (a + b)) / 2: ideally nothing
    r["colour_shift_ire"] = voh * (gc - ga - gb) / 2 / total * div / ire
    r["low_ire"] = -r["colour_ire"] / 2                  # colour on black: the trough
    r["high_ire"] = r["white_mv"] / 1000 / ire + r["colour_ire"] / 2
    r["node_min_v"], r["node_max_v"] = node(idle), node(idle + gs + sum(gl)) + voh * (ga + gb + gc) / 2 / total
    r["pin_ma"] = max((voh - node(idle)) * x for x in gl + [gs, ga, gb, gc]) * 1000
    return r

def check_dac(d):
    r = dac_levels(d)
    assert all(b > a for a, b in zip(r["luma"], r["luma"][1:])), "luminance codes must rise"
    assert 265 <= r["sync_mv"] <= 310, "sync should be about 286 mV at the load (%.0f)" % r["sync_mv"]
    assert 660 <= r["white_mv"] <= 760, "white should be about 714 mV above blanking (%.0f)" % r["white_mv"]
    assert 34 <= r["burst_ire"] <= 46, "the burst should be about 40 IRE peak to peak (%.1f)" % r["burst_ire"]
    assert abs(r["colour_shift_ire"]) < 1.0, "chroma pin C should be the parallel of A and B (colour moves the luminance %.2f IRE)" % r["colour_shift_ire"]
    assert r["node_min_v"] - d["video"]["dac"]["vbe_v"] > 0.25, "the follower needs the node above its VBE at sync tip"
    assert r["node_max_v"] < d["video"]["dac"]["voh_v"]
    assert r["pin_ma"] < 1.5, "keep the pins lightly loaded: their high level sags with current"
    # 100% colour bars reach 131 IRE and -23 IRE; stay about there
    assert r["high_ire"] < 135, "white with colour is %.0f IRE" % r["high_ire"]
    return r

# ---------------------------------------------------------------- audio input
# The single-slope converter of spec audio_in: what voltage each count of the AUDIO register
# stands for, and the sample that goes with it.  The emulator makes its counts from the same
# figures (generated/audio_in.h), so the two agree by construction; the hardware will not.
def audio_in(d, vcc=None):
    import math
    k = d["audio_in"]; vcc = vcc or k["vcc_v"]
    fclk = d["board"]["osc_hz"]
    tau = k["ramp_r_ohm"] * k["ramp_c_nf"] * 1e-9
    bias = vcc * k["bias_down_ohm"] / (k["bias_up_ohm"] + k["bias_down_ohm"])
    rth = k["bias_up_ohm"] * k["bias_down_ohm"] / (k["bias_up_ohm"] + k["bias_down_ohm"])
    gain = rth / (rth + k["filter_r1_ohm"] + k["filter_r2_ohm"])       # the divider loads the filter
    full = k["line_level_peak_v"] * gain                               # line level, peak, at the comparator
    window = d["audio"]["pwm_count_slots"] * d["board"]["slot_fast_clocks"]
    delay = k["comparator_delay_ns"] * 1e-9 * fclk                     # in fast clocks
    # where the ramp starts: the pin's low level, and the supply divided by the two resistors above it
    low = k["ramp_pin_low_v"] + (vcc - k["ramp_pin_low_v"]) * k["ramp_series_ohm"] / (k["ramp_r_ohm"] + k["ramp_series_ohm"])
    def ramp(t, tau_=tau):                                             # volts, t seconds after the release
        return vcc - (vcc - low) * math.exp(-max(t, 0.0) / tau_)
    def when(v, tau_=tau):                                             # seconds after the release at which the ramp is at v
        return -tau_ * math.log((vcc - v) / (vcc - low))
    # count n: the comparator's output was first seen high n - count_offset clocks after the release
    volts = [ramp((n - k["count_offset"] - 0.5 - delay) / fclk) for n in range(256)]
    sample = [min(255, max(0, int(round(128 + (v - bias) / full * 127)))) for v in volts]
    f1 = 1 / (2 * math.pi * k["filter_r1_ohm"] * k["filter_c1_nf"] * 1e-9)
    f2 = 1 / (2 * math.pi * k["filter_r2_ohm"] * k["filter_c2_nf"] * 1e-9)
    loss = lambda f: 10 * math.log10((1 + (f / f1) ** 2) * (1 + (f / f2) ** 2))
    line_hz = fclk / (d["video"]["timing"]["ntsc"]["line_clocks"] * d["board"]["osc_hz"] // d["board"]["cpu_clock_hz"])
    count = lambda v, tau_=tau: when(v, tau_) * fclk + delay + k["count_offset"] + 0.5
    tol = k["ramp_tolerance"]
    r = dict(tau=tau, bias=bias, gain=gain, full=full, window=window, delay=delay, volts=volts, sample=sample,
             f1=f1, f2=f2, loss_nyq=loss(line_hz / 2), loss_fs=loss(line_hz), line_hz=line_hz,
             lo_v=bias - full, hi_v=bias + full, count_lo=count(bias - full), count_hi=count(bias + full),
             count_hi_slow=count(bias + full, tau * (1 + tol)), count_lo_fast=count(bias - full, tau * (1 - tol)),
             mv_lo=(vcc - (bias - full)) / tau / fclk * 1e3, mv_hi=(vcc - (bias + full)) / tau / fclk * 1e3,
             end_v=ramp((window - 1) / fclk), end_v_slow=ramp((window - 1) / fclk, tau * (1 + tol)),
             vcc=vcc, cmp_lo=k["comparator_low_margin_v"], cmp_hi=vcc - k["comparator_high_margin_v"], low=low,
             # the capacitor going back down through the series resistor: the time to come within a
             # millivolt of where it starts, the time there is for it (a line less the count), the most current
             fall=k["ramp_series_ohm"] * k["ramp_c_nf"] * 1e-9 * math.log(vcc / 1e-3),
             rest=(d["video"]["timing"]["ntsc"]["line_clocks"] * d["board"]["osc_hz"] // d["board"]["cpu_clock_hz"] - window) / fclk,
             fall_ma=ramp((window - 1) / fclk) / k["ramp_series_ohm"] * 1e3)
    return r

def check_audio_in(d):
    k = d["audio_in"]; r = audio_in(d)
    # at the nominal supply and at both ends of its tolerance: the bias and the ramp follow the
    # supply, the signal's size and the comparator's margins do not
    for vcc in (k["vcc_v"], k["vcc_v"] * (1 - k["supply_tolerance"]), k["vcc_v"] * (1 + k["supply_tolerance"])):
        q = audio_in(d, vcc); at = " (supply %.2f V)" % vcc
        assert q["count_hi_slow"] < q["window"] - 1, "the ramp at its slowest does not reach the top of a line-level signal inside the count" + at
        assert q["count_lo_fast"] > k["count_offset"] + q["delay"] + 4, "the bottom of the signal is too close to the start of the ramp" + at
        assert q["lo_v"] >= q["cmp_lo"] and q["hi_v"] <= q["cmp_hi"], "the signal leaves the comparator's input range" + at
        assert q["lo_v"] > q["low"] + 0.2, "the signal's bottom must be above where the ramp starts" + at
        assert q["low"] >= q["cmp_lo"], "the ramp starts below the comparator's input range" + at
        assert q["fall"] * 10 < q["rest"], "the ramp's capacitor is not back down in time for the next conversion" + at
    return r

def gen_audio_in_h(d):
    k = d["audio_in"]; r = check_audio_in(d)
    o = ["/* %s */" % HDR, "#ifndef AUDIO_IN_H_GENERATED", "#define AUDIO_IN_H_GENERATED", "#include <stdint.h>", ""]
    A = o.append
    A("/* The audio input (spec audio_in): a ramp, a comparator and the AUDIO register's count.  The")
    A(" * figures are the spec's parts at their nominal values; the emulator converts with them and")
    A(" * audio_in_sample[] undoes them, so in the emulator the two agree exactly.  A board will not. */")
    for name, val, what in (
            ("AUDIO_IN_VCC_MV", k["vcc_v"] * 1e3, "the ramp charges toward this"),
            ("AUDIO_IN_RAMP_LOW_MV", r["low"] * 1e3, "where the ramp starts"),
            ("AUDIO_IN_RAMP_TAU_NS", r["tau"] * 1e9, "ramp_r_ohm x ramp_c_nf"),
            ("AUDIO_IN_BIAS_MV", r["bias"] * 1e3, "the comparator's input with no signal"),
            ("AUDIO_IN_FULL_MV", r["full"] * 1e3, "line level (1 V rms) at the jack, peak, at the comparator"),
            ("AUDIO_IN_LINE_PEAK_MV", k["line_level_peak_v"] * 1e3, "the same at the jack"),
            ("AUDIO_IN_DELAY_NS", k["comparator_delay_ns"], "comparator, from crossing to output"),
            ("AUDIO_IN_COUNT_OFFSET", k["count_offset"], "fast clocks CPLD2 adds"),
            ("AUDIO_IN_COUNT_MAX", r["window"] - 1, "the count when the comparator never trips"),
            ("AUDIO_IN_FILTER1_HZ", r["f1"], "corner of the first filter stage"),
            ("AUDIO_IN_FILTER2_HZ", r["f2"], "and of the second")):
        A("#define %-24s %-8d /* %s */" % (name, int(round(val)), what))
    A("")
    A("/* count -> unsigned sample: 128 is no signal, 1 V rms at the jack is full scale */")
    A("static const uint8_t audio_in_sample[256] = {")
    for i in range(0, 256, 16):
        A("    " + ", ".join("%3d" % v for v in r["sample"][i:i + 16]) + ",")
    A("};"); A(""); A("#endif"); A("")
    return "\n".join(o)

# The same table for the BIOS's recording handler (fw/irq_hsync.S), which keeps it beside the
# code so that it can be indexed from the program counter.
def gen_audio_in_inc(d):
    r = check_audio_in(d)
    o = ["/* %s */" % HDR, "/* audio_in_sample[] of audio_in.h as assembler bytes: count -> unsigned sample */",
         "\t.macro\tAUDIO_IN_SAMPLE_BYTES"]
    for i in range(0, 256, 16):
        o.append("\t.byte\t" + ", ".join("%d" % v for v in r["sample"][i:i + 16]))
    o += ["\t.endm", ""]
    return "\n".join(o)

# ---------------------------------------------------------------- palette
# What a television makes of a framebuffer byte.  This is a MODEL of an ideal NTSC receiver,
# not a measurement: no revision 2 board exists yet.  It is stated here and nowhere else;
# the emulator, the SDK and the host tools take generated/palette.h.
#   luminance  the 16 codes as the four luminance resistors of video.dac weigh them (nearly
#              even steps, black at the blanking level);
#   chroma     a square wave whose size against the burst's is a ratio of the three chroma
#              resistors.  The receiver scales everything so that the burst is 20 IRE of
#              amplitude (40 peak to peak), and the burst is a square wave too, so the ratio
#              is what counts: with the proposed values (1.49) a colour is 30 IRE of
#              amplitude, 0.30 of white, whatever its luminance;
#   hue        code n leads the burst by n eighths of a cycle, and the burst sits at 180
#              degrees on the (B-Y, R-Y) plane, so the angle is 180 + 45 n degrees;
#   red, green and blue from Y, U = 0.492 (B-Y) and V = 0.877 (R-Y) as broadcast, cut off at
#              black and at white where a dark or a bright colour asks for more than the tube
#              can give.
# A real set will differ: the square wave has harmonics, and a pixel is only half a
# subcarrier cycle long, so a single coloured pixel cannot show its hue (the model gives
# every pixel its full colour).
BURST_AMPLITUDE = 0.20          # of white
HUE0_DEGREES, HUE_STEP_DEGREES = 180.0, 45.0
# The nearest-colour table: steps of red, green and blue, and the weight of each in "nearest".
# Green has the finest steps and the most weight because it carries most of the luminance,
# and an eye sees an error of luminance before one of colour; blue has the coarsest.  The
# table goes one step past each end of 0..255: error diffusion asks for colours that are a
# little out of range when it is in debt against an edge (a pale blue wants more blue than
# white has), and if the table could not see the debt its choice would never change to pay
# it.  Of the divisions tried, this one left the least luminance noise in dithered pictures
# for its size (2026-11-28, docs/rev2-plan.md).
NEAREST_SHIFTS = (4, 3, 5)      # a step is 1 << shift: 19, 35 and 11 steps with the two beyond the ends
NEAREST_WEIGHTS = (2, 4, 1)

def palette_rgb(d):
    """[(r, g, b)] * 256, each 0..255: the modelled colour of every framebuffer byte."""
    import math
    r = check_dac(d)
    chroma = r["chroma_over_burst"] * BURST_AMPLITUDE
    out = []
    for byte in range(256):
        hue, sat, lum = (byte >> 5) & 7, (byte >> 4) & 1, byte & 15
        y = r["luma"][lum]
        c = chroma if sat else 0.0
        th = (HUE0_DEGREES + HUE_STEP_DEGREES * hue) * math.pi / 180.0
        u, v = c * math.cos(th), c * math.sin(th)
        rgb = (y + 1.140 * v, y - 0.395 * u - 0.581 * v, y + 2.032 * u)
        out.append(tuple(int(min(max(x, 0.0), 1.0) * 255.0 + 0.5) for x in rgb))
    return out

def palette_nearest(pal):
    """For red, green and blue in the steps of NEAREST_SHIFTS (-16, 0, 16 .. 256, 272 for a
    shift of 4), the byte whose modelled colour is nearest, red varying slowest.  A grey is
    the byte with hue 0, and of two bytes that look the same the lower is taken, so the
    table does not depend on the machine that makes it."""
    wr, wg, wb = NEAREST_WEIGHTS
    seen, cand = set(), []
    for byte, c in enumerate(pal):
        if (byte >> 4) & 1 == 0 and byte >> 5:
            continue                    # a grey with hue bits set looks like the grey without
        if c not in seen:
            seen.add(c); cand.append((c[0], c[1], c[2], byte))
    rs, gs, bs = ([(k - 1) << sh for k in range((256 >> sh) + 3)] for sh in NEAREST_SHIFTS)
    out = []
    for r in rs:
        dr = [(wr * (r - c[0]) ** 2, c) for c in cand]
        for g in gs:
            dg = [(x + wg * (g - c[1]) ** 2, c[2], c[3]) for x, c in dr]
            for b in bs:
                out.append(min((x + wb * (b - cb) ** 2, byte) for x, cb, byte in dg)[1])
    return out

def gen_palette_h(d):
    pal = palette_rgb(d)
    o = ["/* %s */" % HDR, "#ifndef PALETTE_H", "#define PALETTE_H", "#include <stdint.h>", ""]
    A = o.append
    A("/* The red, green and blue (0..255) that each framebuffer byte shows: a pixel is hue (bits 7..5),")
    A(" * saturation (bit 4) and luminance (bits 3..0), HSL(h, s, l) in hw.h.  This is a MODEL of an ideal")
    A(" * NTSC set fed by the resistors of spec video.dac (tools/gen.py, \"palette\"), not a measurement.")
    A(" * It is the one statement of what the bytes look like: the emulator draws with it, and programs")
    A(" * that turn pictures into bytes or bytes into pictures (sdk/bmp.c, sdk/sstv_enc.c) work from it. */")
    A("static const uint8_t video_rgb[256][3] = {")
    for byte in range(0, 256, 4):
        row = ", ".join("{ %3d, %3d, %3d }" % pal[b] for b in range(byte, byte + 4))
        note = ""
        if byte % 16 == 0:
            note = "   /* hue %d, %s */" % (byte >> 5, "colour" if byte & 16 else "grey")
        A("    %s,%s" % (row, note))
    A("};")
    A("")
    chroma = check_dac(d)["chroma_over_burst"] * BURST_AMPLITUDE
    A("/* The model's colours before they are cut off at black and white: a coloured byte is its grey plus")
    A(" * a chroma of this size (times 256, on the scale where white is 255), the same for every hue and")
    A(" * luminance, at %d + %d * hue degrees on the plane of U = 0.492 (B - Y) and V = 0.877 (R - Y)." % (HUE0_DEGREES, HUE_STEP_DEGREES))
    A(" * Mixing bytes cannot give a colour more saturated than that. */")
    A("#define VIDEO_CHROMA_X256 %d" % int(chroma * 255.0 * 256.0 + 0.5))
    A("")
    near = palette_nearest(pal)
    step = tuple(1 << sh for sh in NEAREST_SHIFTS)
    nr, ng, nb = ((256 >> sh) + 3 for sh in NEAREST_SHIFTS)
    A("/* The byte whose colour above is nearest to a given red, green and blue:")
    A(" * video_nearest[VIDEO_NEAREST_INDEX(r, g, b)].  Each may be a little outside 0..255, between its")
    A(" * VIDEO_NEAREST_x_MIN and _MAX, which is one step of the table past each end: error diffusion asks")
    A(" * for such colours when it is in debt against an edge, and has to be answered.  The table has %d" % nr)
    A(" * steps of red, %d of green and %d of blue, and nearest is by the squares of the differences" % (ng, nb))
    A(" * weighted %d : %d : %d, so it is coarse: it is for error diffusion, which needs a good choice at once" % NEAREST_WEIGHTS)
    A(" * and corrects the rest itself. */")
    for name, st in zip("RGB", step):
        A("#define VIDEO_NEAREST_%s_MIN (-%d)" % (name, st))
        A("#define VIDEO_NEAREST_%s_MAX %d" % (name, 255 + st))
    A("#define VIDEO_NEAREST_INDEX(r, g, b) (((((r) + %d) >> %d) * %d + (((g) + %d) >> %d)) * %d + (((b) + %d) >> %d))"
      % (step[0] + step[0] // 2, NEAREST_SHIFTS[0], ng, step[1] + step[1] // 2, NEAREST_SHIFTS[1], nb, step[2] + step[2] // 2, NEAREST_SHIFTS[2]))
    A("static const uint8_t video_nearest[%d * %d * %d] = {" % (nr, ng, nb))
    for i in range(0, len(near), 2 * nb):
        A("    " + ",".join("%3d" % x for x in near[i:i + 2 * nb]) + ",")
    A("};")
    A("")
    A("#endif /* PALETTE_H */")
    return "\n".join(o) + "\n"

# ---------------------------------------------------------------- Verilog
def gen_vh(d):
    o = ["// %s" % HDR, "`ifndef BOARD_PARAMS_VH", "`define BOARD_PARAMS_VH", ""]
    A = o.append
    b = d["board"]
    A("localparam OSC_HZ = %d;" % b["osc_hz"])
    A("localparam CPU_CLOCK_HZ = %d;" % b["cpu_clock_hz"])
    A("localparam SLOT_FAST_CLOCKS = %d;" % b["slot_fast_clocks"])
    A("")
    for r in d["memory_map"]:
        nm = cident(r["name"])
        base, size = n(r["base"]), n(r["size"])
        A("localparam [23:0] %s_BASE = 24'h%06X;" % (nm, base))
        A("localparam [23:0] %s_SIZE = 24'h%06X;" % (nm, size))
        # number of high address bits that must match (A23 down)
        bits = 24 - (size.bit_length() - 1)
        A("localparam %s_DECODE_BITS = %d; // compare A23..A%d against %s_BASE" % (nm, bits, 24 - bits, nm))
    if "flash" in d:
        f = d["flash"]
        rom_base = n(next(r for r in d["memory_map"] if r["name"] == "ROM")["base"])
        A("// flash command addresses (CPU view, word writes) and JEDEC IDs")
        A("localparam [23:0] FLASH_CMD1 = 24'h%06X;" % (rom_base + 2 * n(f["cmd_addr1"])))
        A("localparam [23:0] FLASH_CMD2 = 24'h%06X;" % (rom_base + 2 * n(f["cmd_addr2"])))
        A("localparam [7:0]  FLASH_MFR_ID = 8'h%02X;" % n(f["mfr_id"]))
        A("localparam [7:0]  FLASH_DEV_ID = 8'h%02X;" % n(f["dev_id"]))
        A("localparam [23:0] FLASH_SECTOR_BYTES = 24'h%06X; // CPU view, both chips" % (2 * n(f["sector_size"])))
    A("")
    v = d["video"]
    pages = [n(p) for p in v["pages"]]
    his = {p >> 18 for p in pages}
    assert len(his) == 1, "framebuffer pages must share byte address bits 19..18 (CPLD2 drives them as a constant during the video fetch)"
    A("localparam [1:0] FB_PAGE_HI = 2'd%d; // byte address bits 19..18 of every framebuffer page: MA18..MA17 during the video fetch" % his.pop())
    for i, p in enumerate(pages):
        A("localparam [16:0] FB_PAGE%d_WORD = 17'h%05X; // (byte address %s >> 1) & 0x1FFFF: MA16..MA0 at the frame start" % (i, (p >> 1) & 0x1FFFF, hx(p)))
    sc = v["slot_clocks"]
    for std, t in v["timing"].items():
        S = std.upper()
        A("// %s horizontal values in slots (%d CPU clocks each), vertical in lines" % (S, sc))
        A("localparam %s_H_TOTAL  = %d;" % (S, t["line_clocks"] // sc))
        A("localparam %s_H_ACTIVE = %d;" % (S, t["h_active"] // sc))
        A("localparam %s_H_SYNC_START = %d;" % (S, (t["h_active"] + t["h_front"]) // sc))
        A("localparam %s_H_SYNC_END   = %d;" % (S, (t["h_active"] + t["h_front"] + t["h_sync"]) // sc))
        A("localparam %s_V_TOTAL  = %d;" % (S, t["lines"]))
        A("localparam %s_V_ACTIVE = %d;" % (S, t["v_active"]))
        A("localparam %s_V_SYNC_START = %d;" % (S, t["v_active"] + t["v_bottom"]))
        A("localparam %s_V_SYNC_END   = %d;" % (S, t["v_active"] + t["v_bottom"] + t["v_sync"]))
        assert t["line_clocks"] % sc == 0 and t["h_active"] % sc == 0 and t["h_front"] % sc == 0 and t["h_sync"] % sc == 0 and t["h_back"] % sc == 0, "horizontal timing must be slot multiples"
        assert t["h_active"] + t["h_front"] + t["h_sync"] + t["h_back"] == t["line_clocks"]
        assert t["v_active"] + t["v_bottom"] + t["v_sync"] + t["v_top"] == t["lines"]
        # The colour burst: CPLD1 times it from its slot counter.  It starts burst_start_slots
        # slots after the leading edge of HSYNC and lasts burst_slots.
        bs, bn, total = t["burst_start_slots"], t["burst_slots"], t["line_clocks"] // sc
        assert bs >= t["h_sync"] // sc + 1, "the burst must start after the end of HSYNC"
        assert 8 <= bn <= 11, "the burst must be 8 to 11 subcarrier cycles"
        assert (t["h_sync"] + t["h_back"]) // sc > bs + bn, "the burst must end before the picture starts"
        A("localparam %s_BURST_START = %d; // slots after the leading edge of HSYNC" % (S, bs))
        A("localparam %s_BURST_SLOTS = %d; // its length: one subcarrier cycle a slot" % (S, bn))
        # Audio: pwm_periods pulses a line; in each period CPLD1 holds AUDSTEP high for
        # pwm_count_slots slots, in which CPLD2's AUDIO register counts once round.
        au = d["audio"]
        assert total % au["pwm_periods"] == 0, "a line must be a whole number of audio periods"
        assert au["pwm_count_slots"] * sc * 2 == 256, "the count must be 256 fast clocks: the 8-bit register goes once round"
        assert au["pwm_count_slots"] < total // au["pwm_periods"], "each period needs slots in which a write can land"
        assert 0 <= au["pwm_first_slot"] < total // au["pwm_periods"]
        A("localparam AUDIO_PWM_PERIODS      = %d; // pulses per line" % au["pwm_periods"])
        A("localparam AUDIO_PWM_PERIOD_SLOTS = %d; // slots in one period" % (total // au["pwm_periods"]))
        A("localparam AUDIO_PWM_COUNT_SLOTS  = %d; // slots of each period in which AUDSTEP is high (256 fast clocks)" % au["pwm_count_slots"])
        A("localparam AUDIO_PWM_FIRST_SLOT   = %d; // slot of the line in which the first count begins" % au["pwm_first_slot"])
    A("")
    for blk_name, blk in d["registers"].items():
        if blk["width"] != 16:
            continue                     # external chips (DUART) are not CPLD registers
        prefix = block_prefix(blk_name)
        for r in blk["regs"]:
            A("localparam [3:0] %s_%s_OFF = 4'd%d; // byte offset %d" % (prefix, cident(r["name"]), r["offset"] // 2, r["offset"]))
            for f, w, mask in field_items(r):
                A("localparam %s_%s_BIT = %d;" % (cident(r["name"]), cident(f["name"]), f["bit"]))
    idreg = next(r for r in d["registers"]["io"]["regs"] if r["name"] == "ID")
    A("localparam [15:0] ID_VALUE = 16'h%04X;" % n(idreg["reset"]))
    A("")
    for i in d["interrupts"]:
        A("localparam [2:0] IRQ_%s_LEVEL = 3'd%d;" % (cident(i["name"]), i["level"]))
    A("")
    A("`endif")
    return "\n".join(o) + "\n"

# ---------------------------------------------------------------- syscalls
def classify_args(s):
    """Return list of (ctype, name, reg) following the ABI register order."""
    abi = None
    dregs = iter(["d1", "d2", "d3"]); aregs = iter(["a0", "a1"])
    out = []
    for ctype, name in s["args"]:
        reg = next(aregs) if is_pointer(ctype) else next(dregs)
        out.append((ctype, name, reg))
    return out

# C linkage for the prototypes, so that C++ sources (BIOS or user programs) can include the headers
CXX_OPEN = ["#ifdef __cplusplus", 'extern "C" {', "#endif", ""]
CXX_CLOSE = ["#ifdef __cplusplus", "}", "#endif", ""]

def gen_syscalls_h(d):
    o = ["/* %s */" % HDR, "#ifndef SYSCALLS_H", "#define SYSCALLS_H", "#include <stdint.h>", ""] + CXX_OPEN
    A = o.append
    A("#define SYSCALL_TRAP %d" % d["syscall"]["trap"])
    A("")
    A("/* ---- ABI constants ---- */")
    for k, v in d["abi"]["constants"].items():
        A("#define %s %d" % (k, v))
    A("")
    A("/* ---- ABI structures ---- */")
    for name, fields in d["abi"]["structs"].items():
        A("struct %s {" % name)
        for ctype, fname in fields:
            A("    %s %s;" % (ctype, fname))
        A("};")
    A("")
    A("/* ---- syscall numbers ---- */")
    A("enum {")
    for s in d["syscalls"]:
        A("    SYS_%s = %d," % (s["name"], s["num"]))
    A("    SYS_COUNT = %d" % (max(s["num"] for s in d["syscalls"]) + 1))
    A("};")
    A("")
    A("/* ---- user-side prototypes (implemented by generated/syscall_stubs.S) ---- */")
    for s in d["syscalls"]:
        args = ", ".join("%s %s" % (t, nme) for t, nme in s["args"]) or "void"
        A("%s sys_%s(%s); /* %s */" % (s["ret"], s["name"], args, s["desc"]))
    A("")
    o += CXX_CLOSE
    A("#endif /* SYSCALLS_H */")
    return "\n".join(o) + "\n"

# The messages between the RP2354B and the BIOS (spec link) as C constants, in a header that
# depends on nothing else: the BIOS, the emulator and the RP2354B's firmware all include it.
def gen_link_h(d):
    k = d["link"]
    import textwrap
    def para(text, indent):
        return textwrap.wrap(text, 96, initial_indent=" * " + indent, subsequent_indent=" * " + indent)
    o = ["/* %s */" % HDR, "/* The link between the RP2354B (USB keyboard and mouse) and the BIOS: spec/board.json, link.",
         " *"] + para(k["framing"], "") + [" *", " * To the BIOS, through CPLD2's receiver (LINKDATA):"]
    for m in k["to_bios"]:
        o.append(" *   %-7s %d bytes  %s" % (m["name"], m["bytes"], m["layout"]))
        o += para(m["desc"], "      ")
    o += [" *", " * From the BIOS, one byte written to LINKDATA:"]
    for m in k["from_bios"]:
        o.append(" *   %-7s %s" % (m["name"], m["byte"]))
        o += para(m["desc"], "      ")
    o += [" */", "#ifndef GENERATED_LINK_H", "#define GENERATED_LINK_H", ""]
    for kk, vv in k["constants"].items():
        o.append("#define %-22s %s" % (kk, vv))
    o += ["#define %-22s %d    /* the RP2354B's clock on the link, Hz: a byte is 11 bits */" % ("LINK_CLOCK_HZ", k["clock_hz"]),
          "#define %-22s %d    /* mouse messages a second at most (abi.constants MOUSE_RATE) */" % ("LINK_MOUSE_RATE", d["abi"]["constants"]["MOUSE_RATE"]),
          "", "#endif", ""]
    return "\n".join(o)

def rp_pin_list(d):
    """[(gpio, signal, entry)] for the RP2354B's 48 pins, in order; every pin once."""
    out = {}
    for e in d["rp"]["pins"]:
        for i, name in enumerate(e["signals"]):
            g = e["gpio"] + i
            if g in out or not 0 <= g <= 47:
                raise SystemExit("rp.pins: GPIO %d given twice or out of range (%s)" % (g, name))
            out[g] = (g, name, e)
    if len(out) != 48:
        raise SystemExit("rp.pins: %d of 48 pins given" % len(out))
    return [out[g] for g in range(48)]

def gen_rp_pins_h(d):
    import textwrap
    o = ["/* %s */" % HDR, "/* The RP2354B's pins on the board: spec/board.json, rp.", " *"]
    o += textwrap.wrap(d["rp"]["desc"], 96, initial_indent=" * ", subsequent_indent=" * ")
    o += [" */", "#ifndef GENERATED_RP_PINS_H", "#define GENERATED_RP_PINS_H", ""]
    last = None
    for g, name, e in rp_pin_list(d):
        if e is not last:
            o += textwrap.wrap("%s (%s)" % (e["desc"], e["dir"]), 96, initial_indent="/* ", subsequent_indent="   ")
            o[-1] += " */"
            last = e
        if not name.startswith("SPARE"):
            o.append("#define RP_PIN_%-10s %d" % (name, g))
    o += ["", "#endif", ""]
    return "\n".join(o)

def gen_syscall_stubs(d):
    o = ["/* %s */" % HDR,
         "/* User-side TRAP stubs. m68k-elf gcc passes every argument on the stack, 4 bytes each,",
         "   first argument at 4(sp). Integer args go to d1..d3 and pointer args to a0..a1 in order;",
         "   d2/d3 are callee-saved so they are preserved around the trap. */",
         "\t.text", ""]
    A = o.append
    trap = d["syscall"]["trap"]
    for s in d["syscalls"]:
        args = classify_args(s)
        saves = [r for _, _, r in args if r in ("d2", "d3")]
        A("\t.globl sys_%s" % s["name"])
        A("\t.type sys_%s, @function" % s["name"])
        A("sys_%s:" % s["name"])
        off = 4
        if saves:
            A("\tmovem.l %s,-(%%sp)" % "/".join("%" + r for r in saves))
            off += 4 * len(saves)
        for i, (ctype, name, reg) in enumerate(args):
            A("\tmove.l %d(%%sp),%%%s" % (off + 4 * i, reg))
        if s["num"] < 128:
            A("\tmoveq #%d,%%d0" % s["num"])
        else:
            A("\tmove.l #%d,%%d0" % s["num"])
        A("\ttrap #%d" % trap)
        if saves:
            A("\tmovem.l (%%sp)+,%s" % "/".join("%" + r for r in saves))
        A("\trts")
        A("")
    return "\n".join(o)

def gen_syscall_dispatch(d):
    o = ["/* %s */" % HDR,
         "/* Included by the BIOS trap handler. Expects `struct trap_frame *f` with fields",
         "   d0,d1,d2,d3,a0,a1 (uint32_t) and sets `uint32_t ret`. Each bios_<name>() is",
         "   implemented by the BIOS with the C prototype from generated/syscalls.h. */",
         "switch (f->d0 & 0xFFFF) {"]
    A = o.append
    for s in d["syscalls"]:
        args = classify_args(s)
        call = "bios_%s(%s)" % (s["name"], ", ".join("(%s)f->%s" % (t, r) for t, _, r in args))
        if s["ret"] == "void":
            A("case SYS_%s: %s; ret = 0; break;" % (s["name"], call))
        else:
            A("case SYS_%s: ret = (uint32_t)%s; break;" % (s["name"], call))
    A("default: ret = (uint32_t)E_NOSYS; break;")
    A("}")
    return "\n".join(o) + "\n"

def gen_bios_protos(d):
    o = ["/* %s */" % HDR, "#ifndef BIOS_SYSCALLS_H", "#define BIOS_SYSCALLS_H", "#include \"syscalls.h\"", ""] + CXX_OPEN
    for s in d["syscalls"]:
        args = ", ".join("%s %s" % (t, nme) for t, nme in s["args"]) or "void"
        o.append("%s bios_%s(%s);" % (s["ret"], s["name"], args))
    o += [""] + CXX_CLOSE + ["#endif", ""]
    return "\n".join(o)

# ---------------------------------------------------------------- emulator tables
def gen_emu_map(d):
    o = ["/* %s */" % HDR, "#ifndef EMU_MAP_H", "#define EMU_MAP_H", "#include <stdint.h>", '#include "hw.h"', ""]
    A = o.append
    A("enum emu_region_kind { EMU_RAM, EMU_ROM, EMU_IO, EMU_SWITCHES, EMU_DUART };")
    A("struct emu_region { const char *name; uint32_t base, size; enum emu_region_kind kind; };")
    A("static const struct emu_region emu_regions[] = {")
    kinds = {"ram": "EMU_RAM", "rom": "EMU_ROM"}
    for r in d["memory_map"]:
        k = kinds.get(r["kind"], {"SWITCHES": "EMU_SWITCHES", "DUART": "EMU_DUART"}.get(r["name"], "EMU_IO"))
        A('    { "%s", %s, %s, %s },' % (r["name"], hx(r["base"]), hx(r["size"]), k))
    A("};")
    A("#define EMU_REGION_COUNT %d" % len(d["memory_map"]))
    A("")
    for blk_name, blk in d["registers"].items():
        prefix = block_prefix(blk_name)
        A("static const char *const emu_%s_reg_names[] = {" % blk_name)
        names = {}
        for r in blk["regs"]:
            i = r["offset"] // 2
            names[i] = (names[i] + "/" + r["name"]) if i in names else r["name"]
        cnt = max(names) + 1
        for i in range(cnt):
            A('    "%s",' % names.get(i, "?"))
        A("};")
        A("#define EMU_%s_REG_COUNT %d" % (prefix, cnt))
    A("")
    A("static const char *const emu_syscall_names[] = {")
    names = {s["num"]: s["name"] for s in d["syscalls"]}
    for i in range(max(names) + 1):
        A('    "%s",' % names.get(i, "?"))
    A("};")
    A("")
    A("#endif")
    return "\n".join(o) + "\n"

# ---------------------------------------------------------------- docs
def gen_doc(d):
    o = ["<!-- %s -->" % HDR, "# %s hardware reference" % d["board"]["name"], ""]
    A = o.append
    A(d["board"]["desc"]); A("")
    A("CPU clock %.3f MHz from a %.0f MHz oscillator; one slot = %d CPU clocks." % (d["board"]["cpu_clock_hz"] / 1e6, d["board"]["osc_hz"] / 1e6, d["board"]["slot_cpu_clocks"])); A("")
    A("## Memory map"); A("")
    A("| Region | Start | End | Size | Kind | Notes |"); A("|---|---|---|---|---|---|")
    for r in d["memory_map"]:
        A("| %s | %s | %s | %d KB | %s | %s |" % (r["name"], hx(r["base"]), hx(n(r["base"]) + n(r["size"]) - 1), n(r["size"]) // 1024, r["kind"], r["desc"]))
    A(""); A(d["unmapped_policy"]); A("")
    if "flash" in d:
        f = d["flash"]
        A("## Flash ROM"); A("")
        A("%s. Chip %d KB, sectors %d bytes per chip (%d bytes in the CPU's word view)." % (f["device"], n(f["chip_size"]) // 1024, n(f["sector_size"]), 2 * n(f["sector_size"]))); A("")
        A(f["desc"]); A("")
        A(f["volume_desc"]); A("")
        A("| Constant | Value |"); A("|---|---|")
        for k, v in flash_consts(d):
            A("| %s | %s |" % (k, v.split(" /*")[0]))
        A("")
    A("## RAM layout"); A("")
    A("| Area | Start | End | Size | Purpose |"); A("|---|---|---|---|---|")
    for r in d["ram_layout"]:
        A("| %s | %s | %s | %d bytes | %s |" % (r["name"], hx(r["base"]), hx(n(r["base"]) + n(r["size"]) - 1), n(r["size"]), r["desc"]))
    A("")
    v = d["video"]
    A("## Video"); A("")
    A("%dx%d, %d bpp %s. %s" % (v["width"], v["height"], v["bpp"], v["format"], v["pixel_desc"])); A("")
    A("Pages: " + ", ".join("page %d at %s" % (i, hx(p)) for i, p in enumerate(v["pages"]))); A("")
    A("Encoder: " + v["encoder"]); A("")
    A("| Standard | Line clocks | H active/front/sync/back | Lines | V active/bottom/sync/top | Rates |"); A("|---|---|---|---|---|---|")
    for std, t in v["timing"].items():
        hz = d["board"]["cpu_clock_hz"] / t["line_clocks"]
        A("| %s | %d | %d/%d/%d/%d | %d | %d/%d/%d/%d | %.3f kHz, %.2f Hz |" % (std.upper(), t["line_clocks"], t["h_active"], t["h_front"], t["h_sync"], t["h_back"], t["lines"], t["v_active"], t["v_bottom"], t["v_sync"], t["v_top"], hz / 1e3, hz / t["lines"]))
    A(""); A(v["timing_note"]); A(""); A(v["line_origin"]); A("")
    k = v["dac"]; r = check_dac(d)
    A("### Video output network"); A("")
    A(k["desc"]); A("")
    A("| from | resistor |"); A("|---|---|")
    for b in (3, 2, 1, 0):
        A("| LUMA%d | %d |" % (b, k["luma_ohm"][b]))
    A("| CSYNC | %d |" % k["sync_ohm"])
    A("| CHROMA0 (A) | %d |" % k["chroma_a_ohm"]); A("| CHROMA1 (B) | %d |" % k["chroma_b_ohm"]); A("| CHROMA2 (C) | %d |" % k["chroma_c_ohm"])
    A("| +5 V | %d |" % k["pullup_ohm"]); A("| ground | %d |" % k["ground_ohm"])
    A("| follower to jack | %d in series |" % k["series_ohm"]); A("")
    A("Computed from those, with the pins' high level taken as %.1f V and a %d ohm load:" % (k["voh_v"], k["load_ohm"])); A("")
    A("| quantity | value | wanted |"); A("|---|---|---|")
    A("| sync, blanking to tip | %.0f mV | 286 mV |" % r["sync_mv"])
    A("| white above blanking | %.0f mV | 714 mV |" % r["white_mv"])
    A("| burst, fundamental, peak to peak | %.1f IRE (a square wave of %.0f mV) | 40 IRE |" % (r["burst_ire"], r["burst_sq_mv"]))
    A("| colour, fundamental, peak to peak | %.1f IRE (a square wave of %.0f mV) | |" % (r["colour_ire"], r["colour_sq_mv"]))
    A("| colour against burst | %.2f | |" % r["chroma_over_burst"])
    A("| luminance moved by switching colour on | %+.2f IRE | 0 |" % r["colour_shift_ire"])
    A("| lowest and highest excursion (colour on black, colour on white) | %.0f and %.0f IRE | 100%% colour bars: -23 and 131 |" % (r["low_ire"], r["high_ire"]))
    A("| at the load: sync tip, blanking, white | %.2f, %.2f, %.2f V | |" % (r["tip_v"], r["blank_v"], r["white_v"]))
    A("| the node: lowest, highest, impedance | %.2f V, %.2f V, %.0f ohm | |" % (r["node_min_v"], r["node_max_v"], r["node_ohm"]))
    A("| most current from one pin | %.2f mA | |" % r["pin_ma"]); A("")
    A("Luminance codes 0..15 as a fraction of white: " + ", ".join("%.3f" % x for x in r["luma"]) + "."); A("")
    A("What an ideal NTSC set would make of each of the 256 bytes, fed from these values, is `palette.h` "
      "(`video_rgb`: red, green and blue for every byte), with a table of the nearest byte to a colour "
      "(`video_nearest`). Both are a model, not a measurement; the emulator, `sdk/bmp.c` and `sdk/sstv_enc.c` "
      "take their colours from it. A colour's chroma is %.2f of white at every luminance, so colours are "
      "pale, and dark and bright ones are cut off at black and white." % (r["chroma_over_burst"] * BURST_AMPLITUDE)); A("")

    k = d["audio_in"]; r = check_audio_in(d)
    A("## Audio input"); A("")
    A(k["desc"]); A("")
    A("| part | value |"); A("|---|---|")
    A("| series capacitor | %g uF |" % k["series_c_uf"])
    A("| filter, first stage | %d ohm, %g nF (%.1f kHz) |" % (k["filter_r1_ohm"], k["filter_c1_nf"], r["f1"] / 1e3))
    A("| filter, second stage | %d ohm, %g nF (%.1f kHz) |" % (k["filter_r2_ohm"], k["filter_c2_nf"], r["f2"] / 1e3))
    A("| bias divider | %d ohm to +5 V, %d ohm to ground |" % (k["bias_up_ohm"], k["bias_down_ohm"]))
    A("| ramp | %d ohm to +5 V, %g nF to ground. %s |" % (k["ramp_r_ohm"], k["ramp_c_nf"], k["ramp_tolerance_desc"]))
    A("| ramp, to CPLD2's pin | %d ohm. %s |" % (k["ramp_series_ohm"], k["ramp_series_desc"]))
    A("| comparator | %s (or %s, the same pins), push-pull output |" % (k["comparator"], k["comparator_alt"])); A("")
    A("Computed from those:"); A("")
    A("| quantity | value |"); A("|---|---|")
    A("| the comparator's input with no signal | %.2f V |" % r["bias"])
    A("| loss in the divider's load on the filter | %.2f of the input |" % r["gain"])
    A("| line level (1 V rms) at the comparator | %.2f V peak: %.2f to %.2f V (the comparator takes %.1f to %.1f V) |" % (r["full"], r["lo_v"], r["hi_v"], r["cmp_lo"], r["cmp_hi"]))
    for vcc in (k["vcc_v"] * (1 - k["supply_tolerance"]), k["vcc_v"] * (1 + k["supply_tolerance"])):
        q = audio_in(d, vcc)
        A("| the same with the supply at %.2f V | %.2f to %.2f V (the comparator takes %.1f to %.2f V); counts %.0f to %.0f, to %.0f with the parts slow |" % (vcc, q["lo_v"], q["hi_v"], q["cmp_lo"], q["cmp_hi"], q["count_lo"], q["count_hi"], q["count_hi_slow"]))
    A("| the ramp | from %.2f V with a time constant of %.1f us; %.2f V at the last count, %.2f V with the parts %d %% slow |" % (r["low"], r["tau"] * 1e6, r["end_v"], r["end_v_slow"], round(k["ramp_tolerance"] * 100)))
    A("| counts for line level | %.0f to %.0f of %d (to %.0f with the parts %d %% slow) |" % (r["count_lo"], r["count_hi"], r["window"] - 1, r["count_hi_slow"], round(k["ramp_tolerance"] * 100)))
    A("| one count | %.1f mV at the bottom of the signal, %.1f mV at the top |" % (r["mv_lo"], r["mv_hi"]))
    A("| the filter's loss | %.1f dB at %.1f kHz (half the sample rate), %.1f dB at %.1f kHz |" % (r["loss_nyq"], r["line_hz"] / 2e3, r["loss_fs"], r["line_hz"] / 1e3))
    A("| the capacitor going back down | within a millivolt in %.1f us of the %.0f us it has; %.0f mA at most into the pin |" % (r["fall"] * 1e6, r["rest"] * 1e6, r["fall_ma"]))
    A(""); A(k["comparator_range_desc"]); A("")
    A(k["layout_desc"]); A("")
    A("`audio_in.h` has these figures and `audio_in_sample[]`, the sample for each count."); A("")

    for blk_name, blk in d["registers"].items():
        A("## %s registers (base %s, %d-bit%s)" % (blk_name.upper(), hx(blk["base"]), blk["width"], ", byte access at odd addresses" if blk["width"] == 8 else "")); A("")
        if "desc" in blk:
            A(blk["desc"]); A("")
        for r in blk["regs"]:
            A("### %s @ %s (%s)%s" % (r["name"], hx(n(blk["base"]) + r["offset"]), r["access"].upper(), (" reset %s" % hx(r["reset"], 4)) if "reset" in r else ""))
            A(""); A(r["desc"]); A("")
            if r.get("fields"):
                A("| Bit | Name | Description |"); A("|---|---|---|")
                for f, w, mask in field_items(r):
                    bits = "%d" % f["bit"] if w == 1 else "%d..%d" % (f["bit"] + w - 1, f["bit"])
                    A("| %s | %s | %s%s%s |" % (bits, f["name"], f["desc"], " (read only)" if f.get("ro") else "", " (write only)" if f.get("wo") else ""))
                A("")
    A("## Interrupts"); A(""); A(d["interrupt_mode"]); A("")
    A("| Level | Name | Vector | Source | Description |"); A("|---|---|---|---|---|")
    for i in d["interrupts"]:
        A("| %d | %s | %d (%s) | %s | %s |" % (i["level"], i["name"], 24 + i["level"], hx((24 + i["level"]) * 4, 3), i["source"], i["desc"]))
    A("")
    A("## Peripherals"); A("")
    def peripheral_value(vv):
        if not isinstance(vv, list):
            return str(vv)
        return ", ".join("`%s` (%s)" % (x["path"], x["desc"]) if isinstance(x, dict) else str(x) for x in vv)
    for k in ("serial", "sd", "filesystem", "audio", "joystick", "power", "reset"):
        A("**%s**: %s" % (k, "; ".join("%s: %s" % (kk, peripheral_value(vv)) for kk, vv in d[k].items()))); A("")
    k = d["link"]
    A("## The link to the RP2354B: keyboard and mouse"); A("")
    A(k["desc"]); A("")
    A("**The wires.** %s (the RP2354B clocks at %d Hz, so a byte takes %.2f ms)" % (k["wire"][0].upper() + k["wire"][1:], k["clock_hz"], 11000.0 / k["clock_hz"])); A("")
    A("**Messages.** " + k["framing"]); A("")
    A("| To the BIOS | Bytes | Layout | Meaning |"); A("|---|---|---|---|")
    for m in k["to_bios"]:
        A("| %s | %d | `%s` | %s |" % (m["name"], m["bytes"], m["layout"], m["desc"]))
    A("")
    A("| From the BIOS (a write to LINKDATA) | Byte | Meaning |"); A("|---|---|---|")
    for m in k["from_bios"]:
        A("| %s | `%s` | %s |" % (m["name"], m["byte"], m["desc"]))
    A("")
    A("`generated/link.h` has these as constants for the BIOS, the emulator and the RP2354B's firmware:"); A("")
    A("| Name | Value |"); A("|---|---|")
    for kk, vv in k["constants"].items():
        A("| %s | %s |" % (kk, vv))
    A("")
    A("## The RP2354B's pins"); A("")
    A(d["rp"]["desc"]); A("")
    A("| GPIO | Signal | Direction | What it is |"); A("|---|---|---|---|")
    for e in d["rp"]["pins"]:
        cnt = len(e["signals"])
        A("| %s | %s | %s | %s |" % ("%d" % e["gpio"] if cnt == 1 else "%d to %d" % (e["gpio"], e["gpio"] + cnt - 1),
                                    ", ".join(e["signals"]), e["dir"], e["desc"]))
    A("")
    A(d["rp"]["other"]); A("")
    A("`generated/rp_pins.h` has the numbers as constants for the RP2354B's firmware; `kicad/board.py` draws the schematic from the same table."); A("")
    A("## System calls"); A(""); A(d["syscall"]["desc"]); A("")
    A("| # | Name | Prototype | Description |"); A("|---|---|---|---|")
    for s in d["syscalls"]:
        args = ", ".join("%s %s" % (t, nme) for t, nme in s["args"]) or "void"
        A("| %d | %s | `%s sys_%s(%s)` | %s |" % (s["num"], s["name"], s["ret"], s["name"], args, s["desc"]))
    A("")
    A("### ABI constants"); A("")
    A("| Name | Value |"); A("|---|---|")
    for k, vv in d["abi"]["constants"].items():
        A("| %s | %d |" % (k, vv))
    A("")
    A("### ABI structures"); A("")
    for name, fields in d["abi"]["structs"].items():
        A("`struct %s { %s }`" % (name, " ".join("%s %s;" % (t, f) for t, f in fields))); A("")
    A("## Glue logic"); A("")
    for c in ("cpld1", "cpld2"):
        g = d["glue"][c]
        A("**%s** (%s): %s" % (c.upper(), g["part"], g["role"])); A("")
        for kind, sigs in g["signals"].items():
            A("* %s: %s" % (kind, ", ".join(sigs)))
        A("")
    A(d["glue"]["bus_buffers"]); A("")
    if "dtack" in d["glue"]:
        A(d["glue"]["dtack"]); A("")
    return "\n".join(o)

# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", default="spec/board.json")
    ap.add_argument("--out", default="generated")
    ap.add_argument("--check", action="store_true", help="exit 1 if any output would change")
    a = ap.parse_args()
    with open(a.spec) as f:
        d = json.load(f, object_pairs_hook=collections.OrderedDict)
    validate(d)
    outputs = {
        "hw.h": gen_hw_h(d),
        "hw.inc": gen_hw_inc(d),
        "memory.ld": gen_memory_ld(d),
        "user.ld": gen_user_ld(d),
        "board_params.vh": gen_vh(d),
        "syscalls.h": gen_syscalls_h(d),
        "syscall_stubs.S": gen_syscall_stubs(d),
        "syscall_dispatch.inc": gen_syscall_dispatch(d),
        "bios_syscalls.h": gen_bios_protos(d),
        "emu_map.h": gen_emu_map(d),
        "palette.h": gen_palette_h(d),
        "audio_in.h": gen_audio_in_h(d),
        "audio_in.inc": gen_audio_in_inc(d),
        "link.h": gen_link_h(d),
        "rp_pins.h": gen_rp_pins_h(d),
        "HARDWARE.md": gen_doc(d),
    }
    os.makedirs(a.out, exist_ok=True)
    changed = []
    for name, text in outputs.items():
        path = os.path.join(a.out, name)
        if a.check:
            cur = open(path).read() if os.path.exists(path) else None
            if cur != text:
                changed.append(name)
        elif write(path, text):
            changed.append(name)
    if a.check:
        if changed:
            print("generated files out of date:", ", ".join(changed)); sys.exit(1)
        print("generated files up to date")
    else:
        print("wrote %d files (%d changed)" % (len(outputs), len(changed)))

# C++ keywords that are ordinary identifiers in C
CXX_KEYWORDS = set("""alignas alignof and and_eq asm bitand bitor bool catch char8_t char16_t char32_t class
    compl concept consteval constexpr constinit const_cast co_await co_return co_yield decltype delete
    dynamic_cast explicit export false friend mutable namespace new noexcept not not_eq nullptr operator or
    or_eq private protected public reflexpr reinterpret_cast requires static_assert static_cast template
    this thread_local throw true try typeid typename using virtual wchar_t xor xor_eq""".split())

def validate(d):
    # regions must not overlap, sizes powers of two, bases aligned
    regs = sorted(((n(r["base"]), n(r["size"]), r["name"]) for r in d["memory_map"]))
    for (b0, s0, n0), (b1, s1, n1) in zip(regs, regs[1:]):
        assert b0 + s0 <= b1, "regions %s and %s overlap" % (n0, n1)
    for b, s, nm in regs:
        assert s & (s - 1) == 0, "region %s size not power of two" % nm
        assert b % s == 0, "region %s base not aligned to its size" % nm
    ram = next(r for r in d["memory_map"] if r["name"] == "RAM")
    lay = sorted((n(r["base"]), n(r["size"]), r["name"]) for r in d["ram_layout"])
    assert lay[0][0] == n(ram["base"]) and lay[-1][0] + lay[-1][1] == n(ram["base"]) + n(ram["size"]), "ram_layout must tile RAM"
    for (b0, s0, n0), (b1, s1, n1) in zip(lay, lay[1:]):
        assert b0 + s0 == b1, "ram_layout gap/overlap between %s and %s" % (n0, n1)
    v = d["video"]
    fb = v["bytes_per_line"] * v["height"]
    for p in v["pages"]:
        assert any(n(r["base"]) == n(p) and n(r["size"]) == fb for r in d["ram_layout"]), "framebuffer page %s not in ram_layout" % p
    nums = [s["num"] for s in d["syscalls"]]
    assert len(nums) == len(set(nums)), "duplicate syscall numbers"
    for s in d["syscalls"]:
        ints = sum(1 for t, _ in s["args"] if not is_pointer(t)); ptrs = len(s["args"]) - ints
        assert ints <= 3 and ptrs <= 2, "syscall %s exceeds register budget" % s["name"]
    # syscalls.h is included from C++ too: no C++ keyword as a syscall, argument, struct or field name
    names = [("syscall %s" % s["name"], s["name"]) for s in d["syscalls"]]
    names += [("syscall %s argument" % s["name"], a) for s in d["syscalls"] for _, a in s["args"]]
    names += [("struct", st) for st in d["abi"]["structs"]]
    names += [("struct %s field" % st, f) for st, fields in d["abi"]["structs"].items() for _, f in fields]
    for where, name in names:
        assert name.split("[")[0] not in CXX_KEYWORDS, "%s `%s` is a C++ keyword (syscalls.h must compile as C++)" % (where, name)
    for blk in d["registers"].values():
        offs = [(r["offset"], r["access"]) for r in blk["regs"]]
        assert len(offs) == len(set(offs)), "duplicate register offset/access"
        for off, acc in offs:
            assert off % 2 == (0 if blk["width"] == 16 else 1), "register offset parity vs block width"
            if acc == "rw":
                assert not any(o == off and a != "rw" for o, a in offs), "rw register shares an offset"
        for r in blk["regs"]:
            used = 0
            for f, w, mask in field_items(r):
                assert used & mask == 0, "overlapping fields in %s" % r["name"]
                used |= mask

if __name__ == "__main__":
    main()
