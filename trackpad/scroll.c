#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <linux/uinput.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* T2 USB trackpad report, from the t2linux hid-magicmouse patches.
 * Eight bytes of mouse data, 38 bytes of vendor header, 30 per contact. */
enum { HEADER = 46, CONTACT_SIZE = 30, MAX_CONTACTS = 16, SCROLL_STEP = 230 };

static int le16(const unsigned char *p)
{
    return (int16_t)((unsigned)p[0] | (unsigned)p[1] << 8);
}

/* Android may omit device nodes even when the kernel publishes their numbers. */
static int open_device(const char *path, const char *dev_attribute, int flags)
{
    int fd = open(path, flags | O_CLOEXEC);
    if (fd >= 0 || errno != ENOENT)
        return fd;

    FILE *attribute = fopen(dev_attribute, "r");
    if (!attribute)
        return -1;
    unsigned major_number, minor_number;
    int fields = fscanf(attribute, "%u:%u", &major_number, &minor_number);
    fclose(attribute);
    if (fields != 2) {
        errno = EINVAL;
        return -1;
    }

    char directory[] = "/dev/.gbos-trackpad-XXXXXX";
    if (!mkdtemp(directory))
        return -1;
    char node[sizeof(directory) + 8];
    snprintf(node, sizeof(node), "%s/device", directory);
    if (mknod(node, S_IFCHR | 0600, makedev(major_number, minor_number)) == 0)
        fd = open(node, flags | O_CLOEXEC);
    int error = errno;
    unlink(node);
    rmdir(directory);
    errno = error;
    return fd;
}

static int open_trackpad(void)
{
    for (int n = 0; n < 64; ++n) {
        char sys[80], attribute[96], device[40], target[PATH_MAX];
        snprintf(sys, sizeof(sys), "/sys/class/hidraw/hidraw%d", n);
        if (!realpath(sys, target) || !strstr(target, ":1.2/0003:05AC:027B."))
            continue;
        snprintf(device, sizeof(device), "/dev/hidraw%d", n);
        snprintf(attribute, sizeof(attribute), "%s/dev", sys);
        int fd = open_device(device, attribute, O_RDWR);
        if (fd < 0) {
            fprintf(stderr, "Trackpad scroll: %s: %s\n", device, strerror(errno));
            continue;
        }
        struct hidraw_devinfo info = {0};
        if (ioctl(fd, HIDIOCGRAWINFO, &info) == 0 && info.vendor == 0x05ac
            && info.product == 0x027b) {
            fprintf(stderr, "Trackpad scroll: opened %s\n", device);
            return fd;
        }
        fputs("Trackpad scroll: failed to verify HID device identity\n", stderr);
        close(fd);
    }
    return -1;
}

static int open_scroll(void)
{
    int fd = open("/dev/uinput", O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        fd = open_device("/dev/input/uinput", "/sys/class/misc/uinput/dev", O_WRONLY);
    if (fd < 0)
        return -1;
    struct uinput_setup setup = {.id = {BUS_VIRTUAL, 0x05ac, 0x027b, 1}};
    snprintf(setup.name, sizeof(setup.name), "T2 Trackpad Scroll");
    if (ioctl(fd, UI_SET_EVBIT, EV_REL) < 0
        || ioctl(fd, UI_SET_RELBIT, REL_WHEEL) < 0
        || ioctl(fd, UI_SET_RELBIT, REL_X) < 0
        || ioctl(fd, UI_SET_RELBIT, REL_Y) < 0
        || ioctl(fd, UI_SET_EVBIT, EV_KEY) < 0
        || ioctl(fd, UI_SET_KEYBIT, BTN_LEFT) < 0
        || ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int centroid(const unsigned char *report, ssize_t size, int *y)
{
    if (size < HEADER || report[0] != 2 || (size - HEADER) % CONTACT_SIZE)
        return -1;
    unsigned slots = (size - HEADER) / CONTACT_SIZE;
    if (slots > MAX_CONTACTS || report[30] > slots)
        return -1;
    unsigned touches = 0;
    int sum = 0;
    for (unsigned n = 0; n < report[30]; ++n) {
        const unsigned char *finger = report + HEADER + n * CONTACT_SIZE;
        if (le16(finger + 18) != 0) {
            ++touches;
            sum += le16(finger + 6);
        }
    }
    if (touches != 2)
        return 0;
    *y = sum / 2;
    return 1;
}

int main(void)
{
    int trackpad = open_trackpad();
    if (trackpad < 0) {
        fputs("Trackpad scroll: Apple 027b mouse interface unavailable\n", stderr);
        return 1;
    }
    int scroll = open_scroll();
    if (scroll < 0) {
        perror("Trackpad scroll: uinput");
        return 1;
    }
    unsigned char mode[] = {2, 1};
    if (ioctl(trackpad, HIDIOCSFEATURE(sizeof(mode)), mode) < 0) {
        perror("Trackpad scroll: enable multitouch");
        return 1;
    }
    fputs("Trackpad scroll: listening for two-finger reports\n", stderr);
    int has_anchor = 0, anchor = 0, total = 0;
    int logged_reports = 0, logged_contacts = 0, logged_scroll = 0;
    unsigned char report[2048];
    for (;;) {
        ssize_t size = read(trackpad, report, sizeof(report));
        if (size < 0 && errno == EINTR)
            continue;
        if (size <= 0)
            return 1;
        int y;
        int result = centroid(report, size, &y);
        if (logged_reports < 4) {
            fprintf(stderr, "Trackpad scroll: report id=%u size=%zd parsed=%d\n",
                    report[0], size, result >= 0);
            ++logged_reports;
        }
        if (result == 1 && !logged_contacts) {
            fputs("Trackpad scroll: detected two fingers\n", stderr);
            logged_contacts = 1;
        }
        if (result < 0)
            continue;
        if (!result) {
            has_anchor = 0;
            total = 0;
            continue;
        }
        if (has_anchor && y - anchor > -2000 && y - anchor < 2000)
            total += y - anchor;
        anchor = y;
        has_anchor = 1;
        int steps = total / SCROLL_STEP;
        total %= SCROLL_STEP;
        if (steps) {
            const struct input_event events[] = {
                {.type = EV_REL, .code = REL_WHEEL, .value = steps},
                {.type = EV_SYN, .code = SYN_REPORT}
            };
            if (write(scroll, events, sizeof(events)) != sizeof(events)) {
                perror("Trackpad scroll: write wheel event");
                return 1;
            }
            if (!logged_scroll) {
                fputs("Trackpad scroll: sent wheel event\n", stderr);
                logged_scroll = 1;
            }
        }
    }
}
