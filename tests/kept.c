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
  else if (kind == CONTROL_REFRESH)
    server.panel->hz = value;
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
                        .hz = 90,
                        .zoom = 100,
                        .density = 100,
                        .camera = 80,
                        .top = 80,
                        .menu = menu,
                        .keyboard = keyboard,
                        .button = button};
  server = (struct server){.panel = &panel, .shown = true};
  server.menu.brightness = 50;
  server_rates(&server, (const int[]){60, 90, 120}, 3);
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
      menu_finger(&server, on_card, cx + 280 * u, y, MENU_FINGER);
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
  /* The third to the fifth row show. A list with the refresh rate's: that one
   * is the third. */
  server.menu.scroll = (server.menu.rate_count ? 3 : 2) * MENU_ROW_H;
  menu_button_at(server.panel->width, server.panel->height, 0, 0, 0, &bx, &by);
  menu_card_at(server.panel->width, server.panel->height, bx, by, &cx, &cy);
  menu_wants(&server, cx + x * u, cy + y * u);
  menu_finger(&server, false, cx + x * u, cy + y * u, MENU_FINGER);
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

/* The refresh rate's keys go to the next rate the panel has, whatever it is at,
 * and with one rate there is no row. */
static bool rates(void) {
  static const struct {
    int count, from;
    double x;
    int to;
  } taps[] = {{3, 60, MENU_BRIGHTER_X, 120},  {3, 120, MENU_BRIGHTER_X, 144},
              {3, 144, MENU_BRIGHTER_X, 144}, {3, 144, MENU_DIMMER_X, 120},
              {3, 60, MENU_DIMMER_X, 60},     {3, 90, MENU_BRIGHTER_X, 120},
              {3, 90, MENU_DIMMER_X, 60},     {1, 60, MENU_BRIGHTER_X, 60}};
  struct panel panel = {.width = 720,
                        .height = 1600,
                        .zoom = 100,
                        .density = 100,
                        .menu = menu,
                        .keyboard = keyboard,
                        .button = button};
  server = (struct server){.panel = &panel, .shown = true};
  server.menu.placed = server.menu.left = true;
  server.events.setting = setting;
  bool ok = true;
  for (size_t i = 0; i < sizeof(taps) / sizeof(taps[0]); i++) {
    server_rates(&server, (const int[]){60, 120, 144}, taps[i].count);
    panel.hz = taps[i].from;
    tap(MENU_MORE, MENU_LIST_X + taps[i].x, MENU_LIST_Y + 2.5 * MENU_ROW_H);
    if (panel.hz != taps[i].to) {
      printf("%d rates, at %d: to %d, not %d\n", taps[i].count, taps[i].from,
             panel.hz, taps[i].to);
      ok = false;
    }
  }
  menu_destroy(&server);
  free(card.pixels);
  free(keys.pixels);
  card = keys = (struct canvas){0};
  return ok;
}

static enum menu_source source;
/* A finger on the handle that goes to in, along in so many steps, and lifts.
 * Whether the card is open then. */
static bool opens(double in, double along, int steps) {
  const struct panel *panel = server.panel;
  const double u = menu_u(panel->width, panel->height);
  const double way = server.menu.left ? u : -u;
  double x, y;
  menu_button_at(panel->width, panel->height, 0, !server.menu.left, MENU_PLACE,
                 &x, &y);
  server.menu.open = false;
  menu_wants(&server, x, y);
  for (int i = 1; i <= steps; i++)
    menu_finger(&server, true, x + in * way * i / steps,
                y + along * u * i / steps, source);
  menu_finger(&server, false, x + in * way, y + along * u, source);
  return server.menu.open;
}

static int leaves;
static void leave(void *data) {
  (void)data;
  leaves++;
}

/* A swipe opens the card at any speed, and a tap does until the switch in More
 * makes it leave: a finger's alone, and not out of a takeover. */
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
  leaves = 0;
  source = MENU_FINGER;
  bool ok = opens(0, 0, 1) && opens(MENU_SLOP - 2, 0, 1);
  for (int steps = 1; steps <= 40; steps++)
    ok = opens(40, 0, steps) && ok;
  ok = !opens(MENU_SWIPE - 2, 0, 7) && !opens(0, 40, 20) &&
       !opens(-40, 0, 20) && !leaves && ok;
  server_tap_return(&server, true);
  ok = !opens(0, 0, 1) && leaves == 1 && ok;
  ok = opens(40, 0, 20) && !opens(0, 40, 20) && leaves == 1 && ok;
  source = MENU_POINTER;
  ok = opens(0, 0, 1) && leaves == 1 && ok;
  source = MENU_FINGER;
  server.menu.on = true; /* a monitor has the card, for its mouse */
  ok = opens(0, 0, 1) && leaves == 1 && ok;
  server.menu.on = false;
  server.menu.tab = MENU_ZOOM;
  server_takeover(&server);
  ok = opens(0, 0, 1) && server.menu.tab == MENU_MORE && !server.menu.scroll &&
       leaves == 1 && ok;
  server_tap_return(&server, false);
  server.menu.tab = MENU_ZOOM;
  ok = opens(0, 0, 1) && server.menu.tab == MENU_ZOOM && leaves == 1 && ok;
  menu_destroy(&server);
  forget(&card);
  if (!ok)
    printf("the handle on the %s\n", left ? "left" : "right");
  return ok;
}

int main(void) {
  srand(1);
  /* The second has rows of More that are no whole number of pixels. */
  return handle(false) && handle(true) && orientations() && rates() &&
                 touches(720, 1600, 500) && touches(720, 1520, 500)
             ? 0
             : 1;
}
