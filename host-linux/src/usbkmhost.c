/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

/* usbkmhost - host program for a Linux PC that is wired to a SLAVE board.
 * Shows whether PC A controls this PC, asks for control to go back to
 * PC A, and can put the SLAVE into its bootloader. */

#include "hotkey.h"
#include "slave.h"
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define POLL_SLAVE_MS      300
#define CHECK_MASTER_MS    2000
#define REOPEN_FAIL_MS     2000
#define REOPEN_LOST_MS     1000
#define RETURN_CHECK_MS    800
#define MIN_PCA_VERSION    0x0101

static volatile sig_atomic_t g_quit;
static volatile sig_atomic_t g_back_req;

/* ------------------------------------------------------------ small utils */

static void fw_text(unsigned v, char *out, size_t cap)
{
    snprintf(out, cap, "%u.%02u", (v >> 8) & 0xFFu, v & 0xFFu);
}

static void sleep_ms(unsigned ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };

    nanosleep(&ts, NULL);
}

static void usage(void)
{
    printf("usbkmhost %s - host for a Linux SLAVE PC (USB keyboard/mouse sharer)\n"
           "  usbkmhost                run the daemon in the foreground\n"
           "  usbkmhost --autostart    run the daemon quietly (for session autostart)\n"
           "  usbkmhost status         show the SLAVE state\n"
           "  usbkmhost pca            give control back to PC A\n"
           "  usbkmhost bootloader     put the SLAVE into its USB bootloader\n"
           "  usbkmhost stop           stop the running daemon\n"
           "  usbkmhost -h | --help    this text\n"
           "settings: ~/.config/usbkmhost/usbkmhost.ini  Hotkey=Ctrl+Alt+F12  Notify=1\n",
           USBKMHOST_VERSION);
}

/* Lock file path inside the config directory. */
static void lock_path(char *out, size_t cap)
{
    char dir[400];

    km_config_dir(dir, sizeof dir);
    snprintf(out, cap, "%s/usbkmhost.lock", dir);
}

static void mkdir_p(const char *path)
{
    char tmp[512];
    char *p;

    snprintf(tmp, sizeof tmp, "%s", path);
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

/* ------------------------------------------------------ "back to PC A" */

/* Reports a failure either on stderr (interactive) or as a notification.
 * Returns 0 if the request was sent, 1 otherwise. */
static int back_to_pca(struct sb_dev *s, int interactive, int notify_on)
{
    struct sb_status st;
    const char *msg = NULL;

    if (sb_read_state(s, &st) < 0)
        msg = "SLAVE 보드가 이 PC에 연결되어 있지 않습니다.";
    else if (st.version < MIN_PCA_VERSION)
        msg = "SLAVE 펌웨어 1.01 이상이 필요합니다.";
    else if (!(st.flags & S_MASTER_SEEN))
        msg = "SLAVE와 MASTER의 연결이 끊겨 있습니다.";
    else if (!st.selected)
        msg = "이 PC는 지금 PC A의 제어를 받고 있지 않습니다.";

    if (msg) {
        if (interactive)
            fprintf(stderr, "%s\n", msg);
        else
            km_notify(notify_on, "PC A로 돌아가기", msg);
        return 1;
    }

    km_log("back to PC A requested");
    if (sb_send_command(s, SLAVE_CMD_BACK_PCA, 'P', 'A') == 0)
        return 0;
    if (!interactive)
        km_notify(notify_on, "PC A로 돌아가기", "SLAVE에 요청을 보내지 못했습니다.");
    else
        fprintf(stderr, "SLAVE에 요청을 보내지 못했습니다: %s\n", strerror(errno));
    return 1;
}

/* ------------------------------------------------------- one-shot modes */

/* Open the SLAVE for a one-shot command; prints the error and returns the
 * exit code 2 when it cannot be used, 0 when s is ready. */
static int open_or_report(struct sb_dev *s)
{
    int r = sb_open(s);

    if (r == SLAVE_OPEN_OK)
        return 0;
    if (r == SLAVE_OPEN_NOACCESS)
        fprintf(stderr, "SLAVE found but no access to /dev/hidraw* "
                        "(install the udev rule: sudo ./install.sh)\n");
    else
        fprintf(stderr, "no SLAVE board (USB " UKM_VID_TEXT ":" UKM_PID_SLAVE_TEXT ") on this PC\n");
    return 2;
}

static int op_status(void)
{
    struct sb_dev s;
    struct sb_status st;
    char fw[16];
    const char *state;

    sb_init(&s);
    if (open_or_report(&s))
        return 2;
    if (sb_read_state(&s, &st) < 0) {
        fprintf(stderr, "feature report read failed: %s\n", strerror(errno));
        sb_close(&s);
        return 1;
    }
    fw_text(st.version, fw, sizeof fw);

    if (!(st.flags & S_MASTER_SEEN))
        state = "MASTER 연결 끊김";
    else if (st.selected)
        state = "PC A가 제어 중";
    else
        state = "이 PC 사용 중";

    printf("device    : %s\n", s.path);
    printf("SLAVE fw  : %s\n", fw);
    printf("flags     : 0x%02X (usb %s%s, MASTER link %s)\n", st.flags,
           (st.flags & S_ENUMERATED) ? "configured" : "not configured",
           (st.flags & S_SUSPENDED) ? ", suspended" : "",
           (st.flags & S_MASTER_SEEN) ? "up" : "down");
    printf("PC LEDs   : 0x%02X\n"
           "target    : %s\n"
           "state     : %s\n",
           st.leds, st.selected ? "yes (PC A controls this PC)" : "no", state);
    sb_close(&s);
    return 0;
}

static int op_pca(void)
{
    struct sb_dev s;
    struct sb_status st;
    int rc;

    sb_init(&s);
    if (open_or_report(&s))
        return 2;
    if (back_to_pca(&s, 1, 0)) {
        sb_close(&s);
        return 1;
    }
    sleep_ms(RETURN_CHECK_MS);
    rc = 0;
    if (sb_read_state(&s, &st) < 0) {
        fprintf(stderr, "feature report read failed: %s\n", strerror(errno));
        rc = 1;
    } else if (st.selected) {
        fprintf(stderr, "MASTER did not switch "
                        "(MASTER fw 2.01 or newer needed)\n");
        rc = 1;
    } else {
        printf("control returned to PC A\n");
    }
    sb_close(&s);
    return rc;
}

static int op_bootloader(void)
{
    struct sb_dev s;
    int rc = 0;

    sb_init(&s);
    if (open_or_report(&s))
        return 2;
    if (sb_send_command(&s, SLAVE_CMD_BOOT, 'B', 'L') < 0) {
        fprintf(stderr, "failed: %s\n", strerror(errno));
        rc = 1;
    } else {
        printf("SLAVE is entering its USB bootloader "
               "(list DFU devices with: dfu-util -l)\n");
    }
    sb_close(&s);
    return rc;
}

static int op_stop(void)
{
    char path[512], txt[32];
    int fd;
    long pid = 0;
    ssize_t n;

    lock_path(path, sizeof path);
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        n = read(fd, txt, sizeof txt - 1);
        if (n > 0) {
            txt[n] = '\0';
            pid = strtol(txt, NULL, 10);
        }
    }
    if (fd < 0 || pid <= 0 || flock(fd, LOCK_EX | LOCK_NB) == 0) {
        if (fd >= 0)
            close(fd); /* also drops a lock we just took */
        printf("usbkmhost is not running\n");
        return 1;
    }
    close(fd);
    if (kill((pid_t)pid, SIGTERM) == 0) {
        printf("stopped (pid %ld)\n", pid);
        return 0;
    }
    printf("usbkmhost is not running\n");
    return 1;
}

/* ---------------------------------------------------------------- daemon */

static void on_stop(int sig)
{
    (void)sig;
    g_quit = 1;
}

static void on_usr1(int sig)
{
    (void)sig;
    g_back_req = 1;
}

static void install_signals(void)
{
    static const int stop_signals[] = { SIGINT, SIGTERM, SIGHUP };
    struct sigaction act;
    size_t k;

    memset(&act, 0, sizeof act);
    sigemptyset(&act.sa_mask);      /* no SA_RESTART: a signal must interrupt poll() */
    act.sa_handler = on_stop;
    for (k = 0; k < sizeof stop_signals / sizeof stop_signals[0]; k++)
        sigaction(stop_signals[k], &act, NULL);
    act.sa_handler = on_usr1;
    sigaction(SIGUSR1, &act, NULL);
    signal(SIGCHLD, SIG_IGN);       /* notify-send children are never waited for */
}

/* Take the single-instance lock. Returns the fd (kept for the process
 * lifetime) or -1 if another daemon holds it. */
static int take_lock(const char *dir)
{
    char lockfile[512], pidline[24];
    int fd, n;

    mkdir_p(dir);
    snprintf(lockfile, sizeof lockfile, "%s/usbkmhost.lock", dir);
    fd = open(lockfile, O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (fd == -1)
        return -1;
    if (flock(fd, LOCK_NB | LOCK_EX) == -1) {
        close(fd);              /* another daemon holds the lock */
        return -1;
    }
    n = snprintf(pidline, sizeof pidline, "%ld\n", (long)getpid());
    if (ftruncate(fd, 0) == 0 && write(fd, pidline, (size_t)n) < 0)
        km_log("cannot write pid: %s", strerror(errno));
    return fd;
}

static int daemon_main(int quiet)
{
    char dir[400], ini[512];
    struct km_config cfg;
    struct hk_combo hk = { 0, 0 };
    struct sb_dev sl;
    struct sb_status st;
    int lock_fd;
    int have_hotkey = 0;

    /* daemon state */
    int present = 0;          /* SLAVE read works */
    int link_state = -1;      /* -1 unknown, 0 down, 1 up */
    int selected_prev = 0;
    int master_prev = 0;
    int noaccess_logged = 0;
    uint64_t now, due_poll, due_open, due_master, due_rescan, ret_check;

    km_config_dir(dir, sizeof dir);
    lock_fd = take_lock(dir);
    if (lock_fd < 0) {
        if (!quiet)
            fprintf(stderr, "usbkmhost is already running\n");
        return quiet ? 0 : 1;
    }
    km_log_open(dir, !quiet);

    snprintf(ini, sizeof ini, "%s/usbkmhost.ini", dir);
    km_config_load(ini, &cfg);
    km_log("start usbkmhost %s (Linux, SLAVE PC role), config %s",
           USBKMHOST_VERSION, ini);

    if (cfg.hotkey[0]) {
        if (hk_parse_spec(cfg.hotkey, &hk) == 0) {
            have_hotkey = 1;
            hk_arm(&hk);
            km_log("hotkey %s", cfg.hotkey);
        } else {
            km_log("hotkey '%s' invalid - disabled", cfg.hotkey);
            km_notify(cfg.notify, "UsbKmHost",
                      "단축키 형식이 잘못되었습니다 (usbkmhost.ini Hotkey=).");
        }
    }

    install_signals();
    sb_init(&sl);
    memset(&st, 0, sizeof st);

    now = km_now_ms();
    due_poll = due_open = due_master = due_rescan = now;
    ret_check = 0;

    while (!g_quit) {
        struct pollfd pfds[HK_MAX_KEYBOARDS];
        int nfds = 0, fired = 0, timeout;

        now = km_now_ms();

        if (have_hotkey && now >= due_rescan) {
            hk_rescan();
            due_rescan = now + HK_RESCAN_MS;
        }

        if (now >= due_master) {
            int m = sb_master_attached();

            due_master = now + CHECK_MASTER_MS;
            if (m && !master_prev) {
                km_log("MASTER is plugged into this PC: the PC A role is "
                       "only in the Windows UsbKmHost");
                km_notify(cfg.notify, "UsbKmHost",
                          "MASTER가 이 PC에 연결되어 있습니다. "
                          "PC A 역할은 Windows UsbKmHost만 지원합니다.");
            }
            master_prev = m;
        }

        if (now >= due_poll) {
            int was_present = present;

            due_poll = now + POLL_SLAVE_MS;
            if (!sb_is_open(&sl) && now >= due_open) {
                int r = sb_open(&sl);

                if (r == SLAVE_OPEN_OK) {
                    km_log("SLAVE opened (%s)", sl.path);
                    noaccess_logged = 0;
                } else {
                    due_open = now + REOPEN_FAIL_MS;
                    if (r == SLAVE_OPEN_NOACCESS && !noaccess_logged) {
                        noaccess_logged = 1;
                        km_log("SLAVE found but /dev/hidraw* not accessible - "
                               "install the udev rule (sudo ./install.sh)");
                        km_notify(cfg.notify, "UsbKmHost",
                                  "SLAVE 장치에 접근할 수 없습니다. "
                                  "sudo ./install.sh 로 udev 규칙을 설치하세요.");
                    }
                }
            }

            present = 0;
            if (sb_is_open(&sl)) {
                if (sb_read_state(&sl, &st) == 0) {
                    present = 1;
                } else {
                    sb_close(&sl);
                    km_log("SLAVE lost");
                    due_open = now + REOPEN_LOST_MS;
                }
            }

            if (present) {
                int up = (st.flags & S_MASTER_SEEN) != 0;
                char fw[16];

                if (!was_present) {
                    fw_text(st.version, fw, sizeof fw);
                    km_log("SLAVE fw %s, flags 0x%02X", fw, st.flags);
                }
                if (up != link_state) {
                    link_state = up;
                    km_log(up ? "MASTER link up" : "MASTER link down");
                    if (!up)
                        km_notify(cfg.notify, "UsbKmHost",
                                  "SLAVE와 MASTER의 연결이 끊겼습니다.");
                }
                if (ret_check && now >= ret_check) {
                    ret_check = 0;
                    if (st.selected) {
                        km_log("back to PC A: MASTER did not switch");
                        km_notify(cfg.notify, "PC A로 돌아가지 못함",
                                  "MASTER가 요청을 처리하지 않았습니다. "
                                  "MASTER 펌웨어 2.01 이상이 필요합니다.");
                    }
                }
                if (st.selected != selected_prev) {
                    selected_prev = st.selected;
                    if (st.selected) {
                        km_log("PC A controls this PC");
                        km_notify(cfg.notify, "UsbKmHost",
                                  "PC A가 이 PC를 제어합니다.");
                    } else {
                        km_log("this PC is local");
                        km_notify(cfg.notify, "UsbKmHost",
                                  "이 PC의 입력으로 돌아왔습니다.");
                    }
                }
            } else {
                /* Absent: "selected" falls back to 0, which is a change when
                 * PC A had control (spec 09 section 5.2 step 3). The link
                 * state keeps its last value, so a re-plug with an unchanged
                 * link neither logs nor notifies again. */
                if (selected_prev) {
                    selected_prev = 0;
                    km_log("this PC is local");
                    km_notify(cfg.notify, "UsbKmHost",
                              "이 PC의 입력으로 돌아왔습니다.");
                }
                ret_check = 0;
            }
        }

        if (g_back_req) {
            g_back_req = 0;
            if (back_to_pca(&sl, 0, cfg.notify) == 0)
                ret_check = km_now_ms() + RETURN_CHECK_MS;
        }

        if (have_hotkey)
            nfds = hk_poll_fill(pfds);
        now = km_now_ms();
        timeout = due_poll > now ? (int)(due_poll - now) : 0;
        if (poll(pfds, (nfds_t)nfds, timeout) > 0 && nfds > 0)
            fired = hk_poll_handle(pfds, nfds);

        while (fired-- > 0) {
            km_log("hotkey pressed");
            if (back_to_pca(&sl, 0, cfg.notify) == 0)
                ret_check = km_now_ms() + RETURN_CHECK_MS;
        }
    }

    km_log("exit");
    sb_close(&sl);
    km_log_close();
    close(lock_fd);
    return 0;
}

/* ------------------------------------------------------------------ main */

static int op_daemon_quiet(void)
{
    return daemon_main(1);
}

static int op_help(void)
{
    usage();
    return 0;
}

static const struct {
    const char *word;
    int (*run)(void);
} k_ops[] = {
    { "--autostart", op_daemon_quiet }, { "/autostart", op_daemon_quiet },
    { "status", op_status },            { "pca", op_pca },
    { "bootloader", op_bootloader },    { "stop", op_stop },
    { "-h", op_help },                  { "--help", op_help },
};

int main(int argc, char **argv)
{
    size_t k;

    if (argc < 2)
        return daemon_main(0);            /* no argument: foreground daemon */
    for (k = 0; k < sizeof k_ops / sizeof k_ops[0]; k++)
        if (strcmp(argv[1], k_ops[k].word) == 0)
            return k_ops[k].run();
    usage();                              /* unknown (or empty) argument */
    return 1;
}
