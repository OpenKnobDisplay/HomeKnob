/* SPDX-FileCopyrightText: 2026 HomeKnob contributors
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * hk_ws.c – WebSocket-Client (siehe hk_ws.h).
 *
 * Ablauf: TCP-Verbindung, dann eine HTTP-Anfrage „Upgrade: websocket“; antwortet der Server mit 101, werden
 * ab da Rahmen ausgetauscht. Jeder Rahmen hat einen kurzen Kopf (Typ, Länge); was der Client sendet, ist
 * mit 4 zufälligen Bytes maskiert (XOR), so verlangt es der Standard.
 */
#include "hk_ws.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define RX_CAP (HK_WS_MAX_MSG + 16)

enum { OP_CONT = 0, OP_TEXT = 1, OP_BIN = 2, OP_CLOSE = 8, OP_PING = 9, OP_PONG = 10 };

static unsigned next_rand(hk_ws_t *ws)
{
    /* xorshift: reicht für die Maske (kein Geheimnis, nur gegen Zwischenspeicher im Netz) */
    unsigned x = ws->rng ? ws->rng : 2463534242u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return ws->rng = x;
}

static bool wait_fd(int fd, bool write, int ms)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    struct timeval tv = {.tv_sec = ms / 1000, .tv_usec = (ms % 1000) * 1000};
    int r = select(fd + 1, write ? NULL : &set, write ? &set : NULL, NULL, &tv);
    return r > 0;
}

static bool send_all(hk_ws_t *ws, const void *data, size_t len)
{
    const char *p = data;
    while (len) {
        ssize_t n = send(ws->fd, p, len, 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            if (!wait_fd(ws->fd, true, 2000)) return false;
            continue;
        }
        if (n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool send_frame(hk_ws_t *ws, int op, const char *data, size_t len)
{
    uint8_t head[14];
    size_t h = 0;
    head[h++] = (uint8_t)(0x80 | op); /* FIN, Opcode */
    if (len < 126) {
        head[h++] = (uint8_t)(0x80 | len);
    } else if (len < 65536) {
        head[h++] = 0x80 | 126;
        head[h++] = (uint8_t)(len >> 8);
        head[h++] = (uint8_t)len;
    } else {
        head[h++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) head[h++] = (uint8_t)((uint64_t)len >> (8 * i));
    }
    uint8_t mask[4];
    unsigned r = next_rand(ws);
    memcpy(mask, &r, 4);
    memcpy(head + h, mask, 4);
    h += 4;
    /* Maskieren in Stücken, ohne großen Zwischenpuffer */
    if (!send_all(ws, head, h)) return false;
    uint8_t chunk[512];
    for (size_t off = 0; off < len;) {
        size_t n = len - off < sizeof chunk ? len - off : sizeof chunk;
        for (size_t i = 0; i < n; i++) chunk[i] = (uint8_t)data[off + i] ^ mask[(off + i) & 3];
        if (!send_all(ws, chunk, n)) return false;
        off += n;
    }
    return true;
}

bool hk_ws_open(const hk_ws_t *ws) { return ws->fd >= 0; }

void hk_ws_close(hk_ws_t *ws)
{
    if (ws->fd >= 0) {
        send_frame(ws, OP_CLOSE, "\x03\xe8", 2); /* 1000 = normal */
        close(ws->fd);
    }
    ws->fd = -1;
    free(ws->rx);
    free(ws->msg);
    ws->rx = ws->msg = NULL;
    ws->rx_len = ws->msg_len = 0;
    ws->in_msg = false;
}

static int connect_tcp(const char *host, int port, int timeout_ms, const char **err)
{
    char ports[8];
    snprintf(ports, sizeof ports, "%d", port);
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *res = NULL;
    if (getaddrinfo(host, ports, &hints, &res) != 0 || !res) {
        *err = "Adresse unbekannt";
        return -1;
    }
    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) {
        freeaddrinfo(res);
        *err = "kein Socket";
        return -1;
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    int r = connect(fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if (r < 0 && errno != EINPROGRESS) {
        close(fd);
        *err = "Verbindung abgelehnt";
        return -1;
    }
    if (r < 0) {
        int so = 0;
        socklen_t sl = sizeof so;
        if (!wait_fd(fd, true, timeout_ms) || getsockopt(fd, SOL_SOCKET, SO_ERROR, &so, &sl) < 0 || so) {
            close(fd);
            *err = so ? "Verbindung abgelehnt" : "keine Antwort";
            return -1;
        }
    }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); /* kleine Nachrichten sofort senden */
    return fd;
}

bool hk_ws_connect(hk_ws_t *ws, const char *host, int port, const char *path, int timeout_ms, const char **err)
{
    const char *dummy;
    if (!err) err = &dummy;
    memset(ws, 0, sizeof *ws);
    ws->fd = -1;
    ws->rng = (unsigned)time(NULL) ^ (unsigned)(uintptr_t)ws ^ 0x9E3779B9u;
    int fd = connect_tcp(host, port, timeout_ms, err);
    if (fd < 0) return false;
    ws->fd = fd;
    /* Schlüssel: 16 zufällige Bytes, base64 */
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t raw[18] = {0};
    for (int i = 0; i < 16; i++) raw[i] = (uint8_t)next_rand(ws);
    char key[25];
    for (int i = 0, o = 0; i < 18; i += 3) {
        uint32_t v = (uint32_t)raw[i] << 16 | (uint32_t)raw[i + 1] << 8 | raw[i + 2];
        key[o++] = B64[v >> 18 & 63], key[o++] = B64[v >> 12 & 63], key[o++] = B64[v >> 6 & 63],
        key[o++] = B64[v & 63];
    }
    key[22] = key[23] = '=', key[24] = 0;
    char req[512];
    int n = snprintf(req, sizeof req,
                     "GET %s HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n",
                     path, host, port, key);
    if (n <= 0 || n >= (int)sizeof req || !send_all(ws, req, (size_t)n)) {
        *err = "Senden fehlgeschlagen";
        hk_ws_close(ws);
        return false;
    }
    /* Antwortkopf lesen (bis Leerzeile); was danach kommt, gehört schon zu den Rahmen */
    ws->rx = malloc(RX_CAP);
    if (!ws->rx) {
        *err = "kein Speicher";
        hk_ws_close(ws);
        return false;
    }
    for (;;) {
        if (!wait_fd(ws->fd, false, timeout_ms)) {
            *err = "keine Antwort";
            hk_ws_close(ws);
            return false;
        }
        ssize_t r = recv(ws->fd, ws->rx + ws->rx_len, 2048 - ws->rx_len, 0);
        if (r <= 0) {
            *err = "Verbindung getrennt";
            hk_ws_close(ws);
            return false;
        }
        ws->rx_len += (size_t)r;
        ws->rx[ws->rx_len] = 0;
        char *end = strstr(ws->rx, "\r\n\r\n");
        if (end) {
            if (strncmp(ws->rx, "HTTP/1.1 101", 12) != 0) {
                *err = strncmp(ws->rx, "HTTP/1.1 404", 12) == 0 ? "falscher Pfad" : "kein WebSocket-Server";
                hk_ws_close(ws);
                return false;
            }
            size_t head = (size_t)(end + 4 - ws->rx);
            memmove(ws->rx, ws->rx + head, ws->rx_len - head);
            ws->rx_len -= head;
            return true;
        }
        if (ws->rx_len >= 2047) {
            *err = "Antwort zu lang";
            hk_ws_close(ws);
            return false;
        }
    }
}

bool hk_ws_send(hk_ws_t *ws, const char *text, size_t len)
{
    if (ws->fd < 0) return false;
    if (!send_frame(ws, OP_TEXT, text, len)) {
        hk_ws_close(ws);
        return false;
    }
    return true;
}

/* Einen vollständigen Rahmen aus rx herausnehmen. 1 = Rahmen da, 0 = unvollständig, -1 = Fehler */
static int take_frame(hk_ws_t *ws, int *op, bool *fin, char **payload, size_t *plen, size_t *used)
{
    const uint8_t *b = (const uint8_t *)ws->rx;
    if (ws->rx_len < 2) return 0;
    *fin = b[0] & 0x80;
    *op = b[0] & 0x0F;
    bool masked = b[1] & 0x80;
    uint64_t len = b[1] & 0x7F;
    size_t h = 2;
    if (len == 126) {
        if (ws->rx_len < 4) return 0;
        len = (uint64_t)b[2] << 8 | b[3];
        h = 4;
    } else if (len == 127) {
        if (ws->rx_len < 10) return 0;
        len = 0;
        for (int i = 0; i < 8; i++) len = len << 8 | b[2 + i];
        h = 10;
    }
    if (len > HK_WS_MAX_MSG) return -1;
    uint8_t mask[4] = {0};
    if (masked) { /* Server maskieren nicht; falls doch: entfernen */
        if (ws->rx_len < h + 4) return 0;
        memcpy(mask, b + h, 4);
        h += 4;
    }
    if (ws->rx_len < h + len) return 0;
    *payload = ws->rx + h;
    *plen = (size_t)len;
    if (masked) {
        for (size_t i = 0; i < len; i++) (*payload)[i] ^= mask[i & 3];
    }
    *used = h + (size_t)len;
    return 1;
}

int hk_ws_recv(hk_ws_t *ws, int wait_ms, const char **out, size_t *len)
{
    if (ws->fd < 0) return -1;
    for (;;) {
        /* zuerst schauen, ob schon ein ganzer Rahmen im Puffer liegt */
        int op;
        bool fin;
        char *pl;
        size_t pn, used;
        int t = take_frame(ws, &op, &fin, &pl, &pn, &used);
        if (t < 0) {
            hk_ws_close(ws);
            return -1;
        }
        if (t > 0) {
            int result = 0;
            if (op == OP_PING) {
                send_frame(ws, OP_PONG, pl, pn);
            } else if (op == OP_CLOSE) {
                hk_ws_close(ws);
                return -1;
            } else if (op == OP_TEXT || op == OP_BIN || op == OP_CONT) {
                if (op != OP_CONT) ws->msg_len = 0, ws->in_msg = true;
                if (!ws->in_msg || ws->msg_len + pn > HK_WS_MAX_MSG) {
                    hk_ws_close(ws);
                    return -1;
                }
                if (!ws->msg) ws->msg = malloc(HK_WS_MAX_MSG + 1);
                if (!ws->msg) {
                    hk_ws_close(ws);
                    return -1;
                }
                memcpy(ws->msg + ws->msg_len, pl, pn);
                ws->msg_len += pn;
                if (fin) {
                    ws->in_msg = false;
                    ws->msg[ws->msg_len] = 0;
                    *out = ws->msg;
                    *len = ws->msg_len;
                    result = (int)ws->msg_len + 1;
                }
            }
            memmove(ws->rx, ws->rx + used, ws->rx_len - used);
            ws->rx_len -= used;
            if (result) return result;
            continue;
        }
        /* mehr Daten holen */
        if (!wait_fd(ws->fd, false, wait_ms)) return 0;
        ssize_t r = recv(ws->fd, ws->rx + ws->rx_len, RX_CAP - ws->rx_len, 0);
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
        if (r <= 0) {
            hk_ws_close(ws);
            return -1;
        }
        ws->rx_len += (size_t)r;
        wait_ms = 0; /* Rest sofort auswerten */
    }
}
