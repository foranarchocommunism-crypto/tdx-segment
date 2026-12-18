#pragma once

#include "pen_snapshot.hpp"

namespace tdx_segment::detail {

// Manual ranges permit EPS-close shared prices. Preserve the actual T
// representation used by the caller, rather than silently snapping prices.
enum class PreTurnEndpoint : std::uint8_t { CompletedPenEnd, FollowingPenStart };

// One validated, borrowed S-to-T scope owns one monotone eligibility cursor.
// The owner of pens must outlive this object. Queries allocate no storage;
// callers that revisit historical prefixes retain their own boolean results.
class PreTurnEligibility {
public:
    PreTurnEligibility(PenRange pens, std::int32_t start_pos, Direction direction,
        PreTurnEndpoint endpoint = PreTurnEndpoint::CompletedPenEnd);

    // [start_pos, end_exclusive) includes the pen ending at T, excludes B0.
    // Equal ends are idempotent; earlier or out-of-range ends are call errors.
    [[nodiscard]] bool QualifiesThrough(std::int32_t end_exclusive);

private:
    PenRange pens_;
    std::int32_t start_pos_{};
    std::int32_t processed_end_{};
    Direction direction_{Direction::Up};
    PreTurnEndpoint endpoint_{PreTurnEndpoint::CompletedPenEnd};
    double sign_{1.0};
    double first_extreme_{};
    bool first_pen_exceeded_{};
    bool local_progress_seen_{};
    bool qualified_{};
};

}  // namespace tdx_segment::detail
