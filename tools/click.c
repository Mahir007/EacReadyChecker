// SPDX-License-Identifier: GPL-3.0-or-later
//
// Clicks the left button at a point on the screen, then moves the pointer away to another point.
// Used by take-screenshots.sh, which builds it with the client code wayland-scanner makes from
// Plasma's fake-input.xml.
//
//   click <x> <y> <away-x> <away-y>
//
// KWin adds a pointer device for each fake-input client, and the seat only offers a pointer while
// one exists. Apps bind it after a round trip, so each step waits for them. Leaving the window
// happens before the program disconnects, or the app never sees the pointer leave and keeps its
// hover.
//
// KWin only answers apps it trusts unless it runs with KWIN_WAYLAND_NO_PERMISSION_CHECKS=1.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>

#include "fake-input-client.h"

#define BTN_LEFT 0x110

static struct org_kde_kwin_fake_input *fakeInput;

static void addGlobal(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    (void)data;
    if (strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0)
        fakeInput = wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, version < 4 ? version : 4);
}

static void removeGlobal(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registryListener = {addGlobal, removeGlobal};

static void moveTo(struct wl_display *display, const char *x, const char *y)
{
    org_kde_kwin_fake_input_pointer_motion_absolute(fakeInput, wl_fixed_from_double(atof(x)), wl_fixed_from_double(atof(y)));
    wl_display_roundtrip(display);
    nanosleep(&(struct timespec){.tv_nsec = 500 * 1000 * 1000}, NULL);
}

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "usage: %s <x> <y> <away-x> <away-y>\n", argv[0]);
        return 2;
    }
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) {
        fprintf(stderr, "can't connect to the Wayland display\n");
        return 1;
    }
    wl_registry_add_listener(wl_display_get_registry(display), &registryListener, NULL);
    wl_display_roundtrip(display);
    if (!fakeInput) {
        fprintf(stderr, "the compositor has no org_kde_kwin_fake_input\n");
        return 1;
    }
    org_kde_kwin_fake_input_authenticate(fakeInput, "take-screenshots.sh", "screenshots");
    moveTo(display, argv[1], argv[2]);
    org_kde_kwin_fake_input_button(fakeInput, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    org_kde_kwin_fake_input_button(fakeInput, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    moveTo(display, argv[3], argv[4]);
    wl_display_disconnect(display);
    return 0;
}
