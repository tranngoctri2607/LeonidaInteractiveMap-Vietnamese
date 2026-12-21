#include "../src/wheel_forward_policy.h"
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    // Exhaustively check every combination of all 12 routing conditions.
    // Only the single all-safe combination can route a wheel message.
    unsigned accepted = 0;
    constexpr unsigned safe = 0xfffU & ~(1U << 2) & ~(1U << 3) & ~(1U << 8);
    for (unsigned bits = 0; bits < 4096; ++bits) {
        const auto bit = [bits](unsigned n) { return (bits & (1U << n)) != 0; };
        const lmap::WheelForwardContext c{
            bit(0), bit(1), bit(2), bit(3), bit(4), bit(5),
            bit(6), bit(7), bit(8), bit(9), bit(10), bit(11)
        };
        const bool forward = lmap::shouldForwardWheel(c);
        CHECK(forward == (bits == safe));
        if (forward) ++accepted;
    }
    CHECK(accepted == 1);
    CHECK(!lmap::shouldForwardWheel({})); // fail closed on missing context
    std::puts("[PASS] 4096 wheel routing combinations: only the safe vertical-wheel case forwards");
    return 0;
}
