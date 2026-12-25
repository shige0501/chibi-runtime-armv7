/* say <model folder> <text> > out.raw : 16-bit 24 kHz mono. The smallest use of chibi_say.h.
 * It uses write() and not stdio, whose symbols differ between the NDK's headers and musl. */
#include <string.h>
#include <unistd.h>
#include "chibi_say.h"

static int write_all(int to, const void *data, size_t n) {
    const char *p = data;
    while (n) { ssize_t k = write(to, p, n); if (k <= 0) return 1; p += k; n -= (size_t)k; }
    return 0;
}
static int write_audio(void *user, const int16_t *samples, size_t count) { (void)user; return write_all(1, samples, count * 2); }
static int fail(const char *why) { write_all(2, why, strlen(why)); write_all(2, "\n", 1); return 1; }

int main(int argc, char **argv) {
    char error[200] = "";
    if (argc != 3) return fail("usage: say <model folder> <text>");
    chibi_speaker *s = chibi_open(argv[1], "mio", 1, error, sizeof error);
    if (!s) return fail(error);
    int failed = chibi_say(s, argv[2], write_audio, 0, error, sizeof error);
    chibi_close(s);
    return failed ? fail(error) : 0;
}
