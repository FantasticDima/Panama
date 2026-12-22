/*
 * vm_start.c - creates, runs and shuts down the J2ME runtime.
 *
 * Kept apart from the files that include <3ds.h>: libctru defines a
 * `Thread` type that clashes with the VM's own.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "classlib_bin.h"
#include "ctr_platform.h"
#include "snapshot.h"
#include "../../../src/midp/midp.h"
#include "../../../src/midp/lan.h"
#include "../../../src/util/zip.h"
#include "../../../src/vm/vm.h"

static int capture(Thread *t, Slot *args, Slot *ret)
{
    Array *data = vm_new_prim_array(t, 'B', SNAPSHOT_SIZE);
    if (data && ctr_snapshot(ARRAY_DATA(data, uint8_t)))
        ret->ref = (Object *)data;
    return NATIVE_OK;
}

static int read_axis(Thread *t, Slot *args, Slot *ret)
{
    ret->i = ctr_axis(args[0].i);
    return NATIVE_OK;
}

static const NativeEntry platform_natives[] = {
    {"javax/microedition/media/CameraPlayer", "capture", "()[B", capture},
    {"nanojava/Analog", "read", "(I)I", read_axis},
    {NULL, NULL, NULL, NULL}
};

void ctr_stop_vm(void)
{
    vm.exit_requested = true;
}

/* The pause menu runs between slices, with every frame saved. Don't ask a
 * stalled Java thread to allocate or format its own stack trace. */
bool ctr_save_threads(const char *jar, const char *timing)
{
    static const char *const states[] = {
        "runnable", "sleeping", "waiting", "blocked", "event wait", "terminated"
    };
    FILE *out = fopen("sdmc:/3ds/j2me/threads.txt", "wb");
    if (!out) return false;
    fprintf(out, "Panama 1.8\n%s\n%s\nHeap: %lu of %lu bytes free\n",
            jar ? jar : "", timing, (unsigned long)heap_free_bytes(),
            (unsigned long)heap_total_bytes());
    for (Thread *t = vm.threads; t; t = t->next) {
        fprintf(out, "\nThread %p: %s", (void *)t, states[t->state]);
        if (t->state == TS_BLOCKED && t->blocked_on)
            fprintf(out, " on owner %p", (void *)t->blocked_on->owner);
        if (t->wake_time)
            fprintf(out, " (wake in %lld ms)", (long long)(t->wake_time - pal_time_ms()));
        fputc('\n', out);
        for (int i = t->depth - 1; i >= 0; i--) {
            Frame *f = &t->frames[i];
            Method *m = f->m;
            fprintf(out, "  %s.%s%s @%ld\n", m->cls->name, m->name, m->desc,
                    m->code && f->pc ? (long)(f->pc - m->code) : -1L);
        }
    }
    bool ok = !ferror(out);
    return fclose(out) == 0 && ok;
}

int ctr_run_vm(const char *jar, const char *jad, const char *midlet, const CtrSettings *s,
               size_t heap, void *stack_base, bool *failed)
{
    *failed = false;

    char msg[96];

    heap_set_stack_base(stack_base);

    VMOptions opt = { heap, 16384, 512, false, false, false };
    if (!vm_init(&opt)) {
        *failed = true;
        return 1;
    }
    snprintf(msg, sizeof msg, "Java heap: %u KB\n", (unsigned)(heap_total_bytes() >> 10));
    pal_console_write(msg, (int)strlen(msg));
    midp_init();
    native_register(platform_natives);
    lan_start(s->room);

    const char *err = NULL;
    Zip *sys = zip_open_mem(classlib_bin, classlib_bin_size);
    if (!sys)
        err = "The built-in class library is damaged.";
    if (!err) {
        res_set_system(sys);
        Zip *app = zip_open_file(jar);
        if (!app)
            err = "Cannot open the .jar file.";
        else
            res_add_app_zip(app);
    }

    if (!err) {
        char *data = ctr_read_jad(jad);
        if (data) {
            res_set_jad((const uint8_t *)data, strlen(data));
            free(data);
        }
        ctr_session_start(s, jar);
        pal_console_write("[j2me-3ds] start ", 17);
        pal_console_write(jar, (int)strlen(jar));
        pal_console_write("\n", 1);

        const char *args[] = { "-midlet", midlet ? midlet : "" };
        if (!vm_boot(args, 2))
            err = "The VM failed to start.";
    }

    int code = 1;
    if (err) {
        pal_console_write("[j2me-3ds] ", 11);
        pal_console_write(err, (int)strlen(err));
        pal_console_write("\n", 1);
    } else {
        vm_poll_hook = midp_poll;
        code = vm_run();
    }

    *failed = vm.uncaught || code != 0;
    vm_poll_hook = NULL;
    /* Stop platform callbacks and the mixer before releasing clips and the
     * Java heap. Failed boots and normal exits use the same teardown. */
    ctr_session_end();
    lan_stop();
    midp_shutdown();
    vm_shutdown();
    return *failed ? 1 : 0;
}
