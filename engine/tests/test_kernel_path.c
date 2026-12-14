/* SPDX-License-Identifier: MIT */
/* Real kernel_path.c (POSIX backend) with two stubs; paths into a temp save/game dir. */
#include "kernel.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *xbox_LookupSymbolicLink(const char *link) { (void)link; return NULL; }
void xbox_log(int level, const char *subsystem, const char *fmt, ...) { (void)level; (void)subsystem; (void)fmt; }

char *mkdtemp(char *tmpl);   /* hidden by the strict feature macros of kernel.h */

static int fails;

static void expect(const char *guest, const char *host)
{
    char out[MAX_PATH];

    xbox_translate_path(guest, out, sizeof out);
    if (strcmp(out, host)) {
        printf("FAIL %s\n  got  %s\n  want %s\n", guest, out, host);
        fails++;
    }
}

int main(void)
{
    char root[] = "/tmp/nfsu-kpath-XXXXXX", game[256], save[256], want[512];

    if (!mkdtemp(root))
        return 2;
    snprintf(game, sizeof game, "%s/game", root);
    snprintf(save, sizeof save, "%s/saves/xboxrecomp", root);
    xbox_path_init(game, save);

    /* a UDATA file, a TDATA file, UDATA itself, with and without a trailing '\' */
    snprintf(want, sizeof want, "%s/UDATA/45410047/AB/p.nfs", save);
    expect("\\Device\\Harddisk0\\Partition1\\UDATA\\45410047\\AB\\p.nfs", want);
    snprintf(want, sizeof want, "%s/TDATA/45410047/x.dat", save);
    expect("\\Device\\Harddisk0\\Partition1\\TDATA\\45410047\\x.dat", want);
    snprintf(want, sizeof want, "%s/UDATA", save);
    expect("\\Device\\Harddisk0\\Partition1\\UDATA", want);
    expect("\\Device\\Harddisk0\\Partition1\\UDATA\\", want);
    /* mixed case, mixed prefix case */
    snprintf(want, sizeof want, "%s/UDATA/45410047", save);
    expect("\\device\\harddisk0\\PARTITION1\\uData\\45410047", want);
    snprintf(want, sizeof want, "%s/TDATA", save);
    expect("\\Device\\Harddisk0\\Partition1\\tdata", want);
    /* near misses stay in the game dir */
    snprintf(want, sizeof want, "%s/UDATAX/a.nfs", game);
    expect("\\Device\\Harddisk0\\Partition1\\UDATAX\\a.nfs", want);
    snprintf(want, sizeof want, "%s/UDAT/a.nfs", game);
    expect("\\Device\\Harddisk0\\Partition1\\UDAT\\a.nfs", want);
    snprintf(want, sizeof want, "%s/sub/UDATA/a", game);
    expect("\\Device\\Harddisk0\\Partition1\\sub\\UDATA\\a", want);
    /* a normal Partition1 path, D:, and the U:/T: folders are unchanged */
    snprintf(want, sizeof want, "%s/default.xbe", game);
    expect("\\Device\\Harddisk0\\Partition1\\default.xbe", want);
    snprintf(want, sizeof want, "%s/NFSUNDER/zdir.bin", game);
    expect("D:\\NFSUNDER\\zdir.bin", want);
    snprintf(want, sizeof want, "%s/UserData/a", save);
    expect("U:\\a", want);
    snprintf(want, sizeof want, "%s/TitleData/a", save);
    expect("T:\\a", want);

    snprintf(want, sizeof want, "rm -rf '%s'", root);
    if (system(want)) {}
    printf(fails ? "kernel_path: %d FAILED\n" : "kernel_path: OK\n", fails);
    return fails != 0;
}
