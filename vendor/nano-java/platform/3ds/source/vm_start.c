/*
 * vm_start.c - creates, runs and shuts down the J2ME runtime.
 *
 * Kept apart from the files that include <3ds.h>: libctru defines a
 * `Thread` type that clashes with the VM's own.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "classlib_bin.h"
#include "ctr_platform.h"
#include "../../../src/midp/midp.h"
#include "../../../src/util/zip.h"
#include "../../../src/vm/vm.h"

void ctr_stop_vm(void)
{
    vm.exit_requested = true;
}

int ctr_run_vm(const char *jar, const char *midlet, const CtrSettings *s,
               size_t heap, void *stack_base, bool *failed)
{
    *failed = false;

    char msg[96];
    snprintf(msg, sizeof msg, "Java heap: %u KB\n", (unsigned)(heap >> 10));
    pal_console_write(msg, (int)strlen(msg));

    heap_set_stack_base(stack_base);

    VMOptions opt = { heap, 16384, 512, false, false, false };
    if (!vm_init(&opt)) {
        *failed = true;
        return 1;
    }
    midp_init();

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
        ctr_session_start(s, jar);
        pal_console_write("[j2me-3ds] start ", 17);
        pal_console_write(jar, (int)strlen(jar));
        pal_console_write("\n", 1);

        const char *args[] = { "-midlet", midlet ? midlet : "" };
        if (!vm_boot(args, 2))
            err = "The VM failed to start.";
    }

    if (err) {
        pal_console_write("[j2me-3ds] ", 11);
        pal_console_write(err, (int)strlen(err));
        pal_console_write("\n", 1);
        ctr_session_end();
        vm_shutdown();
        midp_shutdown();
        *failed = true;
        return 1;
    }

    vm_poll_hook = midp_poll;
    int code = vm_run();
    *failed = vm.uncaught || code != 0;

    vm_shutdown();
    midp_shutdown();
    ctr_session_end();
    return *failed ? 1 : 0;
}
