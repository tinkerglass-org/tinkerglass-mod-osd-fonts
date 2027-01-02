/* SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef KISS_CONFIG_H
#define KISS_CONFIG_H
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

/* Use the platform writer's directory lock, preserving every unrelated line.
 * Called only by a worker, never from an Embedded Wizard callback. */
static int kiss_config_write(const char *path, int enabled) {
    char lock[512], temporary[512], old[8193], out[8256];
    if (snprintf(lock, sizeof lock, "%s", path) >= (int)sizeof lock) return -1;
    char *slash = strrchr(lock, '/');
    if (!slash) { errno = EINVAL; return -1; }
    if ((size_t)(slash - lock) + 7 >= sizeof lock) return -1;
    strcpy(slash + 1, ".lock");
    int lfd = open(lock, O_RDONLY | O_CREAT | O_CLOEXEC, 0644);
    if (lfd < 0) return -1;
    int rc;
    do { rc = flock(lfd, LOCK_EX); } while (rc < 0 && errno == EINTR);
    if (rc < 0) { close(lfd); return -1; }
    size_t used = 0, len = 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0 && errno != ENOENT) { close(lfd); return -1; }
    if (fd >= 0) {
        while (len < sizeof old - 1) {
            ssize_t n = read(fd, old + len, sizeof old - 1 - len);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { close(fd); close(lfd); return -1; }
            if (!n) break;
            len += (size_t)n;
        }
        char extra;
        ssize_t more;
        do { more = read(fd, &extra, 1); } while (more < 0 && errno == EINTR);
        close(fd);
        if (more != 0) { close(lfd); errno = EFBIG; return -1; }
    }
    old[len] = 0;
    const char key[] = "kiss_ultra=";
    for (char *line = old; *line;) {
        char *end = strchr(line, '\n');
        size_t n = end ? (size_t)(end - line + 1) : strlen(line);
        if (strncmp(line, key, sizeof key - 1)) {
            memcpy(out + used, line, n); used += n;
            if (n && line[n - 1] != '\n') out[used++] = '\n';
        }
        line += n;
    }
    used += (size_t)snprintf(out + used, sizeof out - used, "%s%s\n", key, enabled ? "on" : "off");
    if (snprintf(temporary, sizeof temporary, "%s.XXXXXX", path) >= (int)sizeof temporary) {
        close(lfd); return -1;
    }
    fd = mkstemp(temporary);
    if (fd < 0) { close(lfd); return -1; }
    rc = fchmod(fd, 0644);
    size_t written = 0;
    while (!rc && written < used) {
        ssize_t n = write(fd, out + written, used - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { rc = -1; break; }
        written += (size_t)n;
    }
    if (!rc) rc = fsync(fd);
    if (close(fd)) rc = -1;
    if (!rc) rc = rename(temporary, path);
    if (rc) unlink(temporary);
    close(lfd);
    return rc;
}
#endif
