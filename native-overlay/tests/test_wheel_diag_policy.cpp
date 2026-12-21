#include "../src/wheel_diag_policy.h"
#include <cstdio>
#include <initializer_list>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    lmap::WheelDiagPolicy d;
    for (const bool configured : {false, true}) {
        CHECK(d.allowPersistentActions());
        CHECK(d.markersEnabled(configured) == configured);
        CHECK(d.shouldShow(true, true));
        CHECK(!d.shouldShow(false, true));
        CHECK(!d.shouldShow(true, false));
        d.toggleHidden();
        d.toggleMarkers();
        CHECK(!d.hidden);
        d.begin(configured);
        CHECK(d.active && !d.hidden && !d.allowPersistentActions());
        CHECK(d.markersEnabled(configured) == configured);
        d.toggleMarkers();
        CHECK(d.markersEnabled(configured) != configured);
        CHECK(d.shouldShow(true, true)); // marker-only OFF never hides HWND
        d.toggleHidden();
        CHECK(d.hidden && !d.allowMenuOpen());
        for (const bool foreground : {false, true})
            for (const bool needDraw : {false, true})
                CHECK(!d.shouldShow(foreground, needDraw));
        d.toggleHidden();
        CHECK(!d.hidden && d.allowMenuOpen() && d.shouldShow(true, true));
        CHECK(d.markersEnabled(configured) != configured);
        d.toggleHidden();
        d.end();
        CHECK(!d.active && !d.hidden && d.allowPersistentActions());
        CHECK(d.markersEnabled(configured) == configured && d.shouldShow(true, true));
    }
    lmap::DiagChordEdge edge;
    CHECK(!edge.poll(false, true));
    CHECK(edge.poll(true, true));
    CHECK(!edge.poll(true, true));
    CHECK(!edge.poll(false, true));
    CHECK(!edge.poll(true, false));
    CHECK(!edge.poll(true, true)); // Alt+Tab while held
    CHECK(!edge.poll(false, true));
    CHECK(edge.poll(true, true));
    std::puts("[PASS] Marker override, full hide/restore, read-only session policy and foreground chord edges");
    return 0;
}
