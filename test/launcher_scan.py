"""Host regression test for the 3DS scanner, without libctru or an SD card."""
import pathlib, subprocess, tempfile, zipfile

root = pathlib.Path(__file__).resolve().parents[1] / 'vendor/nano-java'
src = root / 'platform/3ds/source'
code = (src / 'main.c').read_text()
scanner = code[code.index('#include <ctype.h>'):code.index('#define LIST_ROWS')]
scanner = scanner.replace('#include "ui.h"', '''typedef uint32_t u32;
#undef CTR_APP_DIR
#define CTR_APP_DIR "apps"''')
with tempfile.TemporaryDirectory() as work:
    directory = pathlib.Path(work) / 'apps'
    directory.mkdir()
    for i in range(1200):
        with zipfile.ZipFile(directory / ('app%04d.jar' % i), 'w') as archive:
            archive.writestr('META-INF/MANIFEST.MF', 'MIDlet-Name: Game %04d\r\n' % (1199-i))
    (directory/'other.jad').write_text('MIDlet-Jar-URL: APP1100.JAR\nMIDlet-Name: AAA\n')
    (directory/'app0000.jad').write_text('MIDlet-Vendor: Example\n')
    test = pathlib.Path(work)/'scan.c'
    test.write_text(scanner + r'''
#include <assert.h>
int main(void) {
    scan_apps();
    assert(!incomplete && app_count == 1200);
    assert(!strcmp(apps[0]->name, "AAA") && strstr(apps[0]->path,"1100.jar"));
    assert(!strcmp(apps[1199]->vendor,"Example"));
    for(int i=1;i<app_count;i++) assert(strcasecmp(apps[i-1]->name,apps[i]->name)<0);
    remove("apps/app1100.jar");
    scan_apps();
    assert(!incomplete && app_count == 1199 && !strcmp(apps[0]->name,"Game 0000"));
    puts("PASS: 1200 JARs, JAD matching, title order and rescan");
    return 0;
}
''')
    util = root / 'src/util'
    subprocess.run(['cc','-I',src.as_posix(),'-I',util.as_posix(),'scan.c',
                    (util/'zip.c').as_posix(),(util/'inflate.c').as_posix(),
                    '-o','scan'],cwd=work,check=True)
    subprocess.run([str(pathlib.Path(work)/'scan')],cwd=work,check=True)
