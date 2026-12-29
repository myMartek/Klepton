// Lends the player's own Steam login to a Steam game on the headset.
//
// A game from Steam proves who is playing with an auth session ticket, and only a
// Steam client can issue one. There is none on a Vision Pro (kl_steamapi.h), but
// there is one on the player's Mac. This helper asks it, through Valve's own
// library, for a ticket for a game the account owns, and copies it into the
// game's app over the paired-device link (devicectl). Nothing listens on the
// network. The ticket is a credential: it is never printed, it lies on the Mac
// only in a file of the user's own while it is being copied, and every ticket is
// cancelled when the helper ends.
//
// Built and started by tools/steam_ticket_relay.sh.
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

enum { REFRESH_S = 60, KEEP = 12, TICKET_MAX = 4096, CB_TICKET_RESPONSE = 163 };
#define DEST_TICKET "Documents/android-files/klepton-steam-ticket.txt"
#define DEST_AVATAR "Documents/android-files/klepton-steam-avatar.bin"

#pragma pack(push, 4)
typedef struct { int32_t user, id; uint8_t *param; int32_t size; } cb_msg;
#pragma pack(pop)

static volatile sig_atomic_t g_stop;
static void on_signal(int s) { (void)s; g_stop = 1; }

static void *g_lib;
static void *need(const char *n) {
    void *p = dlsym(g_lib, n);
    if (!p) { fprintf(stderr, "Steam's library has no %s\n", n); exit(1); }
    return p;
}

// Copies the file into the app and removes it here.
static int copy_to_app(const char *dev, const char *bundle, char *path, FILE *f, char *dest) {
    int ok = fclose(f) == 0;
    char *argv[] = {"xcrun", "devicectl", "device", "copy", "to", "--device", (char *)dev,
                    "--domain-type", "appDataContainer", "--domain-identifier", (char *)bundle,
                    "--source", path, "--destination", dest, "--timeout", "30", "--quiet", NULL};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    // A group of its own: Ctrl-C must not cut off the copy that takes the ticket away.
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
    pid_t pid;
    int st = -1;
    if (ok && posix_spawn(&pid, "/usr/bin/xcrun", &fa, &at, argv, environ) == 0)
        while (waitpid(pid, &st, 0) < 0) { }
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    unlink(path);
    return ok && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

// The ticket and whose it is. len 0 takes the ticket away again.
static int push(const char *dev, const char *bundle, const char *app, uint64_t id, const char *name,
                const uint8_t *t, uint32_t len) {
    char path[] = "/tmp/klepton-ticket.XXXXXX";
    int fd = mkstemp(path);                     // mode 0600
    if (fd < 0) { perror("mkstemp"); return 0; }
    FILE *f = fdopen(fd, "w");
    fprintf(f, "app %s\nsteam_id %llu\nname %s\nissued %lld\nticket ", app, (unsigned long long)id, name,
            (long long)time(NULL));
    for (uint32_t i = 0; i < len; i++) fprintf(f, "%02x", t[i]);
    fprintf(f, "\nend\n");
    return copy_to_app(dev, bundle, path, f, DEST_TICKET);
}

// The profile picture: "KLAV", width, height (little endian), RGBA rows.
static int push_avatar(const char *dev, const char *bundle, const uint8_t *rgba, uint32_t w, uint32_t h) {
    char path[] = "/tmp/klepton-avatar.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { perror("mkstemp"); return 0; }
    FILE *f = fdopen(fd, "wb");
    uint32_t size[2] = {w, h};
    fwrite("KLAV", 1, 4, f);
    fwrite(size, sizeof size, 1, f);
    fwrite(rgba, 4, (size_t)w * h, f);
    return copy_to_app(dev, bundle, path, f, DEST_AVATAR);
}

int main(int argc, char **argv) {
    if (argc < 5 || argc > 6) {
        fprintf(stderr, "usage: %s <libsteam_api.dylib> <Steam app id> <device> <bundle id> [--once]\n", argv[0]);
        return 2;
    }
    const char *app = argv[2], *dev = argv[3], *bundle = argv[4];
    int once = argc == 6 && strcmp(argv[5], "--once") == 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setenv("SteamAppId", app, 1);
    setenv("SteamGameId", app, 1);
    if (!(g_lib = dlopen(argv[1], RTLD_NOW))) { fprintf(stderr, "%s\n", dlerror()); return 1; }

    int      (*init)(char *) = need("SteamAPI_InitFlat");
    void     (*shutdown_)(void) = need("SteamAPI_Shutdown");
    int      (*pipe_)(void) = need("SteamAPI_GetHSteamPipe");
    void     (*md_init)(void) = need("SteamAPI_ManualDispatch_Init");
    void     (*md_run)(int) = need("SteamAPI_ManualDispatch_RunFrame");
    uint8_t  (*md_next)(int, cb_msg *) = need("SteamAPI_ManualDispatch_GetNextCallback");
    void     (*md_free)(int) = need("SteamAPI_ManualDispatch_FreeLastCallback");
    uint8_t  (*logged_on)(void *) = need("SteamAPI_ISteamUser_BLoggedOn");
    uint64_t (*steam_id)(void *) = need("SteamAPI_ISteamUser_GetSteamID");
    uint32_t (*get)(void *, void *, int, uint32_t *, const void *) = need("SteamAPI_ISteamUser_GetAuthSessionTicket");
    void     (*cancel)(void *, uint32_t) = need("SteamAPI_ISteamUser_CancelAuthTicket");
    void *(*user)(void) = need("SteamAPI_SteamUser_v023");
    // The name and the picture are extras: a library without them still gives tickets.
    void *(*friends)(void) = dlsym(g_lib, "SteamAPI_SteamFriends_v018");
    if (!friends) friends = dlsym(g_lib, "SteamAPI_SteamFriends_v017");
    void *(*utils)(void) = dlsym(g_lib, "SteamAPI_SteamUtils_v010");
    const char *(*persona)(void *) = dlsym(g_lib, "SteamAPI_ISteamFriends_GetPersonaName");
    int     (*avatar)(void *, uint64_t) = dlsym(g_lib, "SteamAPI_ISteamFriends_GetLargeFriendAvatar");
    uint8_t (*image_size)(void *, int, uint32_t *, uint32_t *) = dlsym(g_lib, "SteamAPI_ISteamUtils_GetImageSize");
    uint8_t (*image_rgba)(void *, int, uint8_t *, int) = dlsym(g_lib, "SteamAPI_ISteamUtils_GetImageRGBA");

    char err[1024] = "";
    if (init(err) != 0) { fprintf(stderr, "Steam did not answer: %s\nOpen Steam, sign in and try again.\n", err); return 1; }
    md_init();
    void *u = user();
    if (!u || !logged_on(u)) { fprintf(stderr, "Steam is not signed in (or offline).\n"); shutdown_(); return 1; }
    struct sigaction sa = {.sa_handler = on_signal};    // no SA_RESTART: sleeping ends at once
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);

    uint64_t id = steam_id(u);
    uint32_t held[KEEP] = {0};      // older tickets stay good for a while: the game may just have read one
    unsigned n = 0;
    int pipe = pipe_(), sent = 0, last = -1;
    void *fr = friends ? friends() : NULL, *ut = utils ? utils() : NULL;
    char name[128] = "";
    const char *p = fr && persona ? persona(fr) : NULL;
    if (p) snprintf(name, sizeof name, "%s", p);
    for (char *c = name; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    int picture_due = fr && ut && avatar && image_size && image_rgba;
    while (!g_stop) {
        uint8_t t[TICKET_MAX];
        uint32_t len = 0, h = get(u, t, sizeof t, &len, NULL);
        int32_t result = 0;
        // Steam's servers know the ticket only once this callback has come.
        for (int i = 0; h && !result && i < 100 && !g_stop; i++) {
            md_run(pipe);
            cb_msg m;
            while (md_next(pipe, &m)) {
                if (m.id == CB_TICKET_RESPONSE && m.size >= 8 && ((uint32_t *)m.param)[0] == h)
                    result = ((int32_t *)m.param)[1];
                md_free(pipe);
            }
            if (!result) usleep(100000);
        }
        int ok = 0;
        if (h && result == 1 && len && !g_stop) {
            ok = push(dev, bundle, app, id, name, t, len);
            sent |= ok;
            if (ok != last)
                printf(ok ? "Ticket is on the headset. Start the game now; keep this running while you play. Ctrl-C ends it.\n"
                          : "Could not copy the ticket to the headset (is it on, unlocked and near this Mac?). Trying again.\n");
            last = ok;
        } else if (!g_stop) {
            printf("Steam gave no ticket (result %d). Trying again.\n", result);
            last = -1;
        }
        memset_s(t, sizeof t, 0, sizeof t);
        // Once; -1 is "still loading", 0 "has none".
        if (ok && picture_due) {
            int im = avatar(fr, id);
            uint32_t w = 0, hgt = 0;
            if (im == 0) picture_due = 0;
            else if (im > 0 && (image_size(ut, im, &w, &hgt) & 1) && w && hgt && w <= 512 && hgt <= 512) {
                uint8_t *px = malloc((size_t)w * hgt * 4);
                if (px && (image_rgba(ut, im, px, (int)(w * hgt * 4)) & 1) && push_avatar(dev, bundle, px, w, hgt)) {
                    printf("Profile picture copied (%ux%u).\n", w, hgt);
                    picture_due = 0;
                }
                free(px);
            }
        }
        if (h) {
            if (held[n % KEEP]) cancel(u, held[n % KEEP]);
            held[n++ % KEEP] = h;
        }
        if (once) break;
        for (int i = 0; i < (ok ? REFRESH_S : 10) && !g_stop; i++) sleep(1);
    }
    if (sent && !push(dev, bundle, app, id, name, NULL, 0))
        printf("The last ticket is still on the headset, but no longer valid.\n");
    for (int i = 0; i < KEEP; i++) if (held[i]) cancel(u, held[i]);
    md_run(pipe);
    shutdown_();
    printf("Stopped; all tickets cancelled.\n");
    return once && !sent;
}
