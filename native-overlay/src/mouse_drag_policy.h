#pragma once

namespace lmap {

enum class LeftPointer { Down, Move, Up };
enum class DragAction { Ignore, Relay, Cancel, Handoff };

// Tracks only a down that our transport actually queued. Game-owned capture
// takes over the genuine drag; no generated clicks, idle moves, or stray ups.
struct LeftDragPolicy {
    bool active = false;
    constexpr DragAction onMessage(LeftPointer event, bool allowed, bool leftFlag) const noexcept {
        if (active && (!allowed || event == LeftPointer::Down))
            return DragAction::Cancel;
        if (!allowed) return DragAction::Ignore;
        if (event == LeftPointer::Down) return leftFlag ? DragAction::Relay : DragAction::Ignore;
        if (!active) return DragAction::Ignore;
        if (event == LeftPointer::Move) return leftFlag ? DragAction::Relay : DragAction::Cancel;
        return !leftFlag ? DragAction::Relay : DragAction::Cancel;
    }
    constexpr void queued(LeftPointer event) noexcept {
        if (event == LeftPointer::Down) active = true;
        if (event == LeftPointer::Up) active = false;
    }
    constexpr DragAction onFrame(bool allowed, bool physicalHeld, bool nativeCapture) const noexcept {
        if (!active) return DragAction::Ignore;
        if (!allowed) return DragAction::Cancel;
        if (nativeCapture) return DragAction::Handoff;
        return physicalHeld ? DragAction::Ignore : DragAction::Cancel;
    }
    constexpr void reset() noexcept { active = false; }
};

} // namespace lmap
