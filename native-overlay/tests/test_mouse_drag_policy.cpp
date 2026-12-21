#include "../src/mouse_drag_policy.h"
#include "../src/wheel_forward_policy.h"
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace lmap;

int main() {
    LeftDragPolicy d;
    CHECK(d.onMessage(LeftPointer::Move, true, true) == DragAction::Ignore);
    CHECK(d.onMessage(LeftPointer::Up, true, false) == DragAction::Ignore);
    CHECK(d.onMessage(LeftPointer::Down, false, true) == DragAction::Ignore);
    CHECK(d.onMessage(LeftPointer::Down, true, false) == DragAction::Ignore);
    CHECK(d.onMessage(LeftPointer::Down, true, true) == DragAction::Relay);
    CHECK(!d.active); // failure to queue does not claim gesture
    d.queued(LeftPointer::Down);
    CHECK(d.active);
    CHECK(d.onMessage(LeftPointer::Down, true, true) == DragAction::Cancel);
    CHECK(d.onMessage(LeftPointer::Move, true, true) == DragAction::Relay);
    CHECK(d.onMessage(LeftPointer::Move, true, false) == DragAction::Cancel);
    CHECK(d.onMessage(LeftPointer::Up, true, true) == DragAction::Cancel);
    CHECK(d.onMessage(LeftPointer::Up, true, false) == DragAction::Relay);
    CHECK(d.onFrame(true, true, false) == DragAction::Ignore);
    CHECK(d.onFrame(true, true, true) == DragAction::Handoff);
    CHECK(d.onFrame(true, false, false) == DragAction::Cancel);
    CHECK(d.onFrame(false, true, false) == DragAction::Cancel);
    CHECK(d.onFrame(false, true, true) == DragAction::Cancel);
    CHECK(d.onMessage(LeftPointer::Up, false, false) == DragAction::Cancel);
    d.queued(LeftPointer::Move);
    CHECK(d.active);
    d.queued(LeftPointer::Up);
    CHECK(!d.active);
    CHECK(d.onFrame(false, false, false) == DragAction::Ignore);
    d.queued(LeftPointer::Down); d.reset(); // cancellation or native handoff
    CHECK(!d.active && d.onMessage(LeftPointer::Up, true, false) == DragAction::Ignore);

    // Verify passive pointer guards independently of the wheel-message flag.
    unsigned accepted = 0;
    constexpr unsigned safe = 0x7ffU & ~(1U << 1) & ~(1U << 2) & ~(1U << 7);
    for (unsigned bits = 0; bits < 2048; ++bits) {
        const auto bit = [bits](unsigned n) { return (bits & (1U << n)) != 0; };
        WheelForwardContext c{false, bit(0), bit(1), bit(2), bit(3), bit(4), bit(5),
                              bit(6), bit(7), bit(8), bit(9), bit(10)};
        const bool allowed = shouldRoutePassiveMap(c);
        CHECK(allowed == (bits == safe));
        CHECK(!shouldForwardWheel(c));
        if (allowed) ++accepted;
    }
    CHECK(accepted == 1);
    std::puts("[PASS] left-drag sequence, cancellation, native capture handoff, 2048 passive routing cases");
    return 0;
}
