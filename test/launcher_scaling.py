"""Exercise the actual 3DS scaler with a simulated column-major framebuffer."""
import pathlib, subprocess, tempfile

src = pathlib.Path(__file__).resolve().parents[1] / 'vendor/nano-java/platform/3ds/source'
code = (src / 'pal_3ds.c').read_text()
def section(start, end):
    a = code.index(start)
    return code[a:code.index(end, a)]

program = '''
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ctr_platform.h"
#define TOP_W 400
#define TOP_H 240
static void clear_top(void) {}
''' + section('static uint16_t rgb_lut', 'static void wait_for_swap') + \
    section('void ctr_session_apply', 'void ctr_session_start') + \
    section('static inline uint16_t box4', 'void pal_present') + '''
static void render(uint16_t *fb, const uint16_t *px, int w, int h) {
''' + section('    /* Clear only letterbox', '    if (fps_on)') + '''
}
static int64_t clock_ms;
static int64_t pal_time_ms(void) {return clock_ms;}
static void keypad_draw(void) {}
static void frame(int64_t ms) {
    clock_ms = ms;
''' + section('    if (fps_on) {', '    if (wifi_status !=') + '''
}
static uint16_t pixels[640*640], fb[400*240];
static void check(int w, int h, int r, int sharp) {
    CtrSettings s = {0};
    s.rotate=r; s.sharp=sharp;
    canvas_w=w; canvas_h=h;
    ctr_session_apply(&s);
    for (int i=0;i<w*h;i++) pixels[i]=(i*917+73)&32767;
    memset(fb,0xff,sizeof fb);
    render(fb,pixels,w,h);
    for (int x=0;x<mirror_w;x++) for (int y=0;y<mirror_h;y++) {
        int u=ox+x*out_w/mirror_w, v=oy+y*out_h/mirror_h;
        assert(mirror_col[x]-mirror_row[y]==u*240+239-v);
    }
    for(int x=0;x<400;x++) for(int y=0;y<240;y++) {
        int u=x-ox, v=y-oy;
        uint16_t actual=fb[x*240+239-y];
        if(u<0 || v<0 || u>=out_w || v>=out_h) {assert(actual==0);continue;}
        unsigned sum[3]={0};
        for(int i=0;i<4;i++) {
            int a=(4*u+(shrink ? 1+2*(i&1) : 2))*(r?h:w)/(4*out_w);
            int b=(4*v+(shrink ? 1+2*(i>>1) : 2))*(r?w:h)/(4*out_h);
            unsigned p=pixels[r?(h-1-a)*w+b:b*w+a];
            for(int j=0;j<3;j++)sum[j]+=(p>>(5*j))&31;
        }
        unsigned p=0;
        for(int j=0;j<3;j++)p|=((sum[j]+2)/4)<<(5*j);
        assert(actual==rgb_lut[p]);
    }
}
int main(void) {
    build_lut();
    for(int r=0;r<=1;r++) for(int sharp=0;sharp<=1;sharp++){
        check(176,208,r,sharp);check(240,320,r,sharp);
        check(128,128,r,sharp);check(360,640,r,sharp);
        check(320,241,r,sharp);check(96,96,r,sharp);
    }
    CtrSettings s = {0};
    s.show_fps=true;
    ctr_session_apply(&s);
    for(int i=0;i<=3;i++) frame(50000+i*450);
    assert(fps_value==2);
    ctr_session_apply(&s);
    frame(60000);
    assert(fps_value==0);
    for(int i=1;i<=50;i++) frame(60000+i*20);
    assert(fps_value==50);
    free_tables();
    puts("PASS: 24 scaling/rotation combinations, pointer mirror and FPS timing");
}
'''
with tempfile.TemporaryDirectory() as work:
    (pathlib.Path(work)/'video.c').write_text(program)
    subprocess.run(['cc','-I',src.as_posix(),'video.c','-o','video'],cwd=work,check=True)
    subprocess.run([str(pathlib.Path(work)/'video')],cwd=work,check=True)
