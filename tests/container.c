/* Copyright (C) 2026 ravindu644 <droidcasts@protonmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* How a takeover gives a container the screen, with a Droidspaces and the
 * container's settings played here. usage: container */
#include "zygone.h"

#include <stdio.h>
#include <string.h>

static const char *settings;
static FILE *open_settings(const char *path, const char *mode) {
  (void)path, (void)mode;
  return settings ? fmemopen((void *)settings, strlen(settings), "r") : NULL;
}
#define fopen open_settings
#include "../src/target/container.c"

static int has_option; /* what its help says */
static char started[256];

int run(char *out, size_t size, const char *const argv[]) {
  (void)out, (void)size;
  for (int i = 0; argv[i]; i++) {
    if (!strcmp(argv[i], "sh"))
      return has_option ? 0 : 1;
    if (!strcmp(argv[i], DROIDSPACES)) {
      started[0] = '\0';
      for (i++; argv[i]; i++) {
        strcat(started, argv[i]);
        strcat(started, argv[i + 1] ? " " : "");
      }
      return 0;
    }
  }
  return 127;
}

static int failed;

static void expect(const char *what, const char *its, int option,
                   const char *wanted) {
  settings = its;
  has_option = option;
  if (container_start("Debian 13") && !strcmp(started, wanted))
    return;
  fprintf(stderr, "%s: got '%s', wanted '%s'\n", what, started, wanted);
  failed = 1;
}

int main(void) {
  static const char display[] = "-n Debian 13 --zygone start",
                    bind[] = "-n Debian 13 -B " HOST_DIR ":" GUEST_DIR " start";
  expect("Droidspaces 8", "enable_anland=0\nenable_zygone=0\n", 1, display);
  expect("its display is on", "enable_zygone=1\n", 1, display);
  expect("an older one", "net_mode=host\n", 0, bind);
  expect("Anland is on", "enable_anland=1\nenable_zygone=0\n", 1, bind);
  settings = "net_mode=host\n";
  if (!container_known("Debian 13") || container_known("../etc"))
    failed = 1;
  settings = NULL;
  if (container_known("Debian 13"))
    failed = 1;
  return failed;
}
