/* secprobe: checks the security policy's one promise, that the decoder has no path to
 * the bus the servo board sits on.
 *
 *   secprobe serve /dev/i2c1          stand in for the I2C driver where there is none (QEMU):
 *                                     a resource manager that attaches the path and accepts opens
 *   secprobe open /dev/i2c1 [file [label]]
 *                                     try to open the path for reading and writing; print the
 *                                     result, labelled, and append it to file
 *
 * Run the second form under a type, for example `on -T decoder_t secprobe open /dev/i2c1`.
 * Exit status: 0 opened, 3 refused (EACCES or EPERM), 4 any other failure.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* <sys/iofunc.h> first: it sets the OCB and attribute types <sys/dispatch.h> uses */
#include <sys/iofunc.h>
#include <sys/dispatch.h>

static int serve(const char *path)
{
    dispatch_t *dpp = dispatch_create();
    if (!dpp) {
        perror("dispatch_create");
        return 4;
    }
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    if (resmgr_attach(dpp, NULL, path, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        fprintf(stderr, "secprobe: cannot attach %s: %s\n", path, strerror(errno));
        return errno == EACCES || errno == EPERM ? 3 : 4;
    }
    fprintf(stderr, "secprobe: serving %s\n", path);
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (c) {
            ctp = c;
            dispatch_handler(ctp);
        }
    }
    return 0;
}

static int probe(const char *path, const char *out, const char *label)
{
    const int fd = open(path, O_RDWR);
    const int err = errno;
    char line[256];
    if (fd >= 0) {
        snprintf(line, sizeof line, "%s (pid %d): open %s: ok\n", label, getpid(), path);
        close(fd);
    } else {
        snprintf(line, sizeof line, "%s (pid %d): open %s: refused, %s (errno %d)\n", label, getpid(),
                 path, strerror(err), err);
    }
    fputs(line, stdout);
    if (out) {
        FILE *f = fopen(out, "a");
        if (f) {
            fputs(line, f);
            fclose(f);
        }
    }
    if (fd >= 0) {
        return 0;
    }
    return err == EACCES || err == EPERM ? 3 : 4;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "serve")) {
        return serve(argv[2]);
    }
    if (argc >= 3 && !strcmp(argv[1], "open")) {
        return probe(argv[2], argc >= 4 ? argv[3] : NULL, argc >= 5 ? argv[4] : "secprobe");
    }
    fprintf(stderr, "usage: secprobe serve <path> | secprobe open <path> [result-file [label]]\n");
    return 2;
}
