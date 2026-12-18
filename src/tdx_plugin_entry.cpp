#include "tdx_segment/tdx_segment.hpp"
#include "tdx_segment/pen_formula.hpp"
#include "PluginTCalcFunc.h"

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>
#include <type_traits>

namespace {

static_assert(sizeof(int) == 4U, "TongdaXin ABI requires a 32-bit int.");
static_assert(sizeof(float) == 4U, "TongdaXin ABI requires a 32-bit float.");
static_assert(
    std::is_same_v<decltype(PluginTCalcFuncInfo::pCallFunc), pPluginFUNC>,
    "PluginTCalcFuncInfo::pCallFunc must use pPluginFUNC."
);

void WriteAtomicError(
    int data_len,
    float* output,
    std::uint16_t error_bit
) noexcept {
    if (data_len <= 0 || output == nullptr) {
        return;
    }
    std::fill(output, output + data_len, 0.0F);
    output[data_len - 1] = static_cast<float>(error_bit);
}

template<class View>
void InvokeCalculation(
    tdx_segment::CalculationResult (*calculate)(const View&), std::uint16_t error_bit,
    int data_len, float* output, float* endpoint_markers, float* highs, float* lows
) noexcept {
    if (data_len <= 0 || output == nullptr) {
        return;
    }
    try {
        const View input{data_len, endpoint_markers, highs, lows};
        const auto result = calculate(input);
        if (result.event_mask.size() != static_cast<std::size_t>(data_len)) {
            WriteAtomicError(data_len, output, error_bit);
            return;
        }
        std::copy(result.event_mask.begin(), result.event_mask.end(), output);
    } catch (...) {
        // Complete the calculation before writing; exceptions never cross the C ABI.
        WriteAtomicError(data_len, output, error_bit);
    }
}

void CalcInterfaceProbeV1(
    int data_len, float* output, float* endpoint_markers, float* highs, float* lows
) noexcept {
    InvokeCalculation(tdx_segment::CalculateInterfaceProbeV1, tdx_segment::ProbeInputError,
        data_len, output, endpoint_markers, highs, lows);
}

// Only bars through the last nonzero marker can be read by a pen.
// Keep one bounded, owned entry per DLL. No symbol, pointer or hash is
// assumed to identify a series. Contention falls back to full evaluation.
class LastSegmentPrefix {
    std::mutex mutex_;
    std::vector<float> data_;
    int count_ = 0;
public:
    bool TryRead(int n, float* out, const float* m, const float* h, const float* l) noexcept {
        try {
            std::unique_lock<std::mutex> guard(mutex_, std::try_to_lock);
            if (!guard || !count_ || count_ > n) return false;
            const auto bytes = sizeof(float) * count_;
            const float* p = data_.data();
            if (std::memcmp(m, p, bytes) || std::memcmp(h, p + count_, bytes)
                || std::memcmp(l, p + 2 * count_, bytes)) return false;
            for (int i = count_; i < n; ++i) {
                if (m[i] != 0 || !std::isfinite(h[i]) || !std::isfinite(l[i]) || h[i] < l[i])
                    return false;
            }
            std::memcpy(out, p + 3 * count_, bytes);
            std::fill(out + count_, out + n, 0.0F);
            return true;
        } catch (...) { return false; }
    }

    void Store(int n, const float* events, const float* m, const float* h, const float* l) noexcept {
        while (n && m[n-1] == 0) --n;
        if (!n) return;
        try {
            std::unique_lock<std::mutex> guard(mutex_, std::try_to_lock);
            if (!guard) return;
            if (data_.size() < 4U * n) data_.resize(4U * n);
            const auto bytes = sizeof(float) * n;
            float* p = data_.data();
            std::memcpy(p, m, bytes);
            std::memcpy(p + n, h, bytes);
            std::memcpy(p + 2*n, l, bytes);
            std::memcpy(p + 3*n, events, bytes);
            count_ = n;
        } catch (...) { /* caching is optional even under memory pressure */ }
    }
};

void CalcSegmentEventsV1(
    int data_len, float* output, float* endpoint_markers, float* highs, float* lows
) noexcept {
    if (data_len <= 0 || !output) return;
    if (!endpoint_markers || !highs || !lows || data_len > 16384) {
        InvokeCalculation(tdx_segment::CalculateSegmentEventsV1, tdx_segment::SegmentInputError,
            data_len, output, endpoint_markers, highs, lows);
        return;
    }
    try {
        static LastSegmentPrefix cache;
        if (cache.TryRead(data_len, output, endpoint_markers, highs, lows)) return;
        const auto result = tdx_segment::CalculateSegmentEventsV1(
            {data_len, endpoint_markers, highs, lows});
        if (result.event_mask.size() != static_cast<std::size_t>(data_len)) {
            WriteAtomicError(data_len, output, tdx_segment::SegmentInputError);
            return;
        }
        if (result.event_mask.back() < tdx_segment::SegmentInputError) {
            cache.Store(data_len, result.event_mask.data(), endpoint_markers, highs, lows);
        }
        std::copy(result.event_mask.begin(), result.event_mask.end(), output);
    } catch (...) {
        WriteAtomicError(data_len, output, tdx_segment::SegmentInputError);
    }
}

void CalcSegmentEventsV2(
    int data_len, float* output, float* endpoint_markers, float* highs, float* lows
) noexcept {
    InvokeCalculation(tdx_segment::CalculateSegmentEventsV2, tdx_segment::SegmentInputError,
        data_len, output, endpoint_markers, highs, lows);
}

void CalcPenContextV1(int length, float* output, float* closes, float* days, float* close_copy) noexcept {
    InvokeCalculation(tdx_segment::CalculatePenContextV1, tdx_segment::SegmentInputError,
        length, output, closes, days, close_copy);
}

void CalcPenFlagsV1(int length, float* output, float* highs, float* lows, float* context) noexcept {
    InvokeCalculation(tdx_segment::CalculatePenFlagsV1, tdx_segment::SegmentInputError,
        length, output, highs, lows, context);
}

}  // namespace

// 厂商规范要求所有回调都登记在这个全局数组中，并以 0 号项结束。
PluginTCalcFuncInfo g_CalcFuncSets[] = {
    {
        tdx_segment::kFormalSegmentFunctionId,
        &CalcSegmentEventsV1,
    },
    {
        tdx_segment::kRecoveryExperimentFunctionId,
        &CalcSegmentEventsV2,
    },
    {
        tdx_segment::kInterfaceProbeFunctionId,
        &CalcInterfaceProbeV1,
    },
    {tdx_segment::kPenContextFunctionId, &CalcPenContextV1},
    {tdx_segment::kPenFlagsFunctionId, &CalcPenFlagsV1},
    {0U, nullptr},
};

extern "C" BOOL RegisterTdxFunc(
    PluginTCalcFuncInfo** function_sets
) noexcept {
    if (function_sets == nullptr || *function_sets != nullptr) {
        return FALSE;
    }
    *function_sets = g_CalcFuncSets;
    return TRUE;
}
