/* Two-player LAN transport. Only the paired console can open the data
 * stream. No addresses, native descriptors or IP ports come from Java. */
#if defined(NJ_3DS) || defined(NJ_LAN_TEST)
#include "lan.h"
#include "../pal/pal.h"
#include "../vm/vm.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>

#define DISCOVERY 44990
#define STREAM 44991
#define MAX_SMS 1024
#define HEADER 8

static int udp = -1, server = -1, client = -1, incoming = -1;
static uint32_t local, broadcast, peer;
static int room;
static int64_t last_poll, last_hello, last_seen;
static char service[33], remote[33];
static uint8_t inbox[8][MAX_SMS + HEADER];
static int lengths[8];

#ifdef NJ_LAN_TEST
/* Only used in a separate host test build. */
int lan_platform_start(uint32_t *ip, uint32_t *dest)
{
    *ip = *dest = htonl(INADDR_LOOPBACK);
    return 1;
}
void lan_platform_stop(void) {}
#endif

static void drop(int *fd)
{
    if (*fd >= 0) close(*fd);
    *fd = -1;
}

static struct sockaddr_in address(uint32_t ip, int port)
{
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = ip;
    a.sin_port = htons(port);
    return a;
}

static int open_socket(int type, int port)
{
    int fd = socket(AF_INET, type, 0);
    if (fd < 0) return -1;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    if (type == SOCK_DGRAM)
        setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
    struct sockaddr_in a = address(INADDR_ANY, port);
#ifdef NJ_LAN_TEST
    a.sin_addr.s_addr = local;
#endif
    if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 ||
        (port && bind(fd, (struct sockaddr *)&a, sizeof a) < 0))
        drop(&fd);
    return fd;
}

static int packet(uint32_t ip, int kind, int port, const void *body, int n)
{
    uint8_t data[MAX_SMS + HEADER] = {'P','N','M',1,room,kind,port >> 8,port};
    memcpy(data + HEADER, body, n);
    struct sockaddr_in addr = address(ip, DISCOVERY);
    return sendto(udp, data, HEADER + n, 0, (struct sockaddr *)&addr, sizeof addr) == HEADER + n;
}

void lan_poll(void)
{
    if (udp < 0) return;
    int64_t now = pal_time_ms();
    if (now - last_poll < 25) return;
    last_poll = now;
    if (peer && now - last_seen > 5000 && client < 0 && incoming < 0) {
        peer = 0;
        remote[0] = 0;
    }
    if (now - last_hello >= 750) {
        packet(broadcast, 0, 0, service, strlen(service));
        last_hello = now;
    }
    for (int i = 0; i < 8; i++) {
        uint8_t data[MAX_SMS + HEADER + 1];
        struct sockaddr_in from = {0};
        socklen_t len = sizeof from;
        int n = recvfrom(udp, data, sizeof data, 0, (struct sockaddr *)&from, &len);
        if (n < 0) break;
        uint32_t ip = from.sin_addr.s_addr;
#ifndef NJ_LAN_TEST
        if (ip == local) continue;
#endif
        if (n < HEADER || n > HEADER + MAX_SMS || memcmp(data, "PNM\1", 4) ||
            data[4] != room || from.sin_port != htons(DISCOVERY) ||
            (peer && peer != ip)) continue;
        if (data[5] == 0 && (n == HEADER || n == HEADER + 32)) {
            data[n] = 0;
            if (strspn((const char *)data + HEADER, "0123456789ABCDEF") != (size_t)n - HEADER)
                continue;
            peer = ip;
            last_seen = now;
            memcpy(remote, data + HEADER, n - HEADER);
            remote[n - HEADER] = 0;
        } else if (ip == peer && (data[5] == 1 || data[5] == 2)) {
            for (int j = 0; j < 8; j++) {
                if (lengths[j]) continue;
                memcpy(inbox[j], data, n);
                lengths[j] = n;
                break;
            }
        }
    }
}

int lan_status(void)
{
    return udp < 0 ? 0 : peer ? 2 : 1;
}

static int ready(Thread *t, Slot *args, Slot *ret)
{
    lan_poll();
    ret->i = lan_status();
    return NATIVE_OK;
}

static int advertised(Thread *t, Slot *args, Slot *ret)
{
    if (*remote) ret->ref = str_new_utf8(t, remote);
    return NATIVE_OK;
}

static int listen_service(Thread *t, Slot *args, Slot *ret)
{
    if (udp < 0 || server >= 0 || !args[0].ref) return NATIVE_OK;
    server = open_socket(SOCK_STREAM, STREAM);
    if (server >= 0 && listen(server, 1) == 0) {
        str_to_utf8(args[0].ref, service, sizeof service);
        last_hello = -1000;
        ret->i = 1;
    } else drop(&server);
    return NATIVE_OK;
}

static int accept_peer(Thread *t, Slot *args, Slot *ret)
{
    ret->i = -1;
    if (server < 0 || incoming >= 0) return NATIVE_OK;
    struct sockaddr_in a = {0};
    socklen_t size = sizeof a;
    incoming = accept(server, (struct sockaddr *)&a, &size);
    if (incoming < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) ret->i = 0;
    } else if (a.sin_addr.s_addr != peer || fcntl(incoming, F_SETFL, O_NONBLOCK) < 0) {
        drop(&incoming);
        ret->i = 0;
    } else ret->i = 2;
    return NATIVE_OK;
}

static int connect_peer(Thread *t, Slot *args, Slot *ret)
{
    ret->i = -1;
    if (!peer || udp < 0) return NATIVE_OK;
    if (args[0].i) {
        if (client >= 0) return NATIVE_OK;
        client = open_socket(SOCK_STREAM, 0);
        if (client < 0) return NATIVE_OK;
        struct sockaddr_in a = address(peer, STREAM);
        if (connect(client, (struct sockaddr *)&a, sizeof a) == 0) {
            ret->i = 1;
            return NATIVE_OK;
        }
        if (errno != EINPROGRESS && errno != EWOULDBLOCK) {
            drop(&client);
            return NATIVE_OK;
        }
    }
    if (client < 0) return NATIVE_OK;
    struct pollfd p = {client, POLLOUT, 0};
    int status = poll(&p, 1, 0);
    if (!status) ret->i = 0;
    else {
        int error = 0;
        socklen_t len = sizeof error;
        if (status > 0 && (p.revents & POLLOUT) &&
            getsockopt(client, SOL_SOCKET, SO_ERROR, &error, &len) == 0 && !error)
            ret->i = 1;
        else drop(&client);
    }
    return NATIVE_OK;
}

static int transfer(Thread *t, Slot *args, Slot *ret)
{
    int fd = args[0].i == 1 ? client : args[0].i == 2 ? incoming : -1;
    Object *buf = args[1].ref;
    int off = args[2].i, len = args[3].i;
    ret->i = -2;
    if (fd < 0 || !buf || off < 0 || len < 0 || off > ARRAY_LEN(buf) - len)
        return NATIVE_OK;
    uint8_t *p = ARRAY_DATA(buf, uint8_t) + off;
    int n = args[4].i ? send(fd, p, len, MSG_NOSIGNAL) : recv(fd, p, len, 0);
    if (n >= 0) ret->i = n ? n : -1;
    else if (errno == EAGAIN || errno == EWOULDBLOCK) ret->i = 0;
    return NATIVE_OK;
}

static int disconnect(Thread *t, Slot *args, Slot *ret)
{
    switch (args[0].i) {
    case 0: drop(&server); service[0] = 0; last_hello = -1000; break;
    case 1: drop(&client); break;
    case 2: drop(&incoming); break;
    }
    return NATIVE_OK;
}

static int send_sms(Thread *t, Slot *args, Slot *ret)
{
    Object *body = args[2].ref;
    if (peer && body && ARRAY_LEN(body) <= MAX_SMS)
        ret->i = packet(peer, args[1].i ? 2 : 1, args[0].i,
                        ARRAY_DATA(body, uint8_t), ARRAY_LEN(body));
    return NATIVE_OK;
}

static int receive_sms(Thread *t, Slot *args, Slot *ret)
{
    for (int i = 0; i < 8; i++) {
        uint8_t *data = inbox[i];
        if (!lengths[i] || (data[6] * 256 + data[7]) != args[0].i) continue;
        int n = lengths[i] - HEADER;
        Array *a = vm_new_prim_array(t, 'B', n + 1);
        if (!a) break;
        uint8_t *out = ARRAY_DATA(a, uint8_t);
        out[0] = data[5];
        memcpy(out + 1, data + HEADER, n);
        ret->ref = (Object *)a;
        for (int j = i; j < 7; j++) {
            lengths[j] = lengths[j+1];
            memcpy(inbox[j], inbox[j+1], lengths[j]);
        }
        lengths[7] = 0;
        break;
    }
    return NATIVE_OK;
}

#define LAN "nanojava/Lan"
static const NativeEntry natives[] = {
    {LAN, "status", "()I", ready},
    {LAN, "service", "()Ljava/lang/String;", advertised},
    {LAN, "listen", "(Ljava/lang/String;)Z", listen_service},
    {LAN, "accept", "()I", accept_peer},
    {LAN, "connect", "(Z)I", connect_peer},
    {LAN, "transfer", "(I[BIIZ)I", transfer},
    {LAN, "close", "(I)V", disconnect},
    {LAN, "send", "(IZ[B)Z", send_sms},
    {LAN, "receive", "(I)[B", receive_sms},
    {NULL, NULL, NULL, NULL}
};

void lan_start(int id)
{
    native_register(natives);
    if (!id || !lan_platform_start(&local, &broadcast)) return;
    room = id;
    last_poll = last_hello = -1000;
    udp = open_socket(SOCK_DGRAM, DISCOVERY);
    if (udp < 0) lan_platform_stop();
}

void lan_stop(void)
{
    drop(&client);
    drop(&incoming);
    drop(&server);
    drop(&udp);
    peer = 0;
    service[0] = remote[0] = 0;
    memset(lengths, 0, sizeof lengths);
    lan_platform_stop();
}
#endif
