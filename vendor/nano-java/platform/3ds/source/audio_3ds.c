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

enum { CH_OFF, CH_WAVE, CH_NOISE, CH_PCM };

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

static int next_sample(Channel *c)
{
    int s = 0;
    switch (c->kind) {
    case CH_WAVE:
        /* The synth normally supplies a fixed power-of-two waveform. */
        s = c->wave[c->len == SYNTH_WAVE_LEN ?
            (uint32_t)(c->pos >> 32) % SYNTH_WAVE_LEN : (uint32_t)(c->pos >> 32) % c->len] * 256;
        break;
    case CH_PCM:
        if ((c->pos >> 32) >= c->len) {
            c->kind = CH_OFF;
            return 0;
        }
        s = c->pcm[c->pos >> 32];
        break;
    case CH_NOISE: {
        uint64_t before = c->pos >> 32;
        uint64_t after = (c->pos + c->step) >> 32;
        for (uint64_t i = before; i < after; i++) {
            int bit = c->lfsr & 1;
            c->lfsr >>= 1;
            if (bit)
                c->lfsr ^= 0x6000;
            c->noise_out = bit ? -0x7FFF : 0x7FFF;
        }
        s = c->noise_out;
        break;
    }
    default:
        return 0;
    }
    c->pos += c->step;
    return s;
}

static void mix_frames(int16_t *out, uint32_t frames)
{
    /* Channel state can only change between buffers, apart from a PCM
     * sample ending. Don't scan all 16 voices for each stereo sample. */
    Channel *active[SYNTH_CHANNELS];
    int count = 0;
    for (int i = 0; i < SYNTH_CHANNELS; i++)
        if (channels[i].kind != CH_OFF)
            active[count++] = &channels[i];
    if (!count) {
        memset(out, 0, frames * 2 * sizeof *out);
        return;
    }
    for (uint32_t f = 0; f < frames; f++) {
        int32_t l = 0, r = 0;
        for (int i = 0; i < count; i++) {
            Channel *c = active[i];
            int32_t s = next_sample(c) * c->vol / 127;
            l += s * (127 - c->pan) / 127;
            r += s * c->pan / 127;
        }
        l /= 4;
        r /= 4;
        out[f * 2 + 0] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[f * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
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
    mix_frames(dst, FRAMES);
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
