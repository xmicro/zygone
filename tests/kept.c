/* Copyright (C) 2026 ravindu644 <droidcasts@protonmail.com>
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* The keyboard and More are drawn from kept pictures. After each of many
 * random touches, what they show has to be what a draw with nothing kept
 * gives, or something they were drawn from changed and nobody noticed. */
#include "../src/include/control.h"
#include "../src/server/internal.h"
#include "../src/server/menu.h"
#include "../src/server/osk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct server server;
static struct canvas card, keys; /* what the panel was last given */

static void given(struct canvas *to, const uint32_t *pixels, int width,
                  int height) {
  free(to->pixels);
  *to = (struct canvas){0};
  if (!pixels)
    return;
  const size_t size = (size_t)width * (size_t)height * 4;
  *to = (struct canvas){malloc(size), width, height};
  memcpy(to->pixels, pixels, size);
}
static void menu(struct panel *panel, const uint32_t *pixels, int width,
                 int height, int x, int y, double density) {
  (void)panel, (void)x, (void)y, (void)density;
  given(&card, pixels, width, height);
}
static void keyboard(struct panel *panel, const uint32_t *pixels, int width,
                     int height, int x, int y, double density) {
  (void)panel, (void)x, (void)y, (void)density;
  given(&keys, pixels, width, height);
}
static void button(struct panel *panel, const uint32_t *pixels, int width,
                   int height, int x, int y, double density) {
  (void)panel, (void)pixels, (void)width, (void)height, (void)x, (void)y;
  (void)density;
}

/* The rest of the server, as far as these two ask it. */
static struct {
  wl_event_loop_idle_func_t call;
  void *data;
} idles[8];
static int waiting;
struct wl_event_source *wl_event_loop_add_idle(struct wl_event_loop *loop,
                                               wl_event_loop_idle_func_t call,
                                               void *data) {
  (void)loop;
  idles[waiting].call = call;
  idles[waiting++].data = data;
  return (struct wl_event_source *)idles;
}
struct wl_event_source *wl_event_loop_add_timer(struct wl_event_loop *loop,
                                                wl_event_loop_timer_func_t call,
                                                void *data) {
  (void)loop, (void)call, (void)data;
  return (struct wl_event_source *)idles;
}
int wl_event_source_remove(struct wl_event_source *source) {
  (void)source;
  return 0;
}
int wl_event_source_timer_update(struct wl_event_source *source, int ms) {
  (void)source, (void)ms;
  return 0;
}
void keyboard_key(struct server *s, uint32_t code, bool down) {
  (void)s, (void)code, (void)down;
}
void keyboard_caps(struct server *s, bool on) { (void)s, (void)on; }
void server_damage_all(struct server *s) { (void)s; }
void shell_resized(struct server *s) { (void)s; }
void pointer_covered(struct server *s) { (void)s; }
static void setting(void *data, int kind, int value) {
  (void)data;
  if (kind == CONTROL_BRIGHTNESS)
    server.menu.brightness = value;
  else if (kind == CONTROL_CUTOUT)
    server.panel->top = value ? 0 : server.panel->camera;
  else if (kind == CONTROL_TURNS)
    server_turns(&server, value);
  else if (kind == CONTROL_TAP_RETURN)
    server_tap_return(&server, value);
  else if (kind == CONTROL_AUTO)
    server_auto(&server, value);
  else if (kind == CONTROL_TURN)
    server.panel->turn = value;
  menu_draw(&server);
}

static void forget(struct canvas *c) {
  free(c->pixels);
  *c = (struct canvas){0};
}

/* A row drawn at another place rounds a pixel's edge the other way: 1 of 255
 * is the same. */
static bool same(const struct canvas *a, const struct canvas *b) {
  if (a->width != b->width || a->height != b->height)
    return false;
  const uint8_t *p = (const uint8_t *)a->pixels,
                *q = (const uint8_t *)b->pixels;
  for (size_t i = 0; i < (size_t)a->width * (size_t)a->height * 4; i++)
    if (abs(p[i] - q[i]) > 1)
      return false;
  return true;
}

static bool fresh(int width, int height, int step, const char *what) {
  const struct canvas had_card = card, had_keys = keys;
  card = keys = (struct canvas){0};
  osk_forget(&server);
  forget(&server.menu.card);
  forget(&server.menu.list);
  menu_draw(&server);
  osk_draw(&server);
  const bool ok = same(&had_card, &card) && same(&had_keys, &keys);
  if (!ok)
    printf("%dx%d, step %d, %s: not what a new draw gives\n", width, height,
           step, what);
  free(had_card.pixels);
  free(had_keys.pixels);
  return ok;
}

static bool touches(int width, int height, int steps) {
  struct panel panel = {.width = width,
                        .height = height,
                        .zoom = 100,
                        .density = 100,
                        .camera = 80,
                        .top = 80,
                        .menu = menu,
                        .keyboard = keyboard,
                        .button = button};
  server = (struct server){.panel = &panel, .shown = true};
  server.menu.brightness = 50;
  server.menu.placed = server.menu.left = true; /* and at the top: place 0 */
  server.pointer.speed = 1;
  server.events.setting = setting;
  const double u = menu_u(width, height);
  bool down[3] = {false}, on_card = false, ok = true;
  double y = 0;
  osk_show(&server, true);
  for (int step = 0; ok && step < steps; step++) {
    const int finger = rand() % 3, dice = rand() % 10;
    const char *what = "a key";
    double bx, by, cx, cy;
    menu_button_at(width, height, osk_height(&server), 0, 0, &bx, &by);
    menu_card_at(width, height, bx, by, &cx, &cy);
    if (on_card) {
      y += (rand() % 61 - 30) * u;
      on_card = dice < 7;
      what = on_card ? "a scroll" : "a lift from the card";
      menu_finger(&server, on_card, cx + 280 * u, y, MENU_POINTER);
    } else if (server.menu.open && dice < 7) {
      what = "a press on the card";
      y = cy + (dice ? MENU_LIST_Y + rand() % MENU_LIST_H : MENU_TAB_Y + 9) * u;
      on_card = menu_wants(&server, cx + (rand() % 8 * 40 + 12) * u, y);
    } else if (dice == 9) {
      what = "the keyboard comes or goes";
      osk_show(&server, !server.osk.shown);
      memset(down, 0, sizeof(down));
    } else if (dice == 7) {
      what = "a setting";
      if (rand() % 3 == 0)
        server_monitor(&server, rand() % 2, rand() % 2);
      setting(NULL, rand() % 2 ? CONTROL_BRIGHTNESS : CONTROL_CUTOUT,
              rand() % 2 * 40);
    } else if (dice == 8) {
      what = "the menu on More, or away";
      server.menu.open = !server.menu.open;
      server.menu.tab = MENU_MORE;
      menu_draw(&server);
    } else if (down[finger]) {
      osk_lift(&server, finger);
      down[finger] = false;
    } else if (server.osk.shown) {
      down[finger] = osk_wants(&server, finger, rand() % width,
                               height - 1 - rand() % osk_height(&server));
    }
    while (waiting) {
      waiting--;
      idles[waiting].call(idles[waiting].data);
    }
    /* Not each time, or nothing would ever be kept for long. */
    if (rand() % 3 == 0)
      ok = fresh(width, height, step, what);
  }
  osk_show(&server, false);
  server.menu.open = false;
  menu_draw(&server);
  free(card.pixels);
  free(keys.pixels);
  card = keys = (struct canvas){0};
  return ok;
}

/* A tap on the card, at x, y in u from its corner. */
static void tap(int tab, double x, double y) {
  const double u = menu_u(server.panel->width, server.panel->height);
  double bx, by, cx, cy;
  server.menu.open = true;
  server.menu.tab = tab;

  menu_button_at(server.panel->width, server.panel->height, 0,
                 !server.menu.left,
                 server.menu.placed ? server.menu.place : MENU_PLACE, &bx, &by);
  menu_card_at(server.panel->width, server.panel->height, bx, by, &cx, &cy);
  menu_wants(&server, cx + x * u, cy + y * u);
  menu_finger(&server, false, cx + x * u, cy + y * u, MENU_POINTER);
  while (waiting) {
    waiting--;
    idles[waiting].call(idles[waiting].data);
  }
}
static bool turned(const char *what, int turn, int barred) {
  if (server.panel->turn == turn && server.menu.barred == barred)
    return true;
  printf("%s: at %d with %d left out, not %d with %d\n", what,
         server.panel->turn, server.menu.barred, turn, barred);
  return false;
}

/* The arrows pass the orientations that are off, and the last one stays on. */
static bool orientations(void) {
  struct panel panel = {.width = 720,
                        .height = 1600,
                        .zoom = 100,
                        .density = 100,
                        .turn = 90,
                        .menu = menu,
                        .keyboard = keyboard,
                        .button = button};
  server = (struct server){.panel = &panel, .shown = true};
  server.menu.placed = server.menu.left = true;
  server.events.setting = setting;
  server.menu.scroll = 2 * MENU_ROW_H;
  const double row = MENU_LIST_Y + 2.5 * MENU_ROW_H,
               right = MENU_STAGE_X + MENU_KEY_RIGHT,
               left = MENU_STAGE_X + MENU_KEY_LEFT,
               key = MENU_STAGE_Y + MENU_KEY_Y;
#define SWITCH(i) tap(MENU_MORE, MENU_LIST_X + MENU_TURN_X(i), row)
  SWITCH(0);
  SWITCH(2);
  bool ok = turned("0 and 180 off", 90, 5);
  tap(MENU_ROTATE, right, key);
  ok = turned("right, past 180", 270, 5) && ok;
  tap(MENU_ROTATE, right, key);
  ok = turned("right, past 0", 90, 5) && ok;
  tap(MENU_ROTATE, left, key);
  ok = turned("left, past 0", 270, 5) && ok;
  SWITCH(3); /* the one shown: it stays until the next turn */
  ok = turned("270 off", 270, 13) && ok;
  SWITCH(1);
  ok = turned("90 is the last one", 270, 13) && ok;
  tap(MENU_ROTATE, left, key);
  ok = turned("to the only one", 90, 13) && ok;
  tap(MENU_ROTATE, left, key);
  ok = turned("nowhere else to go", 90, 13) && ok;
  SWITCH(0);
  ok = turned("0 on again", 90, 12) && ok;
#undef SWITCH
  menu_destroy(&server);
  free(card.pixels);
  free(keys.pixels);
  card = keys = (struct canvas){0};
  return ok;
}

static int returns;
static void leave(void *data) {
  (void)data;
  returns++;
}

static bool handle(bool left) {
  struct panel panel = {.width = 720,
                        .height = 1600,
                        .zoom = 100,
                        .density = 100,
                        .menu = menu,
                        .button = button};
  server = (struct server){.panel = &panel, .shown = true};
  server.menu.left = left;
  server.events.leave = leave;
  double x, y;
  menu_button_at(720, 1600, 0, !left, MENU_PLACE, &x, &y);
  const double u = menu_u(720, 1600) * (left ? 1 : -1);
  returns = 0;
  server.events.setting = setting;
  bool ok = menu_wants(&server, x, y);
  menu_finger(&server, false, x, y, MENU_FINGER);
  ok &= !returns && server.menu.open && card.pixels;
  /* At the bottom of More, just above Brightness. */
  server.menu.scroll = 4 * MENU_ROW_H;
  tap(MENU_MORE, MENU_LIST_X + 100, MENU_LIST_Y + 1.5 * MENU_ROW_H);
  ok &= server.menu.tap_return && server.menu.more.tap_return;
  server.menu.open = false;
  ok &= menu_wants(&server, x, y);
  menu_finger(&server, true, x, y, MENU_FINGER);
  menu_finger(&server, false, x + u, y, MENU_FINGER);
  ok &= returns == 1 && !server.menu.open && !card.pixels;
  ok &= menu_wants(&server, x, y);
  menu_finger(&server, true, x, y, MENU_FINGER);
  menu_finger(&server, true, x + 10 * u, y, MENU_FINGER);
  menu_finger(&server, true, x + 20 * u, y, MENU_FINGER);
  menu_finger(&server, false, x + 20 * u, y, MENU_FINGER);
  ok &= returns == 1 && server.menu.open && card.pixels;
  server.menu.open = false;
  ok &= menu_wants(&server, x, y);
  menu_finger(&server, true, x, y, MENU_FINGER);
  menu_finger(&server, true, x, y + 20 * u, MENU_FINGER);
  menu_finger(&server, false, x, y, MENU_FINGER);
  ok &= returns == 1 && !server.menu.open;
  ok &= menu_wants(&server, x, y);
  menu_finger(&server, false, x, y, MENU_POINTER);
  ok &= returns == 1 && server.menu.open;
  server.menu.scroll = 4 * MENU_ROW_H;
  tap(MENU_MORE, MENU_LIST_X + 100, MENU_LIST_Y + 1.5 * MENU_ROW_H);
  ok &= !server.menu.tap_return && !server.menu.more.tap_return;
  server.menu.open = false;
  ok &= menu_wants(&server, x, y);
  menu_finger(&server, false, x, y, MENU_FINGER);
  ok &= returns == 1 && server.menu.open;
  menu_destroy(&server);
  forget(&card);
  if (!ok)
    fprintf(stderr, "handle on the %s failed\n", left ? "left" : "right");
  return ok;
}

int main(void) {
  srand(1);
  /* The second has rows of More that are no whole number of pixels. */
  return handle(false) && handle(true) && orientations() &&
                 touches(720, 1600, 500) && touches(720, 1520, 500)
             ? 0
             : 1;
}
