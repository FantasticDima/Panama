"""Run the linked 3DS VM under Unicorn's ARM11 MPCore CPU.

Requires devkitARM and unicorn 2.1. SDK I/O, audio hardware, time and the
SD file are simulated. Counts are ARM instructions, not hardware timings.
Only run trusted local test MIDlets.

Mixer regression: python test/arm_session.py vendor/nano-java/build/midlets/mix.jar --frames 1 --tone
"""
import argparse
from bisect import bisect_right
from collections import Counter
import os
from pathlib import Path
import struct
import subprocess
import zlib

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_BLOCK, UC_HOOK_CODE
from unicorn.arm_const import (UC_CPU_ARM_11MPCORE, UC_ARM_REG_C1_C0_2,
    UC_ARM_REG_FPEXC, UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_SP,
    UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)

root = Path(__file__).resolve().parents[1] / 'vendor/nano-java'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('jar', type=Path, nargs='?', default=root/'build/midlets/Prism.jar')
parser.add_argument('--elf', type=Path, default=root/'platform/3ds/Panama.elf')
parser.add_argument('--frames', type=int, default=5)
parser.add_argument('--runs', type=int, default=1)
parser.add_argument('--soft-key', action='store_true')
parser.add_argument('--profile', action='store_true')
parser.add_argument('--controls', action='store_true', help='exercise the button editor and phone key events')
parser.add_argument('--tone', action='store_true', help='require non-silent mixer output before exit')
opt = parser.parse_args()
if opt.frames < 1 or opt.runs < 1:
    parser.error('frames and runs must be positive')
# Full 400x240 RGB565 frames from the pre-optimization v1.7 build.
# Limit comparisons to our own fixtures, with a deterministic animation clock.
expected = {
    root/'build/midlets/Prism.jar': (0x4768288d, 0xc198968a, 0xd5d26618, 0xbe39100a, 0xbb1c2578),
    root/'build/midlets/scroll.jar': (0xe1d5f435, 0xb27c7e8d, 0x9f373ff6, 0xa34836b6,
                                      0xc495945f, 0x7601b0a8),
    root/'build/midlets/exit.jar': (0x91875ccc,),
    root/'build/midlets/logic.jar': (0xc445fdb6, 0x52eeb366, 0x382d32dd, 0x47d456fb),
}.get(opt.jar.resolve(), ())
nm = Path(os.environ.get('DEVKITARM', 'C:/devkitPro/devkitARM'))/'bin/arm-none-eabi-nm'
if os.name == 'nt' and not nm.parent.exists():
    nm = Path('C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe')
symbols = {name: int(addr, 16) for line in subprocess.check_output([nm, opt.elf], text=True).splitlines()
           if len(line.split()) == 3 for addr, kind, name in [line.split()]}
cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
cpu.ctl_set_cpu_model(UC_CPU_ARM_11MPCORE)
cpu.reg_write(UC_ARM_REG_C1_C0_2, 0xf00000)
cpu.reg_write(UC_ARM_REG_FPEXC, 1 << 30)
cpu.mem_map(0x100000, 63 << 20)
elf = opt.elf.read_bytes()
phoff = struct.unpack_from('<I', elf, 28)[0]
stride, count = struct.unpack_from('<HH', elf, 42)
for i in range(count):
    kind, offset, addr, _, size = struct.unpack_from('<5I', elf, phoff + i*stride)
    if kind == 1:
        cpu.mem_write(addr, elf[offset:offset+size])

TOP, BOTTOM, SETTINGS, FAILED, NAME, JAR = 0x300000, 0x340000, 0x380000, 0x380100, 0x380200, 0x400000
STACK, STOP = 0x3ff0000, 0x3fff000
jar = opt.jar.read_bytes()
assert len(jar) < 12 << 20
cpu.mem_write(JAR, jar)
cpu.mem_write(NAME, b'test.jar\0')
brk = 0x1000000
instructions = clock = frames = menu = 0
audio = 0x390000
queued = {}
audio_end = 0
stress_mix = opt.tone and opt.jar.resolve() == root/'build/midlets/mix.jar'
# Twelve consecutive stereo buffers from MixerTest before the packed mixer.
# Cover three trips through the ring, independent of how fast paint runs.
tone_crc = (0xd4b81951, 0x2bb6c06d, 0x612994ed, 0x5c692c4f,
            0xcdad80f6, 0xdfcdf052, 0xa0ee59fe, 0xce676ac5,
            0x39a330ec, 0x7a6a4e0d, 0x8adc2143, 0xa60b9281)
cost = Counter()
functions = sorted((addr, name) for name, addr in symbols.items() if 0x100000 <= addr < 0x150000)
addresses = [addr for addr, name in functions]
read, write = cpu.reg_read, cpu.reg_write
r0, r1 = UC_ARM_REG_R0, UC_ARM_REG_R1


def block(uc, pc, size, data):
    global instructions
    instructions += size // 4
    if opt.profile and frames >= 2:
        cost[pc] += size // 4


def sdk(uc, pc, size, name):
    global brk, clock, frames, menu, previous, heard, audio_end, mixed
    # libctru's ARM ndspWaveBuf has data/nsamples at 0/4 and status at 17.
    # Advance the hardware FIFO independently of game frame presentations.
    if opt.tone and queued:
        now = clock + instructions / 134000
        while queued:
            buf = next(iter(queued))
            if queued[buf] > now:
                break
            cpu.mem_write(buf + 17, b'\x03')  # NDSP_WBUF_DONE
            del queued[buf]
    if name == 'ctr_audio_pump':
        # This is an observation point, not an SDK stub. Execute the real
        # refill loop with current DSP status even inside long native calls.
        return
    value = 0
    if name == '_sbrk_r':
        value = brk
        brk += (read(r1) ^ 0x80000000) - 0x80000000
        assert 0x1000000 <= brk < STACK - 0x100000
    elif name == '__getreent':
        value = symbols['_impure_data']
    elif name == 'zip_open_file':
        write(r0, JAR)
        write(r1, len(jar))
        write(UC_ARM_REG_PC, symbols['zip_open_mem'])
        return
    elif name == 'aptMainLoop':
        value = 1
    elif name == 'linearAlloc':
        assert read(r0) == 8192
        value = audio
    elif name == 'ndspChnWaveBufAdd':
        buf = read(r1)
        ptr, samples = struct.unpack('<II', cpu.mem_read(buf, 8))
        assert buf not in queued and audio <= ptr < ptr + samples * 4 <= audio + 8192
        pcm = cpu.mem_read(ptr, samples * 4)
        audible = any(pcm)
        heard |= audible
        now = clock + instructions / 134000
        if stress_mix and not frames:
            if mixed:
                assert now <= audio_end, f'audio starvation: {now - audio_end:.2f} ms'
            if (mixed or audible) and mixed < len(tone_crc):
                assert zlib.crc32(pcm) == tone_crc[mixed], f'tone mismatch in buffer {mixed}'
            mixed += int(audible)
        audio_end = max(audio_end, now) + samples * 1000 / 32768
        queued[buf] = audio_end
        cpu.mem_write(buf + 17, b'\x01')  # NDSP_WBUF_QUEUED
    elif name == 'ndspChnWaveBufClear':
        queued.clear()
        audio_end = 0
    elif name == 'gfxGetFramebuffer':
        value = BOTTOM if read(r0) else TOP
    elif name == 'gfxScreenSwapBuffers' and not read(r0) and not opt.controls:
        frames += 1
        crc = zlib.crc32(cpu.mem_read(TOP, 400*240*2))
        print(f'frame {frames}: {instructions-previous:,} ARM instructions, CRC {crc:08x}', flush=True)
        if frames <= len(expected):
            assert crc == expected[frames-1], f'frame {frames} differs from reference'
        previous = instructions
    elif name in ('svcGetSystemTick', 'osGetTime'):
        # Idealized half of 268 MHz at one instruction per cycle. No attempt
        # to model memory stalls, VFP latency, DSP scheduling or vblank.
        ms = clock + instructions // 134000
        # Keep animation poses identical when comparing different binaries.
        value = ms * 268111 if name == 'svcGetSystemTick' else 24 * (frames * 7 + 5)
        write(r1, value >> 32)
    elif name == 'svcSleepThread':
        clock += max(1, read(r0) // 1000000)
    elif opt.controls and name == 'hidKeysHeld':
        value = held
    elif opt.controls and name == 'hidKeysDown':
        value = next(menu_keys)
    elif opt.controls and name == 'hidCircleRead':
        cpu.mem_write(read(r0), struct.pack('<hh', *circle))
    elif opt.controls and name == 'hidTouchRead':
        cpu.mem_write(read(r0), struct.pack('<HH', 160, 100))  # keypad 5
    elif name == 'hidKeysHeld' and frames >= opt.frames:
        value = 2 if opt.soft_key else 4
    elif name == 'hidKeysDown':
        menu += 1
        value = 2
    elif name == 'pal_console_write':
        print(bytes(cpu.mem_read(read(r0), read(r1))).decode(errors='replace'), end='')
        return
    elif name == 'pal_fatal':
        raise RuntimeError(bytes(cpu.mem_read(read(r0), 120)))
    write(r0, value & 0xffffffff)
    write(UC_ARM_REG_PC, read(UC_ARM_REG_LR))


def call(name, *args):
    for reg, value in zip([r0, r1, UC_ARM_REG_R2, UC_ARM_REG_R3], args):
        write(reg, value)
    write(UC_ARM_REG_LR, STOP)
    write(UC_ARM_REG_SP, STACK)
    cpu.mem_write(STACK, struct.pack('<3I', 10 << 20, STACK, FAILED))
    try:
        cpu.emu_start(symbols[name], STOP, timeout=100_000_000)
        assert read(UC_ARM_REG_PC) == STOP, 'timeout'
    except Exception:
        print('PC/LR:', hex(read(UC_ARM_REG_PC)), hex(read(UC_ARM_REG_LR)))
        raise


cpu.hook_add(UC_HOOK_BLOCK, block)
for name in """__getreent _sbrk_r __malloc_lock __malloc_unlock __syscall_lock_acquire
    __syscall_lock_release __syscall_lock_acquire_recursive __syscall_lock_release_recursive
    zip_open_file aptMainLoop gfxGetFramebuffer gfxFlushBuffers gfxScreenSwapBuffers
    gfxSet3D GSPGPU_FlushDataCache gspIsPresentPending gspWaitForEvent svcGetSystemTick
    osGetTime svcSleepThread hidScanInput hidKeysHeld hidKeysDown hidCircleRead
    hidTouchRead pal_console_write pal_fatal""".split():
    addr = symbols[name]
    cpu.hook_add(UC_HOOK_CODE, sdk, name, addr, addr)

if 'rgb_lut' in symbols:
    def rgb(p):
        g = (p >> 5) & 31
        return ((p & 31) << 11) | (g << 6) | ((g >> 4) << 5) | (p >> 10)
    cpu.mem_write(symbols['rgb_lut'], struct.pack('<32768H', *map(rgb, range(32768))))
call('ui_init')
if opt.tone:
    if 'ctr_audio_pump' in symbols:
        addr = symbols['ctr_audio_pump']
        cpu.hook_add(UC_HOOK_CODE, sdk, 'ctr_audio_pump', addr, addr)
    for name in """ndspInit ndspSetOutputMode ndspChnSetInterp ndspChnSetRate ndspChnSetFormat
        ndspChnSetMix linearAlloc ndspSetMasterVol DSP_FlushDataCache ndspChnWaveBufAdd
        ndspChnWaveBufClear ndspExit linearFree""".split():
        addr = symbols[name]
        cpu.hook_add(UC_HOOK_CODE, sdk, name, addr, addr)
    call('ctr_audio_init')
call('ctr_settings_defaults', SETTINGS)
if opt.controls:
    # Run the actual linked editor, settings parser and input queue. Mock
    # only file I/O and HID, including buttons held while leaving the menu.
    held, circle, menu_keys = 0, (0, 0), iter(())
    A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L, X, Y = (1 << i for i in range(12))
    TOUCH = 1 << 20
    lines, saved = [], []

    def cstring(addr):
        return bytes(cpu.mem_read(addr, 96)).split(b'\0')[0]

    def ini_io(uc, pc, size, name):
        value = 0
        if name == 'fopen':
            assert cstring(read(r0)) == b'test.jar.ini'
            value = 0x370000
            if cstring(read(r1)) == b'w':
                saved.clear()
        elif name == 'fgets' and lines:
            value = read(r0)
            cpu.mem_write(value, lines.pop(0) + b'\0')
        elif name == 'fprintf' and cstring(read(r1)).startswith(b'map_'):
            saved.append(cstring(read(r1)) % (cstring(read(UC_ARM_REG_R2)), cstring(read(UC_ARM_REG_R3))))
        write(r0, value)
        write(UC_ARM_REG_PC, read(UC_ARM_REG_LR))

    for name in ('fopen', 'fclose', 'fgets', 'fprintf', 'fwrite'):
        cpu.hook_add(UC_HOOK_CODE, ini_io, name, symbols[name], symbols[name])

    def check(keys, *expected, pad=(0, 0), menu=()):
        global held, circle, menu_keys, clock
        held, circle, menu_keys = keys, pad, iter(menu)
        clock += 5
        events = []
        while True:
            call('pal_poll_event', FAILED)
            if not read(r0):
                break
            events.append(struct.unpack('<ii', cpu.mem_read(FAILED, 8)))
        assert events == list(expected), (keys, pad, events, expected)
        assert not list(menu_keys)

    call('ctr_session_start', SETTINGS, NAME)
    check(RIGHT, (1, -1))  # default rotation
    check(RIGHT, pad=(100, 0))
    check(0, pad=(100, 0))
    check(0, (2, -1))
    check(X, (1, 53))
    check(X | TOUCH)
    check(TOUCH)
    check(0, (2, 53))
    check(A, (1, -5))
    check(SELECT | A, (2, -5), (7, 0), menu=(START, X, B, A))
    check(A)  # held through resume: no phantom press or release
    check(0)
    check(A | RIGHT, (1, -1), (1, -5))
    check(0, (2, -1), (2, -5))
    assert b'map_a=up\n' in saved and b'map_right=fire\n' in saved
    lines[:] = saved + [b'map_b=off\n', b'map_pad_left=9\n', b'map_r=bad\n', b'rotate=off\n']
    call('ctr_settings_load', NAME, SETTINGS)
    call('ctr_session_apply', SETTINGS)
    check(A | B | R, (1, -1), (1, 35))
    check(0, (2, -1), (2, 35))
    check(0, (1, 57), pad=(-100, 0))
    check(0, (2, 57))
    check(SELECT, (7, 0), menu=(START, Y, LEFT, B, A))
    assert saved == [b'map_a=off\n']
    check(A)
    check(0)
    check(SELECT, (7, 0), menu=(START, A, B, A))
    assert not saved
    check(TOUCH, (1, 53))
    check(0, (2, 53))
    check(A, (1, -5))
    check(0, (2, -5))
    check((1 << 14) | (1 << 15))  # unsupported shoulder bits
    print('PASS: ARM remapping, persistence, sideways, rotation, shared keys and menu transitions')
    raise SystemExit(0)

for _ in range(opt.runs):
    frames = menu = mixed = 0
    heard = False
    previous = instructions
    cpu.mem_write(symbols['ctr_quit_session'], b'\0')
    call('ctr_run_vm', NAME, 0, 0, SETTINGS)
    assert read(r0) == 0 and not cpu.mem_read(FAILED, 1)[0]
    assert frames == opt.frames and menu == (0 if opt.soft_key else 1)
    if opt.tone:
        assert heard and not queued, 'tone not mixed or queued buffers not released'
    if stress_mix:
        assert mixed >= len(tone_crc), f'only {mixed} audible blocks before first frame'
        print(f'PASS: {mixed} audible blocks without starvation before first frame')
    print('PASS: ARM session exited, native heap retained', brk - 0x1000000)
if opt.tone:
    call('ctr_audio_exit')
if opt.profile:
    totals = Counter()
    for pc, n in cost.items():
        totals[functions[bisect_right(addresses, pc)-1][1]] += n
    print(totals.most_common(12))
