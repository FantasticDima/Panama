/*
 * audio_3ds.c - pal_audio_* on the Nintendo 3DS.
 *
 * The portable synthesizer (src/audio/synth.c) drives 16 "hardware"
 * channels, exactly the model the DS backend gives to the ARM7. Here the
 * channels are emulated in software and the mix is streamed to NDSP on
 * channel 0, so no ARM7 code or IPC protocol is needed.
 *
 * Everything runs on the main thread: pal_audio_* is called by the VM and
 * ctr_audio_pump() fills NDSP wave buffers from the game loop, which keeps
 * the synthesizer state free of locking.
 */
#include <3ds.h>

#include <string.h>

#include "ctr_platform.h"
#include "../../../src/pal/pal.h"

#define MIX_RATE 32768
#define FRAMES   512                 /* per wave buffer: 15.6 ms */
#define NBUFS    4                   /* 62.5 ms of queued audio */

#if SYNTH_WAVE_LEN != 32 || MIX_RATE != 32768 || FRAMES % 4
#error Update the waveform phase and unrolling in mix_frames
#endif

enum { CH_OFF, CH_WAVE, CH_NOISE, CH_PCM };

typedef uint64_t Stereo;

typedef struct {
    int            kind;
    int8_t         wave[SYNTH_WAVE_LEN];
    const int16_t *pcm;
    uint32_t       len;      /* samples */
    uint64_t       pos;      /* 32.32 fixed point */
    uint64_t       step;
    int            vol, pan;
    uint16_t       lfsr;
    int            noise_out;
    bool           cycle_valid;
    Stereo         cycle[SYNTH_WAVE_LEN];
} Channel;

static Channel     channels[SYNTH_CHANNELS];
static bool        ready;
static int16_t    *mixbuf;               /* NBUFS * FRAMES * 2 samples */
static ndspWaveBuf wb[NBUFS];
static int         started;              /* buffers queued at least once */
static uint32_t    tick_acc;             /* fractional ms accumulator */

/* ------------------------------------------------------------------------ */
/* SynthHw                                                                  */

static uint64_t step_for(uint32_t rate)
{
    return ((uint64_t)rate << 32) / MIX_RATE;
}

static void hw_wave(int ch, const int8_t *data, int len, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    if (len > SYNTH_WAVE_LEN)
        len = SYNTH_WAVE_LEN;
    if (len < 1)
        len = 1;
    memcpy(c->wave, data, (size_t)len);
    c->cycle_valid = false;
    c->kind = CH_WAVE;
    c->len = (uint32_t)len;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_noise(int ch, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    c->kind = CH_NOISE;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
    c->lfsr = 0x7FFF;
    c->noise_out = 0;
}

static void hw_pcm16(int ch, const int16_t *data, uint32_t samples, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    c->kind = CH_PCM;
    c->pcm = data;
    c->len = samples;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_volume(int ch, int vol, int pan)
{
    if (channels[ch].vol != vol || channels[ch].pan != pan)
        channels[ch].cycle_valid = false;
    channels[ch].vol = vol;
    channels[ch].pan = pan;
}

static void hw_rate(int ch, uint32_t rate)
{
    channels[ch].step = step_for(rate);
}

static void hw_stop(int ch)
{
    channels[ch].kind = CH_OFF;
}

static bool hw_active(int ch)
{
    return channels[ch].kind != CH_OFF;
}

static const SynthHw ctr_hw = {
    hw_wave, hw_noise, hw_pcm16, hw_volume, hw_rate, hw_stop, hw_active
};

/* ------------------------------------------------------------------------ */
/* Mixing                                                                   */

/* Add both channels with one ARM adds/adc pair. The signed low sum never
 * exceeds 16 voices x 32768. Undo its sign extension once at output. */
static Stereo stereo_sample(const Channel *c, int sample)
{
    int32_t s = sample * c->vol / 127;
    int32_t left = s * (127 - c->pan) / 127, right = s * c->pan / 127;
    return ((uint64_t)right << 32) + left;
}

static void mix_wave(
    Stereo *restrict mix, const Stereo *restrict cycle, uint32_t phase, uint32_t step)
{
#if defined(__arm__) && !defined(__thumb__)
    /* Each aligned doubleword is a packed stereo pair. The top five
     * phase bits select an eight-byte entry in the waveform table. */
    Stereo sum, sample;
    uint32_t offset;
    const Stereo *end = mix + FRAMES;
    __asm__ volatile(
        "1:\n\t"
        ".rept 4\n\t"
        "and %[off], %[mask], %[phase], lsr #24\n\t"
        "ldrd %Q[sum], %R[sum], [%[dst]]\n\t"
        "ldrd %Q[src], %R[src], [%[table], %[off]]\n\t"
        "add %[phase], %[phase], %[step]\n\t"
        "adds %Q[sum], %Q[sum], %Q[src]\n\t"
        "adc %R[sum], %R[sum], %R[src]\n\t"
        "strd %Q[sum], %R[sum], [%[dst]], #8\n\t"
        ".endr\n\t"
        "cmp %[dst], %[end]\n\t"
        "bne 1b"
        : [dst] "+&r"(mix), [phase] "+&r"(phase), [off] "=&r"(offset),
          [sum] "=&r"(sum), [src] "=&r"(sample)
        : [table] "r"(cycle), [step] "r"(step), [end] "r"(end), [mask] "r"(248)
        : "cc", "memory");
#else
    for (int f = 0; f < FRAMES; f += 4) {
        mix[f]     += cycle[phase >> 27]; phase += step;
        mix[f + 1] += cycle[phase >> 27]; phase += step;
        mix[f + 2] += cycle[phase >> 27]; phase += step;
        mix[f + 3] += cycle[phase >> 27]; phase += step;
    }
#endif
}

static void mix_frames(int16_t *out)
{
    /* Single-threaded mixer. Keep the wide sums off the 3DS stack and
     * clamp only after adding every voice, just like the scalar mixer. */
    static Stereo mix[FRAMES];
    bool active = false;
    for (int i = 0; i < SYNTH_CHANNELS; i++) {
        Channel *c = &channels[i];
        if (c->kind == CH_OFF) continue;
        if (c->kind == CH_WAVE && c->len == SYNTH_WAVE_LEN) {
            /* Pitch changes only alter the phase increment. Reuse scaled
             * samples until the waveform, gain or pan changes. */
            if (!c->cycle_valid && c->vol) {
                for (int j = 0; j < SYNTH_WAVE_LEN; j++)
                    c->cycle[j] = stereo_sample(c, c->wave[j] * 256);
                c->cycle_valid = true;
            }
            /* 32 samples and 27 fractional bits fit a word. step_for()
             * always leaves at least 17 low bits zero, so this is exact. */
            uint32_t phase = c->pos >> 5, step = c->step >> 5;
            c->pos += c->step * FRAMES;
            if (!c->vol) continue;
            if (active) {
                mix_wave(mix, c->cycle, phase, step);
            } else {
                /* The first voice can overwrite the previous block. */
                for (int f = 0; f < FRAMES; f += 4) {
                    mix[f]     = c->cycle[phase >> 27]; phase += step;
                    mix[f + 1] = c->cycle[phase >> 27]; phase += step;
                    mix[f + 2] = c->cycle[phase >> 27]; phase += step;
                    mix[f + 3] = c->cycle[phase >> 27]; phase += step;
                }
                active = true;
            }
            continue;
        }
        if (!active) {
            memset(mix, 0, sizeof mix);
            active = true;
        }
        if (c->kind == CH_NOISE) {
            /* A drum alternates between two opposite amplitudes. Both
             * gain divisions round toward zero, so the signs are exact. */
            Stereo level = stereo_sample(c, 0x7fff);
            uint64_t pos = c->pos;
            unsigned reg = c->lfsr;
            int sign = c->noise_out / 0x7fff;
            Stereo sample = !sign ? 0 : sign < 0 ? -level : level;
            if (c->step <= UINT32_MAX && pos <= UINT64_MAX - c->step * FRAMES) {
                /* At most one noise tick per output frame. Carry from
                 * the fractional phase indicates exactly when to tick. */
                uint32_t phase = pos, step = c->step;
                for (int f = 0; f < FRAMES; f++) {
                    phase += step;
                    if (phase < step) {
                        unsigned bit = reg & 1;
                        reg = (reg >> 1) ^ (bit ? 0x6000 : 0);
                        sign = bit ? -1 : 1;
                        sample = bit ? -level : level;
                    }
                    mix[f] += sample;
                }
                pos += c->step * FRAMES;
            } else if (c->step < (UINT64_C(14) << 32) &&
                       pos <= UINT64_MAX - c->step * FRAMES) {
                /* Faster drum pitches advance several ticks per sample.
                 * Feedback enters bits 13 and 14, so up to 14 outgoing
                 * bits are already known. Bit 14 holds the last sign. */
                uint32_t phase = pos, step = c->step, whole = c->step >> 32;
                for (int f = 0; f < FRAMES; f++) {
                    phase += step;
                    unsigned ticks = whole + (phase < step);
                    unsigned bits = reg & ((1u << ticks) - 1);
                    reg = (reg >> ticks) ^ ((bits ^ (bits << 1)) << (14 - ticks));
                    mix[f] += (reg & 0x4000) ? -level : level;
                }
                sign = (reg & 0x4000) ? -1 : 1;
                pos += c->step * FRAMES;
            } else {
                for (int f = 0; f < FRAMES; f++) {
                    uint32_t first = pos >> 32;
                    pos += c->step;
                    uint32_t end = pos >> 32;
                    for (uint32_t j = first; j < end; j++) {
                        unsigned bit = reg & 1;
                        reg = (reg >> 1) ^ (bit ? 0x6000 : 0);
                        sign = bit ? -1 : 1;
                    }
                    if (sign) mix[f] += sign < 0 ? -level : level;
                }
            }
            c->noise_out = sign * 0x7fff;
            c->lfsr = reg;
            c->pos = pos;
        } else if (c->kind == CH_PCM) {
            uint64_t pos = c->pos;
            for (int f = 0; f < FRAMES; f++) {
                uint32_t index = pos >> 32;
                if (index >= c->len) {
                    c->kind = CH_OFF;
                    break;
                }
                mix[f] += stereo_sample(c, c->pcm[index]);
                pos += c->step;
            }
            c->pos = pos;
        } else {
            /* Waveform shorter than the standard 32-sample cycle. */
            for (int f = 0; f < FRAMES; f++) {
                uint32_t index = (c->pos >> 32) % c->len;
                mix[f] += stereo_sample(c, c->wave[index] * 256);
                c->pos += c->step;
            }
        }
    }
    if (!active) {
        memset(out, 0, FRAMES * 2 * sizeof *out);
        return;
    }
    for (int f = 0; f < FRAMES; f++) {
        int32_t low = (int32_t)mix[f];
        int32_t high = (int32_t)(mix[f] >> 32) + (low < 0);
#if defined(__arm__) && !defined(__thumb__)
        /* Sums fit in 20 signed bits, so the top two bits are 3 for
         * negative values and 0 otherwise. Bias before ASR to truncate
         * toward zero, then saturate both channels to signed PCM16. */
        low += (uint32_t)low >> 30;
        high += (uint32_t)high >> 30;
        __asm__("ssat %0, #16, %0, asr #2\n\t"
                "ssat %1, #16, %1, asr #2\n\t"
                "pkhbt %0, %0, %1, lsl #16"
                : "+&r"(low), "+r"(high) : : "cc");
        memcpy(out + f * 2, &low, sizeof low);
#else
        int32_t l = low / 4, r = high / 4;
        out[f * 2 + 0] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[f * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
#endif
    }
}

/* Advances the sequencer by exactly the time the mixed buffer lasts. */
static void advance_synth(uint32_t frames)
{
    tick_acc += frames * 1000u;
    uint32_t ms = tick_acc / MIX_RATE;
    tick_acc %= MIX_RATE;
    while (ms >= 4) {
        synth_tick(4);
        ms -= 4;
    }
    if (ms)
        synth_tick(ms);
}

static void fill_buffer(int index)
{
    int16_t *dst = mixbuf + (size_t)index * FRAMES * 2;
    advance_synth(FRAMES);
    mix_frames(dst);
    DSP_FlushDataCache(dst, FRAMES * 4u);
    ndspChnWaveBufAdd(0, &wb[index]);
    started = 1;
}

/* ------------------------------------------------------------------------ */
/* Public interface                                                         */

void ctr_audio_init(void)
{
    if (ndspInit() != 0)
        return;

    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, MIX_RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);

    float mix[12];
    memset(mix, 0, sizeof mix);
    mix[0] = 1.0f;
    mix[1] = 1.0f;
    ndspChnSetMix(0, mix);

    mixbuf = (int16_t *)linearAlloc(NBUFS * FRAMES * 4);
    if (!mixbuf) {
        ndspExit();
        return;
    }

    memset(channels, 0, sizeof channels);
    memset(wb, 0, sizeof wb);
    for (int i = 0; i < NBUFS; i++) {
        wb[i].data_vaddr = mixbuf + (size_t)i * FRAMES * 2;
        wb[i].nsamples = FRAMES;
    }

    synth_init(&ctr_hw);
    ready = true;
}

void ctr_audio_pump(void)
{
    if (!ready)
        return;

    if (!started) {
        /* Don't put 62 ms of silence ahead of the first sound. */
        int slot = 0;
        while (slot < SYNTH_SLOTS && !synth_playing(slot))
            slot++;
        if (slot == SYNTH_SLOTS)
            return;
        /* First pump (or after ctr_audio_silence): queue the whole buffer
         * ring in order. */
        for (int i = 0; i < NBUFS; i++)
            fill_buffer(i);
        started = 1;
        return;
    }

    /* Refill only what the DSP has finished, which keeps FIFO order. */
    for (int i = 0; i < NBUFS; i++)
        if (wb[i].status == NDSP_WBUF_DONE)
            fill_buffer(i);
}

void ctr_audio_silence(void)
{
    if (!ready)
        return;

    for (int i = 0; i < SYNTH_SLOTS; i++)
        synth_stop(i);
    memset(channels, 0, sizeof channels);

    ndspChnWaveBufClear(0);
    started = 0;
    tick_acc = 0;
    for (int i = 0; i < NBUFS; i++)
        wb[i].status = NDSP_WBUF_FREE;
}

void ctr_audio_exit(void)
{
    if (!ready) return;
    ctr_audio_silence();
    ready = false;
    ndspExit();
    linearFree(mixbuf);
    mixbuf = NULL;
}

void ctr_audio_set_volume(int volume)
{
    if (!ready)
        return;
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    ndspSetMasterVol(volume / 100.0f);
}

/* ------------------------------------------------------------------------ */
/* pal.h                                                                    */

bool pal_audio_available(void)
{
    return ready;
}

void pal_audio_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume)
{
    if (!ready)
        return;
    synth_song(slot, ev, n, start_ms, volume);
}

void pal_audio_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
                   uint32_t start, int volume)
{
    if (!ready)
        return;
    synth_pcm(slot, pcm, samples, rate, start, volume);
}

void pal_audio_stop(int slot)
{
    if (!ready)
        return;
    synth_stop(slot);
}

void pal_audio_volume(int slot, int volume)
{
    if (!ready)
        return;
    synth_volume(slot, volume);
}
