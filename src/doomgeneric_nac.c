/*
 * doomgeneric_nac.c - PSA NAC (Wave 3/4, ARMv7 Linux 3.10, i.MX6) backend for doomgeneric.
 *
 * Architecture:
 *   - Renders DOOMGENERIC_RESX x DOOMGENERIC_RESY frames to a double-buffered
 *     uncompressed 24-bit BMP in tmpfs (/tmp/nac-doom/frame_0.bmp, frame_1.bmp)
 *     and atomically updates /tmp/nac-doom/state.json for QtQuick 2.0 (DoomApp.qml).
 *   - Reads virtual multi-touch key bitmask from /tmp/nac-doom/keys (written by QML
 *     via XMLHttpRequest PUT) and lifecycle commands (PAUSE/RESUME/STOP) from
 *     /tmp/nac-doom/cmd.
 *   - Optionally reads a plugged-in USB HID gamepad via Linux /dev/input/js0.
 *   - Zero external runtime dependencies: compiles statically with
 *     `zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -static -s`.
 */

#include "doomgeneric.h"
#include "doomkeys.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/joystick.h>
#endif

#ifndef NAC_DOOM_RUN_DIR
#define NAC_DOOM_RUN_DIR "/tmp/nac-doom"
#endif

/* Bitmask layout shared with qml/DoomApp.qml */
enum {
    BTN_UP          = (1u << 0),
    BTN_DOWN        = (1u << 1),
    BTN_LEFT        = (1u << 2),
    BTN_RIGHT       = (1u << 3),
    BTN_STRAFE_L    = (1u << 4),
    BTN_STRAFE_R    = (1u << 5),
    BTN_FIRE        = (1u << 6),
    BTN_USE         = (1u << 7),
    BTN_ENTER       = (1u << 8),
    BTN_ESC         = (1u << 9),
    BTN_MAP         = (1u << 10),
    BTN_RUN         = (1u << 11),
    BTN_WEAPON_NEXT = (1u << 12),
    BTN_YES         = (1u << 13),
};

#define KEYQUEUE_SIZE 64

static unsigned short s_key_queue[KEYQUEUE_SIZE];
static unsigned int s_key_read = 0;
static unsigned int s_key_write = 0;

static uint32_t s_prev_touch_mask = 0;
static uint32_t s_prev_joy_mask = 0;
static uint32_t s_joy_mask = 0;
static int s_joy_fd = -1;
static int s_weapon_slot = 2; /* cycles 1..7 on BTN_WEAPON_NEXT */

static volatile sig_atomic_t s_should_exit = 0;
static int s_paused = 0;
static uint32_t s_frame_seq = 0;
static int s_buf_idx = 0;

static uint8_t *s_bmp_buf = NULL;
static size_t s_bmp_size = 0;
static uint32_t s_start_ms = 0;

static char s_path_frame[2][256];
static char s_path_state[256];
static char s_path_state_tmp[256];
static char s_path_keys[256];
static char s_path_cmd[256];

static void handle_signal(int sig) {
    (void)sig;
    s_should_exit = 1;
}

static uint32_t monotonic_ms(void) {
#ifdef CLOCK_MONOTONIC
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
    }
#endif
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint32_t)((uint64_t)tv.tv_sec * 1000ULL + (uint64_t)tv.tv_usec / 1000ULL);
}

static void enqueue_key(int pressed, unsigned char key) {
    unsigned short entry = (unsigned short)(((pressed ? 1 : 0) << 8) | key);
    unsigned int next = (s_key_write + 1) % KEYQUEUE_SIZE;
    if (next == s_key_read) {
        return; /* queue full */
    }
    s_key_queue[s_key_write] = entry;
    s_key_write = next;
}

static void apply_bitmask_diff(uint32_t old_mask, uint32_t new_mask) {
    static const struct {
        uint32_t bit;
        unsigned char key;
    } kMap[] = {
        { BTN_UP,       KEY_UPARROW },
        { BTN_DOWN,     KEY_DOWNARROW },
        { BTN_LEFT,     KEY_LEFTARROW },
        { BTN_RIGHT,    KEY_RIGHTARROW },
        { BTN_STRAFE_L, KEY_STRAFE_L },
        { BTN_STRAFE_R, KEY_STRAFE_R },
        { BTN_FIRE,     KEY_FIRE },
        { BTN_USE,      KEY_USE },
        { BTN_ENTER,    KEY_ENTER },
        { BTN_ESC,      KEY_ESCAPE },
        { BTN_MAP,      KEY_TAB },
        { BTN_RUN,      KEY_RSHIFT },
        { BTN_YES,      'y' },
    };

    uint32_t changed = old_mask ^ new_mask;
    if (!changed) return;

    for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i) {
        if (changed & kMap[i].bit) {
            int pressed = (new_mask & kMap[i].bit) ? 1 : 0;
            enqueue_key(pressed, kMap[i].key);
        }
    }

    if (changed & BTN_WEAPON_NEXT) {
        int pressed = (new_mask & BTN_WEAPON_NEXT) ? 1 : 0;
        if (pressed) {
            s_weapon_slot++;
            if (s_weapon_slot > 7) s_weapon_slot = 1;
        }
        enqueue_key(pressed, (unsigned char)('0' + s_weapon_slot));
    }
}

static void poll_touch_keys(void) {
    int fd = open(s_path_keys, O_RDONLY);
    if (fd < 0) return;

    char buf[32];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return;

    buf[n] = '\0';
    uint32_t mask = (uint32_t)strtoul(buf, NULL, 0);
    if (mask != s_prev_touch_mask) {
        apply_bitmask_diff(s_prev_touch_mask, mask);
        s_prev_touch_mask = mask;
    }
}

static void poll_command_file(void) {
    int fd = open(s_path_cmd, O_RDONLY);
    if (fd < 0) return;

    char buf[64];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return;

    buf[n] = '\0';
    if (strncmp(buf, "STOP", 4) == 0) {
        s_should_exit = 1;
    } else if (strncmp(buf, "PAUSE", 5) == 0) {
        s_paused = 1;
    } else if (strncmp(buf, "RESUME", 6) == 0) {
        s_paused = 0;
    }
}

static void poll_usb_gamepad(void) {
#ifdef __linux__
    if (s_joy_fd < 0) {
        /* Try opening /dev/input/js0 occasionally without spamming syscalls */
        if ((s_frame_seq % 70) == 0) {
            s_joy_fd = open("/dev/input/js0", O_RDONLY | O_NONBLOCK);
        }
        return;
    }

    struct js_event ev;
    while (read(s_joy_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
        uint8_t type = ev.type & ~JS_EVENT_INIT;
        if (type == JS_EVENT_AXIS) {
            if (ev.number == 0) { /* Left/Right */
                s_joy_mask &= ~(BTN_LEFT | BTN_RIGHT);
                if (ev.value < -12000) s_joy_mask |= BTN_LEFT;
                else if (ev.value > 12000) s_joy_mask |= BTN_RIGHT;
            } else if (ev.number == 1) { /* Up/Down */
                s_joy_mask &= ~(BTN_UP | BTN_DOWN);
                if (ev.value < -12000) s_joy_mask |= BTN_UP;
                else if (ev.value > 12000) s_joy_mask |= BTN_DOWN;
            }
        } else if (type == JS_EVENT_BUTTON) {
            uint32_t bit = 0;
            switch (ev.number) {
                case 0: bit = BTN_USE; break;         /* A / Cross */
                case 1: bit = BTN_FIRE; break;        /* B / Circle */
                case 2: bit = BTN_RUN; break;         /* X / Square */
                case 3: bit = BTN_WEAPON_NEXT; break; /* Y / Triangle */
                case 4: bit = BTN_STRAFE_L; break;    /* LB / L1 */
                case 5: bit = BTN_STRAFE_R; break;    /* RB / R1 */
                case 6: bit = BTN_MAP; break;         /* Back / Select */
                case 7: bit = BTN_ESC; break;         /* Start */
                default: break;
            }
            if (bit) {
                if (ev.value) s_joy_mask |= bit;
                else s_joy_mask &= ~bit;
            }
        }
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
        close(s_joy_fd);
        s_joy_fd = -1;
        s_joy_mask = 0;
    }
    if (s_joy_mask != s_prev_joy_mask) {
        apply_bitmask_diff(s_prev_joy_mask, s_joy_mask);
        s_prev_joy_mask = s_joy_mask;
    }
#endif
}

static void write_state_json(int active_buf) {
    int fd = open(s_path_state_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;

    char json[256];
    int len = snprintf(
        json, sizeof(json),
        "{\"running\":true,\"paused\":%s,\"frame\":%u,\"buf\":%d,\"width\":%d,\"height\":%d}\n",
        s_paused ? "true" : "false",
        s_frame_seq,
        active_buf,
        DOOMGENERIC_RESX,
        DOOMGENERIC_RESY
    );
    if (len > 0) {
        (void)write(fd, json, (size_t)len);
    }
    close(fd);
    (void)rename(s_path_state_tmp, s_path_state);
}

static void init_bmp_header(uint8_t *hdr, int w, int h, size_t file_size) {
    memset(hdr, 0, 54);
    /* BITMAPFILEHEADER (14 bytes) */
    hdr[0] = 'B';
    hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFF);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFF);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFF);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFF);
    hdr[10] = 54; /* pixel data offset */

    /* BITMAPINFOHEADER (40 bytes) */
    hdr[14] = 40;
    hdr[18] = (uint8_t)(w & 0xFF);
    hdr[19] = (uint8_t)((w >> 8) & 0xFF);
    hdr[20] = (uint8_t)((w >> 16) & 0xFF);
    hdr[21] = (uint8_t)((w >> 24) & 0xFF);
    /* Negative height = top-down BMP, avoids vertical flip loop */
    int32_t neg_h = -h;
    hdr[22] = (uint8_t)(neg_h & 0xFF);
    hdr[23] = (uint8_t)((neg_h >> 8) & 0xFF);
    hdr[24] = (uint8_t)((neg_h >> 16) & 0xFF);
    hdr[25] = (uint8_t)((neg_h >> 24) & 0xFF);
    hdr[26] = 1;  /* planes */
    hdr[28] = 24; /* 24-bit BGR */
}

void DG_Init(void) {
    const char *run_dir = getenv("NAC_DOOM_RUN_DIR");
    if (!run_dir || !run_dir[0]) run_dir = NAC_DOOM_RUN_DIR;

    (void)mkdir(run_dir, 0777);
    snprintf(s_path_frame[0], sizeof(s_path_frame[0]), "%s/frame_0.bmp", run_dir);
    snprintf(s_path_frame[1], sizeof(s_path_frame[1]), "%s/frame_1.bmp", run_dir);
    snprintf(s_path_state, sizeof(s_path_state), "%s/state.json", run_dir);
    snprintf(s_path_state_tmp, sizeof(s_path_state_tmp), "%s/state.json.tmp", run_dir);
    snprintf(s_path_keys, sizeof(s_path_keys), "%s/keys", run_dir);
    snprintf(s_path_cmd, sizeof(s_path_cmd), "%s/cmd", run_dir);

    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    size_t row_stride = ((size_t)DOOMGENERIC_RESX * 3 + 3) & ~3ULL;
    s_bmp_size = 54 + row_stride * (size_t)DOOMGENERIC_RESY;
    s_bmp_buf = (uint8_t *)malloc(s_bmp_size);
    if (!s_bmp_buf) {
        fprintf(stderr, "nac-doom: failed to allocate BMP buffer (%zu bytes)\n", s_bmp_size);
        exit(1);
    }
    init_bmp_header(s_bmp_buf, DOOMGENERIC_RESX, DOOMGENERIC_RESY, s_bmp_size);
    s_start_ms = monotonic_ms();
}

void DG_DrawFrame(void) {
    poll_command_file();
    if (s_should_exit) {
        unlink(s_path_frame[0]);
        unlink(s_path_frame[1]);
        exit(0);
    }

    /* While hidden (e.g., reverse camera) or vehicle moving, sleep at ~0% CPU */
    while (s_paused && !s_should_exit) {
        write_state_json(s_buf_idx);
        DG_SleepMs(100);
        poll_command_file();
    }
    if (s_should_exit) exit(0);

    poll_touch_keys();
    poll_usb_gamepad();

    size_t row_stride = ((size_t)DOOMGENERIC_RESX * 3 + 3) & ~3ULL;
    uint8_t *dst_base = s_bmp_buf + 54;

    /* DG_ScreenBuffer is 0x00RRGGBB (32-bit); pack into 24-bit BGR for BMP */
    for (int y = 0; y < DOOMGENERIC_RESY; ++y) {
        const uint32_t *src = &DG_ScreenBuffer[y * DOOMGENERIC_RESX];
        uint8_t *dst = dst_base + (size_t)y * row_stride;
        for (int x = 0; x < DOOMGENERIC_RESX; ++x) {
            uint32_t px = src[x];
            dst[0] = (uint8_t)(px & 0xFF);         /* B */
            dst[1] = (uint8_t)((px >> 8) & 0xFF);  /* G */
            dst[2] = (uint8_t)((px >> 16) & 0xFF); /* R */
            dst += 3;
        }
    }

    int next_buf = s_buf_idx ^ 1;
    int fd = open(s_path_frame[next_buf], O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        (void)write(fd, s_bmp_buf, s_bmp_size);
        close(fd);
        s_buf_idx = next_buf;
        s_frame_seq++;
        write_state_json(s_buf_idx);
    }
}

void DG_SleepMs(uint32_t ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

uint32_t DG_GetTicksMs(void) {
    return monotonic_ms() - s_start_ms;
}

int DG_GetKey(int *pressed, unsigned char *doomKey) {
    if (s_key_read == s_key_write) {
        return 0;
    }
    unsigned short entry = s_key_queue[s_key_read];
    s_key_read = (s_key_read + 1) % KEYQUEUE_SIZE;
    *pressed = (entry >> 8) & 1;
    *doomKey = (unsigned char)(entry & 0xFF);
    return 1;
}

void DG_SetWindowTitle(const char *title) {
    (void)title;
}

int main(int argc, char **argv) {
    doomgeneric_Create(argc, argv);
    while (!s_should_exit) {
        doomgeneric_Tick();
    }
    return 0;
}
