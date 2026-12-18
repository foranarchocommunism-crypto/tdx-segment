#include "pre_turn_eligibility.hpp"
#include "segment_evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace tdx_segment::detail;
std::size_t checks{};

void Check(bool condition, const char* message) {
    ++checks;
    if (!condition) { throw std::runtime_error(message); }
}

template <typename Action>
void Reject(Action action) {
    bool rejected = false;
    try { action(); } catch (const std::logic_error&) { rejected = true; }
    Check(rejected, "An invalid eligibility call was accepted.");
}

std::vector<Pen> Pens(const std::vector<double>& prices, bool mirrored = false) {
    std::vector<Pen> answer;
    for (std::size_t index = 1; index < prices.size(); ++index) {
        const double start = mirrored ? -prices[index - 1U] : prices[index - 1U];
        const double end = mirrored ? -prices[index] : prices[index];
        Pen pen;
        pen.position = static_cast<std::int32_t>(index - 1U);
        pen.direction = end > start ? Direction::Up : Direction::Down;
        pen.start = Point{static_cast<std::int32_t>(index - 1U), start};
        pen.end = Point{static_cast<std::int32_t>(index), end};
        answer.push_back(pen);
    }
    return answer;
}

// Direct specification scan: no incremental state and no production helpers.
bool Scan(const PenRange& pens, std::int32_t start, std::int32_t end, Direction direction,
    PreTurnEndpoint endpoint = PreTurnEndpoint::CompletedPenEnd) {
    const auto count = end - start;
    if (count < 3 || count % 2 == 0) { return false; }
    const double sign = direction == Direction::Up ? 1.0 : -1.0;
    const auto triple = [&pens, direction](std::int32_t position) {
        const auto a = pens[static_cast<std::size_t>(position)];
        const auto b = pens[static_cast<std::size_t>(position + 1)];
        const auto c = pens[static_cast<std::size_t>(position + 2)];
        const auto opposite = direction == Direction::Up ? Direction::Down : Direction::Up;
        const auto low = (std::max)({(std::min)(a.start.price, a.end.price),
            (std::min)(b.start.price, b.end.price), (std::min)(c.start.price, c.end.price)});
        const auto high = (std::min)({(std::max)(a.start.price, a.end.price),
            (std::max)(b.start.price, b.end.price), (std::max)(c.start.price, c.end.price)});
        return a.direction == direction && b.direction == opposite && c.direction == direction
            && low <= high + kPriceEpsilon;
    };
    if (count == 3) {
        return triple(start)
            && sign * (pens[static_cast<std::size_t>(start + 1)].end.price
                - pens[static_cast<std::size_t>(start)].start.price) > kPriceEpsilon
            && sign * (pens[static_cast<std::size_t>(start + 2)].end.price
                - pens[static_cast<std::size_t>(start)].end.price) > kPriceEpsilon;
    }
    const double first_end = sign * pens[static_cast<std::size_t>(start)].end.price;
    for (auto position = start + 2; position < end; position += 2) {
        const double turn_price = endpoint == PreTurnEndpoint::FollowingPenStart
            ? pens[static_cast<std::size_t>(position + 1)].start.price
            : pens[static_cast<std::size_t>(position)].end.price;
        if (sign * turn_price > first_end + kPriceEpsilon) {
            return true;
        }
        const auto a = pens[static_cast<std::size_t>(position - 2)];
        const auto b = pens[static_cast<std::size_t>(position - 1)];
        const auto c = pens[static_cast<std::size_t>(position)];
        if (triple(position - 2)
            && sign * b.end.price >= sign * a.start.price - kPriceEpsilon
            && sign * c.end.price > sign * a.end.price + kPriceEpsilon) {
            return true;
        }
    }
    return false;
}

void Compare(const PenRange& pens, std::int32_t start, Direction direction) {
    PreTurnEligibility sequential(pens, start, direction);
    PreTurnEligibility following(pens, start, direction, PreTurnEndpoint::FollowingPenStart);
    for (auto end = start; end <= static_cast<std::int32_t>(pens.size()); ++end) {
        const bool expected = Scan(pens, start, end, direction);
        Check(sequential.QualifiesThrough(end) == expected, "Sequential prefix differs from direct scan.");
        Check(sequential.QualifiesThrough(end) == expected, "Repeated prefix changed its result.");
        PreTurnEligibility jumped(pens, start, direction);
        Check(jumped.QualifiesThrough(end) == expected, "Jumped prefix differs from direct scan.");
        if (end < static_cast<std::int32_t>(pens.size())) {
            const bool actual_t = Scan(pens, start, end, direction, PreTurnEndpoint::FollowingPenStart);
            Check(following.QualifiesThrough(end) == actual_t, "Actual-candidate prefix differs from scan.");
            Check(following.QualifiesThrough(end) == actual_t, "Repeated actual-candidate prefix changed.");
            PreTurnEligibility jumped_t(pens, start, direction, PreTurnEndpoint::FollowingPenStart);
            Check(jumped_t.QualifiesThrough(end) == actual_t, "Jumped actual-candidate prefix differs from scan.");
        }
    }
}

void Expected(const std::vector<double>& prices, std::int32_t end, bool expected) {
    for (const bool mirrored : {false, true}) {
        const auto pens = Pens(prices, mirrored);
        const auto direction = mirrored ? Direction::Down : Direction::Up;
        PreTurnEligibility eligibility(PenRange(pens), 0, direction);
        Check(eligibility.QualifiesThrough(end) == expected, "Named eligibility regression failed.");
        Compare(PenRange(pens), 0, direction);
        // Both real downward input and the evaluator's mirrored upward view.
        if (mirrored) { Compare(PenRange(pens).Mirrored(), 0, Direction::Up); }
    }
}
}  // namespace

int main() {
    try {
        Expected({0,8,1,9}, 3, true);
        Expected({0,8,-1,9,-2,4}, 3, false);
        Expected({0,8,-1,9,-2,4}, 5, true); // A failed strict triple still contributes later.
        Expected({0,8,0,9}, 3, false);
        Expected({0,10,2,10 + 0.5 * kPriceEpsilon}, 3, false);
        Expected({0,10,2,10 + 2.0 * kPriceEpsilon}, 3, true);
        Expected({0,8,0.5 * kPriceEpsilon,9}, 3, false);
        Expected({0,8,2.0 * kPriceEpsilon,9}, 3, true);
        Expected({0,10,4,9,3,8,3,9.5}, 7, true);
        Expected({0,10,4,9,3,8,3 - 0.5 * kPriceEpsilon,9.5}, 7, true);
        Expected({0,10,4,9,3,8,3 - 2.0 * kPriceEpsilon,9.5}, 7, false);
        Expected({0,10,4,9,3,8,3,8 + 0.5 * kPriceEpsilon}, 7, false);
        Expected({0,10,3,9,2,8,1,7,2,9.5,0,8,-1,9.8}, 13, true);
        Expected({0,10,3,9,2,8,1,9.5,0,12}, 7, false); // Later evidence must stay invisible.
        Expected({0,10,2,9,1,11}, 5, true);

        const auto reset_pens = Pens({0,8,1,9,0,10,3,9,2,8,1,9.5});
        PreTurnEligibility old_scope(PenRange(reset_pens), 0, Direction::Up);
        Check(old_scope.QualifiesThrough(3), "Old scope should have strict progress.");
        PreTurnEligibility new_scope(PenRange(reset_pens), 4, Direction::Up);
        Check(!new_scope.QualifiesThrough(11), "New shared start inherited old progress.");
        const auto local = PenRange(reset_pens).Subrange(4U, reset_pens.size());
        Check(local.front().position == 0, "The test requires local pen numbering.");
        Compare(local, 0, Direction::Up);
        Compare(PenRange(reset_pens), 4, Direction::Up);
        auto paused = old_scope;
        const bool later = old_scope.QualifiesThrough(11);
        Check(paused.QualifiesThrough(3), "Advancing another state corrupted a paused scope.");
        Check(paused.QualifiesThrough(11) == later, "Resumed scope changed its result.");

        Reject([&old_scope]() { (void)old_scope.QualifiesThrough(3); });
        Reject([&reset_pens]() { PreTurnEligibility x(PenRange(reset_pens), -1, Direction::Up); });
        Reject([&reset_pens]() { PreTurnEligibility x(PenRange(reset_pens), 0, Direction::Down); });
        Reject([&reset_pens]() { PreTurnEligibility x(PenRange(reset_pens), 0, static_cast<Direction>(0)); });
        Reject([]() { PreTurnEligibility x(PenRange{}, 0, Direction::Up); });
        PreTurnEligibility bounded(PenRange(reset_pens).Prefix(3U), 0, Direction::Up);
        Reject([&bounded]() { (void)bounded.QualifiesThrough(4); });
        Reject([&bounded]() { (void)bounded.QualifiesThrough(-1); });
        Check(bounded.QualifiesThrough(3), "Rejected calls damaged eligibility state.");

        for (const bool mirrored : {false, true}) {
            auto pens = Pens({0,10,3,9,2,8,1,10 + 0.5 * kPriceEpsilon,0,4,2,5}, mirrored);
            const double sign = mirrored ? -1.0 : 1.0;
            pens[7].start.price += sign * 0.75 * kPriceEpsilon;
            Check(ValidatePenRange(PenRange(pens)), "EPS-close shared endpoints must remain valid.");
            const auto direction = mirrored ? Direction::Down : Direction::Up;
            PreTurnEligibility recovery(PenRange(pens), 0, direction);
            PreTurnEligibility ordinary(PenRange(pens), 0, direction, PreTurnEndpoint::FollowingPenStart);
            Check(!recovery.QualifiesThrough(7), "Recovery must use the completed pen's endpoint.");
            Check(ordinary.QualifiesThrough(7), "Ordinary eligibility must use the actual candidate point.");
            const auto result = EvaluateOneSegment(PenRange(pens), 0, direction, pens[7].start);
            Check(result.status == SegmentStatus::Pending && result.end_case == EndCase::TrendA
                && result.endpoint && result.endpoint->bar == 7
                && result.wait_reason == RecoveryWaitReason::TrendAWaiting,
                "EPS-close ordinary result differs from the frozen pre-refactor engine.");
            Reject([&ordinary, &pens]() { (void)ordinary.QualifiesThrough(static_cast<std::int32_t>(pens.size())); });
        }

        std::mt19937 random(20261027U);
        std::uniform_real_distribution<double> step(0.25, 14.0);
        for (int case_index = 0; case_index < 240; ++case_index) {
            std::vector<double> prices{0.0};
            for (std::size_t i = 0; i < 32U; ++i) {
                prices.push_back(prices.back() + (i % 2U == 0U ? step(random) : -step(random)));
            }
            for (const bool mirrored : {false, true}) {
                const auto pens = Pens(prices, mirrored);
                const auto direction = mirrored ? Direction::Down : Direction::Up;
                Compare(PenRange(pens), 0, direction);
                Compare(PenRange(pens), 4, direction);
                Compare(PenRange(pens).Subrange(4U, pens.size()), 0, direction);
            }
        }
        std::vector<std::future<bool>> tasks;
        for (int i = 0; i < 8; ++i) {
            tasks.push_back(std::async(std::launch::async, [&reset_pens, i]() {
                PreTurnEligibility scope(PenRange(reset_pens), i % 2 == 0 ? 0 : 4, Direction::Up);
                return scope.QualifiesThrough(i % 2 == 0 ? 3 : 11);
            }));
        }
        for (std::size_t i = 0; i < tasks.size(); ++i) {
            Check(tasks[i].get() == (i % 2U == 0U), "Concurrent ranges shared qualification state.");
        }
        std::cout << "{\"checks\":" << checks << ",\"random_inputs\":240,\"concurrent_ranges\":8}\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
