#define _DEFAULT_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <time.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static uint32_t gradient(unsigned position, unsigned span)
{
    static const unsigned stops[][3] = {
        {44, 98, 210}, {101, 66, 194}, {172, 52, 148},
        {203, 89, 80}, {168, 146, 49}, {36, 145, 109}
    };
    unsigned distance = 5 * position * 256 / (span > 1 ? span - 1 : 1);
    unsigned section = distance < 1280 ? distance / 256 : 4;
    unsigned fraction = distance - section * 256;
    uint32_t pixel = 0;
    for (unsigned channel = 0; channel < 3; ++channel) {
        unsigned value = (stops[section][channel] * (256 - fraction)
                          + stops[section + 1][channel] * fraction) / 256;
        pixel = (pixel << 8) | value;
    }
    return pixel;
}

static int open_touchbar(void)
{
    for (unsigned card = 0; card < 32; ++card) {
        char path[40];
        snprintf(path, sizeof(path), "/dev/dri/card%u", card);
        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        drmVersionPtr version = drmGetVersion(fd);
        int match = version && version->name && strcmp(version->name, "appletbdrm") == 0;
        if (version)
            drmFreeVersion(version);
        if (match)
            return fd;
        close(fd);
    }
    return -1;
}

static uint32_t color(const char *mode, unsigned level, unsigned phase,
                      unsigned position, unsigned span)
{
    if (strcmp(mode, "charging") == 0)
        {
        uint32_t rainbow = gradient(position, span);
        return position * 100 < span * level ? rainbow : (rainbow >> 2) & 0x3f3f3f;
    }
    if (strcmp(mode, "gemini") == 0) {
        unsigned red = 56 + 90 * position / span;
        unsigned green = 105 - 50 * position / span;
        return red << 16 | green << 8 | 210;
    }
    if (strcmp(mode, "notification") == 0) {
        unsigned step = phase <= 10 ? phase : 20 - phase;
        return (35 + 9 * step) << 16 | (57 + 13 * step) << 8 | (108 + 14 * step);
    }
    return gradient(position, span);
}

static int open_fn_keyboard(void)
{
    for (unsigned n = 0; n < 64; ++n) {
        char path[40];
        snprintf(path, sizeof(path), "/dev/input/event%u", n);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;
        struct input_id id;
        unsigned char keys[KEY_MAX / 8 + 1] = {0};
        if (ioctl(fd, EVIOCGID, &id) == 0 && id.vendor == 0x05ac && id.product == 0x027b
            && ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) >= 0
            && (keys[KEY_FN / 8] & (1 << (KEY_FN % 8))))
            return fd;
        close(fd);
    }
    return -1;
}

static int fn_held(int fd)
{
    unsigned char keys[KEY_MAX / 8 + 1] = {0};
    return fd >= 0 && ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) >= 0
        && (keys[KEY_FN / 8] & (1 << (KEY_FN % 8)));
}

static uint32_t function_key(unsigned position, unsigned cross, unsigned span, unsigned depth)
{
    static const uint8_t glyphs[][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7},
        {5,5,7,1,1}, {7,4,7,1,7}, {7,4,7,5,7}, {7,1,2,2,2},
        {7,5,7,5,7}, {7,5,7,1,7}, {7,4,6,4,4}
    };
    unsigned key = position * 12 / span + 1;
    unsigned left = (key - 1) * span / 12;
    unsigned right = key * span / 12;
    unsigned width = right - left;
    unsigned local = position - left;
    unsigned count = key < 10 ? 2 : 3;
    unsigned scale = depth / 8;
    if (width / (4 * count + 2) < scale)
        scale = width / (4 * count + 2);
    if (!scale || local < 2 || local + 2 >= width)
        return 0x0e1018;
    unsigned x = (width - (4 * count - 1) * scale) / 2;
    unsigned top = (depth - 5 * scale) / 2;
    if (local >= x && cross >= top && cross < top + 5 * scale) {
        unsigned column = (local - x) / scale;
        unsigned index = column / 4;
        unsigned bit = column % 4;
        if (index < count && bit < 3) {
            unsigned symbol = index == 0 ? 10 : (count == 3 && index == 1 ? 1 : key % 10);
            if (glyphs[symbol][(cross - top) / scale] & (4 >> bit))
                return 0xdce8ff;
        }
    }
    return 0x202947;
}

static void draw(const struct drm_mode_create_dumb *buffer, void *pixels,
                 const char *mode, unsigned level, unsigned phase)
{
    unsigned wide = buffer->width >= buffer->height;
    unsigned span = wide ? buffer->width : buffer->height;
    for (unsigned y = 0; y < buffer->height; ++y) {
        uint32_t *row = (uint32_t *)((char *)pixels + y * buffer->pitch);
        for (unsigned x = 0; x < buffer->width; ++x)
            row[x] = strcmp(mode, "function") == 0
                ? function_key(wide ? x : y, wide ? y : buffer->width - 1 - x,
                               span, wide ? buffer->height : buffer->width)
                : color(mode, level, phase, wide ? x : y, span);
    }
}

int main(int argc, char **argv)
{
    int fd = -1;
    for (unsigned second = 0; second < 15 && fd < 0; ++second) {
        fd = open_touchbar();
        if (fd < 0)
            sleep(1);
    }
    if (fd < 0) {
        fputs("Glowbar: Touch Bar DRM device unavailable\n", stderr);
        return 1;
    }
    drmModeRes *resources = drmModeGetResources(fd);
    if (!resources || resources->count_connectors != 1 || resources->count_crtcs != 1) {
        fputs("Glowbar: unexpected Touch Bar display topology\n", stderr);
        return 1;
    }
    uint32_t id = resources->connectors[0];
    drmModeConnector *connector = drmModeGetConnector(fd, id);
    if (!connector || connector->count_modes < 1) {
        fputs("Glowbar: no Touch Bar display mode\n", stderr);
        return 1;
    }
    drmModeModeInfo *mode = &connector->modes[0];
    struct drm_mode_create_dumb buffer = {
        .width = mode->hdisplay, .height = mode->vdisplay, .bpp = 32
    };
    if (!buffer.width || !buffer.height || buffer.width > 4096 || buffer.height > 4096)
        return 1;
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &buffer) < 0) {
        perror("Glowbar: create buffer");
        return 1;
    }
    struct drm_mode_map_dumb mapping = {.handle = buffer.handle};
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &mapping) < 0) {
        perror("Glowbar: map buffer");
        return 1;
    }
    void *pixels = mmap(NULL, buffer.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, mapping.offset);
    if (pixels == MAP_FAILED) {
        perror("Glowbar: mmap");
        return 1;
    }
    draw(&buffer, pixels, "idle", 0, 0);
    uint32_t fb;
    if (drmModeAddFB(fd, buffer.width, buffer.height, 24, 32, buffer.pitch, buffer.handle, &fb)
        || drmModeSetCrtc(fd, resources->crtcs[0], fb, 0, 0, &id, 1, mode)) {
        perror("Glowbar: set display mode");
        return 1;
    }
    fprintf(stderr, "Glowbar: active (%ux%u)\n", buffer.width, buffer.height);
    drmModeFreeConnector(connector);
    drmModeFreeResources(resources);
    int keyboard = open_fn_keyboard();
    if (keyboard < 0)
        fputs("Glowbar: Apple Fn input device unavailable\n", stderr);
    char last_mode[16] = "";
    unsigned last_level = 0;
    unsigned last_phase = 0;
    for (;;) {
        char mode[16] = "idle";
        unsigned level = 0;
        if (argc > 1) {
            FILE *state = fopen(argv[1], "r");
            if (state) {
                if (fscanf(state, "%15s %u", mode, &level) != 2 || level > 100) {
                    strcpy(mode, "idle");
                    level = 0;
                }
                fclose(state);
            }
        }
        if (fn_held(keyboard))
            strcpy(mode, "function");
        unsigned phase = 0;
        if (strcmp(mode, "notification") == 0) {
            struct timespec now;
            if (clock_gettime(CLOCK_MONOTONIC, &now) == 0)
                phase = (now.tv_sec % 2) * 10 + now.tv_nsec / 100000000;
        }
        if (strcmp(mode, last_mode) || level != last_level || phase != last_phase) {
            draw(&buffer, pixels, mode, level, phase);
            if (drmModeDirtyFB(fd, fb, NULL, 0)) {
                perror("Glowbar: update display");
                return 1;
            }
            strcpy(last_mode, mode);
            last_level = level;
            last_phase = phase;
        }
        usleep(100000);
    }
}
