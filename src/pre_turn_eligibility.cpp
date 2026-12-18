#include "pre_turn_eligibility.hpp"

#include "feature_sequences.hpp"

#include <limits>
#include <stdexcept>

namespace tdx_segment::detail {

PreTurnEligibility::PreTurnEligibility(
    PenRange pens, std::int32_t start_pos, Direction direction, PreTurnEndpoint endpoint
) : pens_(pens), start_pos_(start_pos), processed_end_(start_pos),
    direction_(direction), endpoint_(endpoint), sign_(direction == Direction::Up ? 1.0 : -1.0) {
    if (pens.size() > static_cast<std::size_t>((std::numeric_limits<std::int32_t>::max)())
        || start_pos < 0 || static_cast<std::size_t>(start_pos) >= pens.size()
        || (direction != Direction::Up && direction != Direction::Down)
        || (endpoint != PreTurnEndpoint::CompletedPenEnd && endpoint != PreTurnEndpoint::FollowingPenStart)
        || pens[static_cast<std::size_t>(start_pos)].direction != direction) {
        throw std::logic_error("Invalid pre-turn eligibility scope or direction.");
    }
    first_extreme_ = sign_ * pens_[static_cast<std::size_t>(start_pos_)].end.price;
}

bool PreTurnEligibility::QualifiesThrough(std::int32_t end_exclusive) {
    if (end_exclusive < processed_end_
        || static_cast<std::size_t>(end_exclusive) > pens_.size()
        || (endpoint_ == PreTurnEndpoint::FollowingPenStart
            && static_cast<std::size_t>(end_exclusive) == pens_.size())) {
        throw std::logic_error("Pre-turn eligibility queries must advance within their scope.");
    }
    if (end_exclusive == processed_end_) {
        return qualified_;
    }
    for (std::int32_t position = processed_end_; position < end_exclusive; ++position) {
        const auto count = position - start_pos_ + 1;
        if (count < 3 || count % 2 == 0) {
            continue;
        }
        const Pen third = pens_[static_cast<std::size_t>(position)];
        const double turn_price = endpoint_ == PreTurnEndpoint::FollowingPenStart
            ? pens_[static_cast<std::size_t>(position + 1)].start.price : third.end.price;
        first_pen_exceeded_ = first_pen_exceeded_
            || sign_ * turn_price > first_extreme_ + kPriceEpsilon;
        if (!local_progress_seen_
            && ThreePensDefineSegment(pens_, position - 2, direction_)) {
            const Pen first = pens_[static_cast<std::size_t>(position - 2)];
            const Pen second = pens_[static_cast<std::size_t>(position - 1)];
            local_progress_seen_ =
                sign_ * second.end.price >= sign_ * first.start.price - kPriceEpsilon
                && sign_ * third.end.price > sign_ * first.end.price + kPriceEpsilon;
        }
    }
    processed_end_ = end_exclusive;
    const auto count = end_exclusive - start_pos_;
    qualified_ = count >= 3 && count % 2 == 1
        && (count == 3
            ? ThreePensMeetStrictInitialProgress(pens_, start_pos_, direction_)
            : first_pen_exceeded_ || local_progress_seen_);
    return qualified_;
}

}  // namespace tdx_segment::detail
