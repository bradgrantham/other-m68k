/* CPLD2 registers, interrupt controller, soft switches.
 *
 * Registers are 16 bits at IO_BASE + 2n (n = A1..A3, mirrored through the
 * region).  CPLD2 has no UDS/LDS, so byte accesses are undefined on the real
 * board; here a byte read returns its half of the word and a byte write
 * updates only that half of the shadow (the least surprising choice for
 * software).  INTEN, GPIO and AUDIO are write-only on the board (they read as 0);
 * the emulator keeps the written values as the pin state.  SDIO (spec rev 7) holds
 * six open-drain drive bits for the SD card lines and reads back the line levels,
 * the AND of the host's drive and the card's (sdcard.c).  Offset 12 (the old USERIO)
 * has no register.
 *
 * AUDIO sets the width of the pulse on the audio pin (board revision 2).  CPLD1
 * marks AUDIO_PWM_PERIODS periods in every line; in the first AUDIO_PWM_COUNT_SLOTS
 * slots of each (256 fast clocks, "the count") the register counts once round, and
 * the pin is high for the last (value + 1) fast clocks of the count.  A write that
 * arrives during a count waits for its end (CPLD1 holds DTACK): here the CPU is
 * charged the clocks it waits and the value is taken at the end of the count, so it
 * sets the next pulse.  The pulses are worked out lazily, in time order, up to each
 * write and each frame end, and given to the audio renderer as edges stamped in
 * fast clocks.
 */
#include <stdio.h>
#include <string.h>

#include "hw.h"
#include "emu_map.h"
#include "m68k.h"
#include "emu.h"
#include "io.h"
#include "video.h"
#include "duart.h"
#include "sdcard.h"
#include "audio.h"
#include "audioin.h"
#include "ps2.h"

static uint16_t flags;          /* INTSTAT bits that are flags */
static uint16_t inten;
static uint16_t sdio;
static uint16_t gpio;
static uint16_t ps2data;
static int ps2_rx_port;                 /* the port the byte in ps2data came from */
static int nmi_held;
static int cur_ipl = -1;
static int pending_page;

#define FLAG_MASK (INTSTAT_VBLANK | INTSTAT_HSYNC | INTSTAT_PS2RDY | INTSTAT_PS2ERR)
#define W1C_MASK  (INTSTAT_VBLANK | INTSTAT_HSYNC | INTSTAT_PS2ERR)
#define INTEN_MASK (INTEN_VBLANK | INTEN_HSYNC | INTEN_PS2 | INTEN_DUART)
#define SDIO_OUT_MASK (SDIO_DAT3 | SDIO_CLK | SDIO_CMD | SDIO_DAT0 | SDIO_DAT1 | SDIO_DAT2)
#define GPIO_MASK (GPIO_PS2CLK | GPIO_PS2DAT | GPIO_LED0 | GPIO_LED1 | GPIO_MONO | GPIO_HIRES | GPIO_PS2SEL | GPIO_PS2INH)

/* The two PS/2 ports as the host's GPIO bits drive them (1 = released).  PS2CLK and PS2DAT act
 * on the port PS2SEL selects; PS2INH holds the other port's clock low.  The keyboard is on
 * port A and the mouse on port B (ps2.c). */
#define HOST_A_CLK(g) (((g) & GPIO_PS2SEL) ? !((g) & GPIO_PS2INH) : ((g) & GPIO_PS2CLK) != 0)
#define HOST_A_DAT(g) (((g) & GPIO_PS2SEL) || ((g) & GPIO_PS2DAT))
#define HOST_B_CLK(g) (((g) & GPIO_PS2SEL) ? ((g) & GPIO_PS2CLK) != 0 : !((g) & GPIO_PS2INH))
#define HOST_B_DAT(g) (!((g) & GPIO_PS2SEL) || ((g) & GPIO_PS2DAT))

/* audio pulse.  A line begins, for the emulator, at the leading edge of HSYNC, and a line is
 * a whole number of periods, so every count begins PWM_PHASE CPU clocks after a multiple of
 * PWM_PERIOD from the first line start. */
#define FAST_PER_CPU   ((unsigned)(OSC_HZ / CPU_CLOCK_HZ))
#define PWM_PERIOD     ((uint64_t)AUDIO_PWM_PERIOD_SLOTS * SLOT_CPU_CLOCKS)
#define PWM_COUNT      ((uint64_t)AUDIO_PWM_COUNT_SLOTS * SLOT_CPU_CLOCKS)
#define HSYNC_SLOT     ((VIDEO_NTSC_H_ACTIVE + VIDEO_NTSC_H_FRONT) / SLOT_CPU_CLOCKS)
#define PWM_PHASE      ((uint64_t)((AUDIO_PWM_FIRST_SLOT + 4 * AUDIO_PWM_PERIOD_SLOTS - HSYNC_SLOT % AUDIO_PWM_PERIOD_SLOTS) \
                                   % AUDIO_PWM_PERIOD_SLOTS) * SLOT_CPU_CLOCKS)
static uint8_t  pwm_reg;
static uint64_t pwm_next;       /* start of the first count whose pulse has not been given out */
static int      pwm_valid;      /* a line start has been seen */
static uint64_t pwm_waited;     /* CPU clocks writes to AUDIO spent waiting for a count to end */
static uint64_t pwm_writes, pwm_held;
/* Recording (AUDCTL.REC): no pulses; once a line, in the count that begins with HSYNC, the
 * register counts from the clock after the ramp's release until the comparator trips.
 * pwm_reg is the register before the conversion in hand; a read adds what has been counted. */
static int      rec;
static uint64_t conv_release;   /* fast clock at which the ramp of the conversion in hand was released */
static int      conv_count;     /* what that conversion will have counted */
static uint64_t conversions;

static void io_trace(const char *what, uint32_t offset, uint16_t val)
{
    fprintf(stderr, "m68k-emu: io: %10llu PC=%06X %s %-7s %04X\n", (unsigned long long)emu_cycles(),
            m68k_get_reg(NULL, M68K_REG_PPC) & 0xFFFFFF, what,
            emu_io_reg_names[(offset & 0xE) >> 1], val);
}

void io_reset(void)
{
    flags = 0;
    inten = IO_INTEN_RESET;
    sdio = IO_SDIO_RESET;
    gpio = IO_GPIO_RESET;
    ps2data = 0;
    pending_page = 0;
    cur_ipl = -1;
    pwm_reg = 0;
    pwm_valid = 0;
    rec = 0; conv_count = 0;
    sd_bus(sdio);
    io_update_ipl();
}

/* ---- interrupt controller ---------------------------------------------- */

int io_current_ipl(void)
{
    int level = 0;
    if ((flags & INTSTAT_VBLANK) && (inten & INTEN_VBLANK) && level < IRQ_VBLANK_LEVEL)
        level = IRQ_VBLANK_LEVEL;
    if ((flags & INTSTAT_PS2RDY) && (inten & INTEN_PS2) && level < IRQ_PS2_LEVEL)
        level = IRQ_PS2_LEVEL;
    if (duart_irq() && (inten & INTEN_DUART) && level < IRQ_DUART_LEVEL)
        level = IRQ_DUART_LEVEL;
    if ((flags & INTSTAT_HSYNC) && (inten & INTEN_HSYNC) && level < IRQ_HSYNC_LEVEL)
        level = IRQ_HSYNC_LEVEL;
    if (nmi_held)
        level = IRQ_NMI_LEVEL;
    return level;
}

void io_update_ipl(void)
{
    int level = io_current_ipl();
    if (level != cur_ipl) {
        cur_ipl = level;
        m68k_set_irq((unsigned)level);
        /* Musashi only samples IPL at m68k_execute() entry and on SR writes;
         * end the slice so the change is seen after this instruction. */
        m68k_end_timeslice();
    }
}

void io_set_flag(uint16_t mask)
{
    flags |= mask & FLAG_MASK;
    io_update_ipl();
}

int io_flag_set(uint16_t mask)
{
    return (flags & mask) != 0;
}

void io_set_nmi(int held)
{
    nmi_held = held;
    io_update_ipl();
}

/* data9: the byte in bits 7..0 and the frame's parity bit in bit 8 (PS2DATA.PARITY).
 * frame_error: the stop bit was not 1.  CPLD2 does not check parity; the host does. */
void io_ps2_deliver(int port, uint16_t data9, int frame_error)
{
    ps2data = data9 & 0x1FF;
    ps2_rx_port = port;
    flags |= INTSTAT_PS2RDY;
    if (frame_error)
        flags |= INTSTAT_PS2ERR;
    io_update_ipl();
}

int io_ps2_ready(void)
{
    return (flags & INTSTAT_PS2RDY) != 0;
}

/* The receiver follows whichever port's clock falls first, and stays on port A while the
 * host holds port A's clock low (as it does, with GPIO.PS2INH, when it sends to port B). */
int io_ps2_receiver_hears(int port)
{
    return port == 0 || HOST_A_CLK(gpio);
}

uint16_t io_gpio(void)
{
    return gpio;
}

int io_pending_page(void)
{
    return pending_page;
}


/* ---- registers ---------------------------------------------------------- */

static uint16_t intstat_value(void)
{
    uint16_t v = flags;
    if (duart_irq())
        v |= INTSTAT_DUARTIRQ;
    if (nmi_held)
        v |= INTSTAT_NMIBTN;
    /* PS/2 lines are open-drain with pull-ups: high unless something drives them low.
     * The clocks: GPIO, CPLD2 while a received byte waits to be read (both ports), or the
     * device while it clocks a byte in from the host.  The data: GPIO or the device.
     * INTSTAT shows the lines of the port GPIO.PS2SEL selects. */
    int a_clk = HOST_A_CLK(gpio) && !(flags & INTSTAT_PS2RDY) && ps2_dev_clk(0, emu_cycles());
    int a_dat = HOST_A_DAT(gpio) && ps2_dev_dat(0, emu_cycles());
    int b_clk = HOST_B_CLK(gpio) && !(flags & INTSTAT_PS2RDY) && ps2_dev_clk(1, emu_cycles());
    int b_dat = HOST_B_DAT(gpio) && ps2_dev_dat(1, emu_cycles());
    if ((gpio & GPIO_PS2SEL) ? b_clk : a_clk)
        v |= INTSTAT_PS2CLK;
    if ((gpio & GPIO_PS2SEL) ? b_dat : a_dat)
        v |= INTSTAT_PS2DAT;
    /* PS2PORT: the port the waiting byte came from.  At rest the receiver is turned to
     * port B unless A's clock is low or the host holds B quiet. */
    if ((flags & INTSTAT_PS2RDY) ? ps2_rx_port
                                 : a_clk && !((gpio & GPIO_PS2INH) && !(gpio & GPIO_PS2SEL)))
        v |= INTSTAT_PS2PORT;
    v |= video_live_pins();
    return v;
}

uint16_t io_peek16(uint32_t offset)
{
    switch (offset & 0xE) {
    case IO_INTSTAT_OFFSET: return intstat_value();
    case IO_INTEN_OFFSET:   return 0;                   /* write-only */
    case IO_SDIO_OFFSET:    return (uint16_t)(sdio & sd_lines());  /* line levels */
    case IO_GPIO_OFFSET:    return 0;                   /* write-only */
    case IO_AUDIO_OFFSET:   return io_audio_reg();      /* the register as it stands */
    case IO_PS2DATA_OFFSET: return ps2data;
    case IO_ID_OFFSET:      return IO_ID_RESET;
    default:                return 0;                   /* unassigned: no register */
    }
}

uint16_t io_read16(uint32_t offset, int lanes)
{
    (void)lanes;    /* a byte read still performs the full register read */
    uint16_t v = io_peek16(offset);
    if (opts.io_trace)
        io_trace("rd", offset, v);
    switch (offset & 0xE) {
    case IO_PS2DATA_OFFSET:
        if (flags & INTSTAT_PS2RDY) {
            flags &= (uint16_t)~INTSTAT_PS2RDY;
            io_update_ipl();
        }
        break;
    default:
        break;
    }
    return v;
}

static uint16_t lane_merge(uint16_t old, uint16_t val, int lanes)
{
    uint16_t mask = (uint16_t)(((lanes & 2) ? 0xFF00 : 0) | ((lanes & 1) ? 0x00FF : 0));
    return (uint16_t)((old & ~mask) | (val & mask));
}

static void gpio_write(uint16_t val)
{
    val &= GPIO_MASK;
    /* port B first: a write that turns the drive bits from port B back to port A lets port
     * A's clock go in the same instant, and nothing of port B's may be read as port A's */
    if (HOST_B_CLK(val) != HOST_B_CLK(gpio) || HOST_B_DAT(val) != HOST_B_DAT(gpio))
        ps2_host_lines(1, emu_cycles(), HOST_B_CLK(val), HOST_B_DAT(val));
    if (HOST_A_CLK(val) != HOST_A_CLK(gpio) || HOST_A_DAT(val) != HOST_A_DAT(gpio))
        ps2_host_lines(0, emu_cycles(), HOST_A_CLK(val), HOST_A_DAT(val));
    gpio = val;
}

/* ---- audio pulse ------------------------------------------------------------ */

/* Give out the pulses of every count that begins before `until`. */
void io_audio_advance(uint64_t until)
{
    if (!pwm_valid)
        return;
    while (pwm_next < until) {
        uint64_t end = (pwm_next + PWM_COUNT) * FAST_PER_CPU;       /* in fast clocks */
        if (!rec) {                                                 /* the pin stays low while recording */
            audio_edge(end - ((uint64_t)pwm_reg + 1), 1);
            audio_edge(end, 0);
        }
        pwm_next += PWM_PERIOD;
    }
}

void io_audio_line_start(uint64_t cycle)
{
    if (rec) {                                      /* the conversion of this line */
        io_audio_advance(cycle);
        pwm_reg = (uint8_t)(pwm_reg + conv_count);  /* the last one is long over */
        conv_release = cycle * FAST_PER_CPU + 1;    /* CPLD2 lets go one clock after it sees HSYNC begin */
        conv_count = audioin_convert(conv_release);
        conversions++;
    }
    if (pwm_valid)
        return;
    pwm_next = cycle + PWM_PHASE;
    pwm_valid = 1;
}

static void audio_write(uint8_t val)
{
    uint64_t now = emu_cycles();
    pwm_writes++;
    if (pwm_valid) {
        io_audio_advance(now + 1);                  /* a count that begins at this clock has begun */
        uint64_t count_end = pwm_next - PWM_PERIOD + PWM_COUNT;     /* of the latest count begun */
        if (now < count_end) {
            emu_stall((int)(count_end - now));      /* DTACK held until the count is over */
            pwm_waited += count_end - now;
            pwm_held++;
        }
    }
    pwm_reg = val;
    conv_count = 0;                                 /* a write is held until the count is over, then sets the register */
}

/* The register as a read finds it.  Playing, that is the value written (a read during a
 * count would find it part-way round; not modelled).  Recording, it is the register before
 * this line's conversion plus the clocks counted so far. */
uint8_t io_audio_reg(void)
{
    if (!rec || !conv_count)
        return pwm_reg;
    uint64_t now = emu_cycles() * FAST_PER_CPU;
    uint64_t done = now > conv_release ? now - conv_release : 0;
    return (uint8_t)(pwm_reg + (done < (uint64_t)conv_count ? (int)done : conv_count));
}

uint64_t io_audio_conversions(void)
{
    return conversions;
}

static void audctl_write(uint16_t val)
{
    int on = (val & AUDCTL_REC) != 0;
    if (on == rec)
        return;
    io_audio_advance(emu_cycles() + 1);             /* pulses up to now are as they were */
    if (on)
        audioin_start(emu_cycles() * FAST_PER_CPU); /* the sound file plays from here */
    else
        pwm_reg = io_audio_reg();                   /* the register keeps what it had counted */
    conv_count = 0;
    rec = on;
}

void io_audio_stats(uint64_t *writes, uint64_t *held, uint64_t *waited)
{
    *writes = pwm_writes; *held = pwm_held; *waited = pwm_waited;
}

void io_write16(uint32_t offset, uint16_t val, int lanes)
{
    if (opts.io_trace)
        io_trace(lanes == 3 ? "wr" : (lanes == 2 ? "wrU" : "wrL"), offset, val);
    switch (offset & 0xE) {
    case IO_INTSTAT_OFFSET:
        val = lane_merge(0, val, lanes);
        if (val & W1C_MASK) {
            flags &= (uint16_t)~(val & W1C_MASK);
            io_update_ipl();
        }
        break;
    case IO_INTEN_OFFSET:
        inten = lane_merge(inten, val, lanes) & INTEN_MASK;
        io_update_ipl();
        break;
    case IO_SDIO_OFFSET:
        sdio = lane_merge(sdio, val, lanes) & SDIO_OUT_MASK;
        sd_bus(sdio);
        break;
    case IO_GPIO_OFFSET:
        gpio_write(lane_merge(gpio, val, lanes));
        break;
    case IO_PS2DATA_OFFSET:
        break;                      /* read only */
    case IO_AUDIO_OFFSET:
        audio_write((uint8_t)lane_merge(pwm_reg, val, lanes));
        break;
    case IO_AUDCTL_OFFSET:
        audctl_write(lane_merge(rec ? AUDCTL_REC : 0, val, lanes));
        break;
    case IO_ID_OFFSET:
        break;                      /* read only */
    default:
        break;                      /* unassigned: ignored */
    }
}

void io_switch_write(uint32_t offset)
{
    if (opts.io_trace)
        fprintf(stderr, "m68k-emu: io: %10llu PC=%06X switch %s\n", (unsigned long long)emu_cycles(),
                m68k_get_reg(NULL, M68K_REG_PPC) & 0xFFFFFF, emu_switches_reg_names[(offset & 6) >> 1]);
    switch (offset & 6) {
    case SW_PAGE0_OFFSET: pending_page = 0; break;
    case SW_PAGE1_OFFSET: pending_page = 1; break;
    }
}
