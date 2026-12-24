/*
 * rastertotd4: CUPS raster filter for the Brother TD-4210D (203 dpi, 832-dot head).
 * Written from Brother's "Raster Command Reference TD-4xxxD" v1.03; section numbers below refer to it.
 *
 * Usage (by CUPS): rastertotd4 job user title copies options [file]
 */
#include <cups/cups.h>
#include <cups/ppd.h>
#include <cups/raster.h>
#include <cups/sidechannel.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define HEAD_DOTS   832                 /* 4.3.5: pins on the head */
#define LINE_BYTES  (HEAD_DOTS / 8)     /* always 104, whatever the label width */
#define INVALIDATE  350                 /* 7, NULL: TD-4210D takes 350 */
#define FEED_DOTS   24                  /* 4.3.3: 3 mm, minimum for continuous tape */

static volatile sig_atomic_t canceled = 0;
static void on_term(int sig) { (void)sig; canceled = 1; }

static void put(const void *p, size_t n) { fwrite(p, 1, n, stdout); }
#define CMD(...) do { const unsigned char c_[] = {__VA_ARGS__}; put(c_, sizeof c_); } while (0)

/* TIFF PackBits (7, M). Returns the length; never more than LINE_BYTES + 1. */
static size_t packbits(const unsigned char *in, unsigned char *out) {
    size_t o = 0, i = 0;
    while (i < LINE_BYTES) {
        size_t run = 1;
        while (i + run < LINE_BYTES && in[i + run] == in[i]) run++;
        if (run >= 2) {
            out[o++] = (unsigned char)(257 - run);
            out[o++] = in[i];
            i += run;
        } else {
            size_t start = i++;
            while (i < LINE_BYTES && !(i + 1 < LINE_BYTES && in[i] == in[i + 1])) i++;
            out[o++] = (unsigned char)(i - start - 1);
            memcpy(out + o, in + start, i - start);
            o += i - start;
        }
    }
    if (o > LINE_BYTES) {               /* the manual asks for one literal block in this case */
        out[0] = LINE_BYTES - 1;
        memcpy(out + 1, in, LINE_BYTES);
        o = LINE_BYTES + 1;
    }
    return o;
}

/* Ask the printer how it is and log the answer (5). Printing goes on without a reply. */
static void check_status(int want_w, int want_l) {
    unsigned char s[32];
    size_t got = 0;
    CMD(0x1B, 0x69, 0x53);
    fflush(stdout);
    while (got < sizeof s) {
        ssize_t n = cupsBackChannelRead((char *)s + got, sizeof s - got, 3.0);
        if (n <= 0) break;
        got += (size_t)n;
    }
    if (got < sizeof s || s[0] != 0x80 || s[1] != 0x20) {
        fprintf(stderr, "DEBUG: TD4: no usable status reply (%zu bytes), printing anyway\n", got);
        return;
    }
    fprintf(stderr, "DEBUG: TD4: status model=%c%c err1=%02x err2=%02x type=%02x media=%dx%d mm\n",
            s[3], s[4], s[8], s[9], s[11], s[10], s[17]);
    fprintf(stderr, "STATE: %cmedia-empty-error\n", (s[8] & 0x02) || (s[9] & 0x40) ? '+' : '-');
    fprintf(stderr, "STATE: %ccover-open-error\n", (s[9] & 0x10) ? '+' : '-');
    if (s[9] & 0x10) fputs("ERROR: The label printer's cover is open.\n", stderr);
    else if ((s[8] & 0x02) || (s[9] & 0x40)) fputs("ERROR: The label printer is out of labels or cannot feed them.\n", stderr);
    if (s[10] && (abs(s[10] - want_w) > 3 || (want_l && s[17] && abs(s[17] - want_l) > 3)))
        fprintf(stderr, "WARNING: TD4: printer is set for %dx%d mm labels, this job is %dx%d mm\n",
                s[10], s[17], want_w, want_l);
}

static int is_choice(ppd_file_t *ppd, int nopt, cups_option_t *opt, const char *name, const char *want) {
    const char *v = cupsGetOption(name, nopt, opt);
    if (!v && ppd) {
        ppd_choice_t *c = ppdFindMarkedChoice(ppd, name);
        if (c) v = c->choice;
    }
    return v && !strcasecmp(v, want);
}

/* Darkness (0 white .. 255 black) of pixel x. */
static int darkness(const cups_page_header2_t *h, const unsigned char *row, unsigned x) {
    int black_is_high = h->cupsColorSpace == CUPS_CSPACE_K;
    int v = h->cupsBitsPerPixel == 1 ? ((row[x / 8] >> (7 - x % 8)) & 1) * 255 : row[x];
    return black_is_high ? v : 255 - v;
}

int main(int argc, char **argv) {
    if (argc < 6 || argc > 7) {
        fputs("Usage: rastertotd4 job user title copies options [file]\n", stderr);
        return 1;
    }
    int fd = 0;
    if (argc == 7 && (fd = open(argv[6], O_RDONLY)) < 0) { perror("ERROR: rastertotd4"); return 1; }

    struct sigaction sa = {.sa_handler = on_term};
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    cups_option_t *opt = NULL;
    int nopt = cupsParseOptions(argv[5], 0, &opt);
    ppd_file_t *ppd = getenv("PPD") ? ppdOpenFile(getenv("PPD")) : NULL;
    if (ppd) { ppdMarkDefaults(ppd); cupsMarkOptions(ppd, nopt, opt); }
    int continuous = is_choice(ppd, nopt, opt, "TDMedia", "Continuous");
    int photo      = is_choice(ppd, nopt, opt, "TDStyle", "Photo");
    int turn       = is_choice(ppd, nopt, opt, "TDRotate", "True");
    const char *uri = getenv("DEVICE_URI");
    int live = uri && !strncmp(uri, "usb:", 4);

    cups_raster_t *ras = cupsRasterOpen(fd, CUPS_RASTER_READ);
    if (!ras) { fputs("ERROR: Unable to read the page data.\n", stderr); return 1; }

    cups_page_header2_t h;
    int page = 0, rc = 0;
    while (!canceled && cupsRasterReadHeader2(ras, &h)) {
        unsigned W = h.cupsWidth, H = h.cupsHeight;
        if ((h.cupsBitsPerPixel != 8 && h.cupsBitsPerPixel != 1) || h.cupsNumColors > 1 || !W || !H ||
            H > 24000 || h.cupsBytesPerLine < (h.cupsBitsPerPixel == 8 ? W : (W + 7) / 8)) {
            fputs("ERROR: Unsupported page format.\n", stderr);
            rc = 1;
            break;
        }
        int wmm = (int)lround(h.cupsPageSize[0] * 25.4 / 72), lmm = continuous ? 0 : (int)lround(h.cupsPageSize[1] * 25.4 / 72);
        if (wmm > 255 || lmm > 255) { fputs("ERROR: Label is too large.\n", stderr); rc = 1; break; }

        unsigned char *bits = calloc(H, LINE_BYTES), *row = malloc(h.cupsBytesPerLine);
        int *err = calloc(2 * ((size_t)W + 2), sizeof *err);
        if (!bits || !row || !err) { fputs("ERROR: Out of memory.\n", stderr); return 1; }
        int *cur = err, *nxt = err + W + 2;
        int left = (HEAD_DOTS - (int)W) / 2;

        for (unsigned y = 0; y < H && !canceled; y++) {
            if (!cupsRasterReadPixels(ras, row, h.cupsBytesPerLine)) {
                fputs("ERROR: Page data ended early.\n", stderr);
                rc = 1;
                break;
            }
            memset(nxt, 0, (W + 2) * sizeof *nxt);
            for (unsigned x = 0; x < W; x++) {
                int v = darkness(&h, row, x), on;
                if (photo) {                       /* Floyd-Steinberg */
                    v += cur[x + 1] / 16;
                    on = v >= 128;
                    int e = v - (on ? 255 : 0);
                    cur[x + 2] += e * 7; nxt[x] += e * 3; nxt[x + 1] += e * 5; nxt[x + 2] += e;
                } else {
                    on = v >= 128;
                }
                if (!on) continue;
                int px = left + (int)x;
                if (px < 0 || px >= HEAD_DOTS) continue;
                /* 4.3.5: the first byte is the RIGHT edge, so a line is sent mirrored. */
                unsigned yy = turn ? H - 1 - y : y;
                int col = turn ? px : HEAD_DOTS - 1 - px;
                bits[(size_t)yy * LINE_BYTES + col / 8] |= (unsigned char)(0x80 >> (col % 8));
            }
            int *t = cur; cur = nxt; nxt = t;
        }
        free(row); free(err);
        if (rc || canceled) { free(bits); break; }

        if (page == 0) {
            static const unsigned char zeros[INVALIDATE];
            put(zeros, sizeof zeros);
            CMD(0x1B, 0x40);
            CMD(0x1B, 0x69, 0x61, 0x01);
            if (live) check_status(wmm, lmm);
        } else {
            CMD(0x0C);                              /* ends the previous page */
        }
        page++;
        fprintf(stderr, "PAGE: %d 1\n", page);

        CMD(0x1B, 0x69, 0x61, 0x01);                /* raster mode */
        CMD(0x1B, 0x69, 0x21, 0x01);                /* no automatic status */
        CMD(0x1B, 0x69, 0x7A, 0x80, continuous ? 0x0A : 0x0B, (unsigned char)wmm, (unsigned char)lmm,
            H & 255, (H >> 8) & 255, (H >> 16) & 255, (H >> 24) & 255, page > 1, 0);
        CMD(0x1B, 0x69, 0x4D, 0x00);                /* no cutter, no peeler */
        CMD(0x1B, 0x69, 0x64, continuous ? FEED_DOTS : 0, 0x00);
        CMD(0x4D, 0x02);                            /* PackBits */
        for (unsigned y = 0; y < H; y++) {
            static const unsigned char blank[LINE_BYTES];
            const unsigned char *l = bits + (size_t)y * LINE_BYTES;
            if (!memcmp(l, blank, LINE_BYTES)) { CMD(0x5A); continue; }
            unsigned char z[LINE_BYTES * 2 + 2];
            size_t n = packbits(l, z);
            CMD(0x67, 0x00, (unsigned char)n);
            put(z, n);
        }
        free(bits);
    }

    if (page) {
        if (canceled || rc) {                       /* flush a half-sent page, then reset */
            static const unsigned char zeros[INVALIDATE];
            put(zeros, sizeof zeros);
            CMD(0x1B, 0x40);
        } else {
            CMD(0x1A);
        }
        CMD(0x1B, 0x69, 0x61, 0xFF);                /* back to the printer's own default mode */
    } else if (!canceled && !rc) {
        fputs("ERROR: No pages found.\n", stderr);
        rc = 1;
    }
    if (fflush(stdout) || ferror(stdout)) rc = 1;
    cupsRasterClose(ras);
    if (ppd) ppdClose(ppd);
    cupsFreeOptions(nopt, opt);
    return rc;
}
