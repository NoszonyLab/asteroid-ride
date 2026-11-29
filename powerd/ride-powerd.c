// SPDX-License-Identifier: GPL-3.0-or-later
//
// Holds a wake lock for whoever asks over D-Bus, and nothing else. A hold is a
// lease: it ends with Release, when the caller leaves the bus, or when the
// caller does not renew it. The lock itself has a timeout in the kernel, so it
// also ends if this process does not get to end it.

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#define NAME "org.asteroidos.RidePower"
#define PATH "/org/asteroidos/RidePower"
#define INTERFACE "org.asteroidos.RidePower1"
#define LOCK "asteroid-ride"
#define SEC 1000000ULL

enum { MAX_HOLDERS = 8, KERNEL_EXTRA_S = 30, IDLE_S = 10 };

struct holder {
    char name[64];
    sd_bus_track *track;
    sd_event_source *lease;
};

static struct {
    sd_event *event;
    sd_bus *bus;
    sd_event_source *idle;
    struct holder holders[MAX_HOLDERS];
    const char *power;
    unsigned lease;
    bool locked;
} g = { .power = "/sys/power", .lease = 90 };

static int put(const char *file, const char *text)
{
    char path[256];
    int fd, r = 0;

    snprintf(path, sizeof path, "%s/%s", g.power, file);
    fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return -errno;
    if (write(fd, text, strlen(text)) < 0)
        r = -errno;
    close(fd);
    return r;
}

static int lock(void)
{
    char text[64];
    int r;

    snprintf(text, sizeof text, "%s %llu", LOCK, (g.lease + KERNEL_EXTRA_S) * 1000000000ULL);
    r = put("wake_lock", text);
    if (r >= 0)
        g.locked = true;
    return r;
}

static int unlock(void)
{
    int r = put("wake_unlock", LOCK);

    g.locked = false;
    return r == -EINVAL ? 0 : r; /* there was none */
}

static int on_idle(sd_event_source *s, uint64_t usec, void *user)
{
    (void)s, (void)usec, (void)user;
    return sd_event_exit(g.event, 0);
}

static void idle(bool yes)
{
    g.idle = sd_event_source_disable_unref(g.idle);
    if (yes)
        sd_event_add_time_relative(g.event, &g.idle, CLOCK_BOOTTIME, IDLE_S * SEC, 0, on_idle, NULL);
}

static struct holder *find(const char *name)
{
    for (int i = 0; i < MAX_HOLDERS; i++)
        if (!strcmp(g.holders[i].name, name))
            return &g.holders[i];
    return NULL;
}

static void drop(struct holder *h, const char *why)
{
    bool any = false;
    int r;

    if (!h || !h->name[0])
        return;
    printf("%s: %s\n", h->name, why);
    h->name[0] = 0;
    h->track = sd_bus_track_unref(h->track);
    h->lease = sd_event_source_disable_unref(h->lease);
    for (int i = 0; i < MAX_HOLDERS; i++)
        any |= g.holders[i].name[0] != 0;
    if (any)
        return;
    r = unlock();
    if (r < 0)
        fprintf(stderr, "wake_unlock: %s\n", strerror(-r));
    idle(true);
}

static int on_gone(sd_bus_track *track, void *user)
{
    (void)track;
    drop(user, "left the bus");
    return 0;
}

static int on_expired(sd_event_source *s, uint64_t usec, void *user)
{
    (void)s, (void)usec;
    drop(user, "did not renew");
    return 0;
}

static int hold(sd_bus_message *m, void *user, sd_bus_error *error)
{
    const char *sender = sd_bus_message_get_sender(m);
    struct holder *h;
    int r;

    (void)user;
    if (!sender || strlen(sender) >= sizeof h->name)
        return sd_bus_error_set_const(error, SD_BUS_ERROR_ACCESS_DENIED, "no sender");
    h = find(sender);
    if (!h) {
        h = find("");
        if (!h)
            return sd_bus_error_set_const(error, SD_BUS_ERROR_LIMITS_EXCEEDED, "too many");
        strcpy(h->name, sender);
        r = sd_bus_track_new(g.bus, &h->track, on_gone, h);
        if (r >= 0)
            r = sd_bus_track_add_name(h->track, sender);
        if (r < 0) {
            drop(h, "cannot be watched");
            return r;
        }
        printf("%s: holds\n", sender);
    }
    h->lease = sd_event_source_disable_unref(h->lease);
    r = sd_event_add_time_relative(g.event, &h->lease, CLOCK_BOOTTIME, g.lease * SEC, SEC, on_expired, h);
    if (r >= 0)
        r = lock();
    if (r < 0) {
        drop(h, "cannot be held for");
        return sd_bus_error_set_errnof(error, -r, "wake_lock: %s", strerror(-r));
    }
    idle(false);
    return sd_bus_reply_method_return(m, "u", g.lease);
}

static int release(sd_bus_message *m, void *user, sd_bus_error *error)
{
    const char *sender = sd_bus_message_get_sender(m);

    (void)user, (void)error;
    if (sender && sender[0])
        drop(find(sender), "released");
    return sd_bus_reply_method_return(m, NULL);
}

static const sd_bus_vtable vtable[] = {
    SD_BUS_VTABLE_START(0),
    /* For the returned seconds; calling it again renews it. */
    SD_BUS_METHOD("Hold", NULL, "u", hold, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Release", NULL, NULL, release, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

static int serve(bool session)
{
    sigset_t mask;
    int r;

    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, NULL);
    r = sd_event_default(&g.event);
    if (r >= 0)
        r = sd_event_add_signal(g.event, NULL, SIGTERM, NULL, NULL);
    if (r >= 0)
        r = sd_event_add_signal(g.event, NULL, SIGINT, NULL, NULL);
    if (r >= 0)
        r = session ? sd_bus_open_user(&g.bus) : sd_bus_open_system(&g.bus);
    if (r >= 0)
        r = sd_bus_set_exit_on_disconnect(g.bus, true);
    if (r >= 0)
        r = sd_bus_attach_event(g.bus, g.event, 0);
    if (r >= 0)
        r = sd_bus_add_object_vtable(g.bus, NULL, PATH, INTERFACE, vtable, NULL);
    if (r >= 0)
        r = sd_bus_request_name(g.bus, NAME, 0);
    if (r >= 0) {
        idle(true);
        r = sd_event_loop(g.event);
    }
    if (g.locked)
        unlock();
    return r;
}

int main(int argc, char **argv)
{
    bool session = false;
    int r;

    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--release")) {
            r = unlock();
            return r < 0;
        }
        /* for tests */
        if (!strcmp(argv[i], "--session"))
            session = true;
        else if (!strcmp(argv[i], "--power") && i + 1 < argc)
            g.power = argv[++i];
        else if (!strcmp(argv[i], "--lease") && i + 1 < argc)
            g.lease = (unsigned)atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: ride-powerd [--release]\n");
            return 2;
        }
    }
    r = serve(session);
    if (r < 0)
        fprintf(stderr, "ride-powerd: %s\n", strerror(-r));
    return r < 0;
}
