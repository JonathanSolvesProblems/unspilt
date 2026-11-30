/* unspilt-web: the live view, served from the target at low priority.
 *
 *   GET /           files from the web root (index.html, app.js, ...)
 *   GET /live       {"live":true, machine, source (replay or sensors), channels, fs}
 *   GET /events     Server-Sent Events, 20 per second: /dev/hand's status line plus the
 *                   muscle level per channel (RMS over the last 50 ms of /dev/emg)
 *
 * One thread, poll() over the listening socket, connections waiting for their request, and
 * /dev/emg. It only reads /dev/hand and /dev/emg; under the security policy its type,
 * unspilt_web_t, may connect to the hand controller, emgd, the network stack and the file
 * system, and nothing else (config/secpol/boot-enforced.secpol).
 *
 *   unspilt-web [-p port] [-r web_root]
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "emg_dcmd.h"
#include "unspilt.h"

#define MAX_CLIENTS 8
#define MAX_PENDING 8
#define PENDING_MS  10000   /* a connection that sends no request in this long is dropped */

static int clients[MAX_CLIENTS];     /* /events streams */
static int n_clients;
/* Accepted connections whose request has not arrived yet. They wait in poll(), never in
 * recv(): a browser's idle preconnect socket would otherwise stop the whole server, and
 * with it the live stream, until the browser gave up on it (measured: 80 events in 4 s
 * dropped to 0 while one silent connection was open). */
static int      pending[MAX_PENDING];
static uint64_t pending_since[MAX_PENDING];
static int      n_pending;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

static void send_all(int fd, const char *buf, size_t len)
{
    while (len) {
        ssize_t w = send(fd, buf, len, MSG_NOSIGNAL);
        if (w <= 0) {
            return;
        }
        buf += w;
        len -= (size_t)w;
    }
}

static const char *mime(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".js")) return "text/javascript; charset=utf-8";
    if (!strcmp(dot, ".css")) return "text/css; charset=utf-8";
    if (!strcmp(dot, ".json")) return "application/json";
    if (!strcmp(dot, ".svg")) return "image/svg+xml";
    if (!strcmp(dot, ".png")) return "image/png";
    if (!strcmp(dot, ".webp")) return "image/webp";
    if (!strcmp(dot, ".woff2")) return "font/woff2";
    return "application/octet-stream";
}

static void serve_file(int fd, const char *root, const char *url)
{
    char path[512];
    if (!strcmp(url, "/")) {
        url = "/index.html";
    }
    if (strstr(url, "..")) {
        send_all(fd, "HTTP/1.0 400 Bad Request\r\n\r\n", 28);
        return;
    }
    snprintf(path, sizeof path, "%s%s", root, url);
    FILE *f = fopen(path, "rb");
    if (!f) {
        const char *nf = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
        send_all(fd, nf, strlen(nf));
        return;
    }
    struct stat st;
    fstat(fileno(f), &st);
    char hdr[256];
    int n = snprintf(hdr, sizeof hdr, "HTTP/1.0 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\n"
                     "Cache-Control: no-cache\r\n\r\n", mime(path), (long long)st.st_size);
    send_all(fd, hdr, (size_t)n);
    char buf[8192];
    size_t r;
    while ((r = fread(buf, 1, sizeof buf, f)) > 0) {
        send_all(fd, buf, r);
    }
    fclose(f);
}

/* What the page says it is showing: the machine as QNX reports it, and where the EMG comes
 * from (a replayed recording or the sensors), so a QEMU replay never claims to be the Pi. */
static void send_live(int fd)
{
    struct utsname u;
    const char *machine = uname(&u) == 0 ? u.machine : "unknown";
    emg_info_t info;
    memset(&info, 0, sizeof info);
    const char *source = "none";
    int e = open("/dev/emg", O_RDONLY);
    if (e >= 0) {
        if (devctl(e, DCMD_EMG_INFO, &info, sizeof info, NULL) == EOK) {
            source = info.source == EMG_SOURCE_REPLAY ? "replay"
                   : info.source == EMG_SOURCE_MCP3208 ? "sensors" : "unknown";
        }
        close(e);
    }
    char body[256];
    int bn = snprintf(body, sizeof body,
                      "{\"live\":true,\"machine\":\"%s\",\"source\":\"%s\",\"channels\":%u,\"fs\":%u}",
                      machine, source, info.n_ch, info.fs);
    char hdr[192];
    int hn = snprintf(hdr, sizeof hdr, "HTTP/1.0 200 OK\r\nContent-Type: application/json\r\n"
                      "Content-Length: %d\r\nCache-Control: no-store\r\n\r\n", bn);
    send_all(fd, hdr, (size_t)hn);
    send_all(fd, body, (size_t)bn);
}

static void handle_request(int fd, const char *root)
{
    char req[1024];
    ssize_t n = recv(fd, req, sizeof req - 1, 0);
    if (n <= 0) {
        close(fd);
        return;
    }
    req[n] = 0;
    char method[8], url[256];
    if (sscanf(req, "%7s %255s", method, url) != 2 || strcmp(method, "GET")) {
        close(fd);
        return;
    }
    if (!strcmp(url, "/live")) {
        send_live(fd);
        close(fd);
        return;
    }
    if (!strcmp(url, "/events")) {
        if (n_clients >= MAX_CLIENTS) {
            close(fd);
            return;
        }
        const char *h = "HTTP/1.0 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n"
                        "Access-Control-Allow-Origin: *\r\n\r\n";
        send_all(fd, h, strlen(h));
        clients[n_clients++] = fd;
        return;
    }
    serve_file(fd, root, url);
    close(fd);
}

static int read_hand(char *buf, size_t len)
{
    int fd = open("/dev/hand", O_RDONLY);
    if (fd < 0) {
        return snprintf(buf, len, "null");
    }
    ssize_t n = read(fd, buf, len - 1);
    close(fd);
    if (n <= 0) {
        return snprintf(buf, len, "null");
    }
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
        n--;
    }
    buf[n] = 0;
    return (int)n;
}

int main(int argc, char **argv)
{
    int port = 8080;
    const char *root = "/data/unspilt/web";
    int opt;
    while ((opt = getopt(argc, argv, "p:r:")) != -1) {
        if (opt == 'p') port = atoi(optarg);
        else if (opt == 'r') root = optarg;
    }
    signal(SIGPIPE, SIG_IGN);
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 8)) {
        perror("unspilt-web: bind/listen");
        return 1;
    }
    fprintf(stderr, "unspilt-web: http://<target>:%d/ serving %s\n", port, root);

    int emg = -1;
    emg_info_t info = { 0 };
    double sumsq[UNSPILT_MAX_CH] = { 0 };
    long nsamp = 0;
    uint64_t next_tick = now_ms() + 50;
    for (;;) {
        if (emg < 0) {
            emg = open("/dev/emg", O_RDONLY);
            if (emg >= 0 && devctl(emg, DCMD_EMG_INFO, &info, sizeof info, NULL) != EOK) {
                close(emg);
                emg = -1;
            }
        }
        /* listening socket, /dev/emg (ignored while closed: fd -1), then pending requests */
        struct pollfd p[2 + MAX_PENDING];
        p[0] = (struct pollfd){ .fd = ls, .events = POLLIN };
        p[1] = (struct pollfd){ .fd = emg, .events = POLLIN };
        const int np = n_pending;
        for (int i = 0; i < np; i++) {
            p[2 + i] = (struct pollfd){ .fd = pending[i], .events = POLLIN };
        }
        uint64_t t = now_ms();
        int wait = t >= next_tick ? 0 : (int)(next_tick - t);
        poll(p, (nfds_t)(2 + np), wait);
        /* newest first, so a removal only moves an entry that has already been looked at */
        const uint64_t tn = now_ms();
        for (int i = np - 1; i >= 0; i--) {
            const int ready = p[2 + i].revents & (POLLIN | POLLHUP | POLLERR);
            if (!ready && tn - pending_since[i] <= PENDING_MS) {
                continue;
            }
            const int c = pending[i];
            pending[i] = pending[--n_pending];
            pending_since[i] = pending_since[n_pending];
            if (ready) {
                handle_request(c, root);
            } else {
                close(c);
            }
        }
        if (p[0].revents & POLLIN) {
            int c = accept(ls, NULL, NULL);
            if (c >= 0) {
                /* a client that stops reading or writing cannot hold the server either */
                struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };
                setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
                setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
                if (n_pending < MAX_PENDING) {
                    pending[n_pending] = c;
                    pending_since[n_pending++] = tn;
                } else {
                    close(c);
                }
            }
        }
        if (emg >= 0 && (p[1].revents & POLLIN)) {
            unspilt_frame_t fr[128];
            ssize_t r;
            while ((r = read(emg, fr, sizeof fr)) > 0) {
                for (size_t i = 0; i < (size_t)r / sizeof fr[0]; i++) {
                    for (uint32_t c = 0; c < info.n_ch; c++) {
                        double v = fr[i].ch[c] * info.volts_per_lsb;
                        sumsq[c] += v * v;
                    }
                    nsamp++;
                }
            }
        }
        if (now_ms() < next_tick) {
            continue;
        }
        next_tick += 50;
        if (!n_clients) {
            memset(sumsq, 0, sizeof sumsq);
            nsamp = 0;
            continue;
        }
        char hand[900], msg[1400];
        read_hand(hand, sizeof hand);
        int n = snprintf(msg, sizeof msg, "data: {\"t\":%llu,\"hand\":%s,\"emg_uv\":[", (unsigned long long)now_ms(), hand);
        for (uint32_t c = 0; c < info.n_ch && n < (int)sizeof msg - 32; c++) {
            n += snprintf(msg + n, sizeof msg - n, "%s%.1f", c ? "," : "", nsamp ? sqrt(sumsq[c] / nsamp) * 1e6 : 0.0);
        }
        n += snprintf(msg + n, sizeof msg - n, "]}\n\n");
        memset(sumsq, 0, sizeof sumsq);
        nsamp = 0;
        for (int i = 0; i < n_clients;) {
            if (send(clients[i], msg, (size_t)n, MSG_NOSIGNAL) < 0) {
                close(clients[i]);
                clients[i] = clients[--n_clients];
            } else {
                i++;
            }
        }
    }
}
