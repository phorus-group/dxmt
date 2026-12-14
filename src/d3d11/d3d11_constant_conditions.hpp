#pragma once

#include "airconv_public.h"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace dxmt {

constexpr uint32_t kMaxConstantConditions = 64;
constexpr uint32_t kMinBytecodeForConstantConditions = 32768;
constexpr uint32_t kMaxPixelShaderVersions = 16;
constexpr uint32_t kMaxTrackedPixelShaderVersions = 32;
constexpr uint32_t kUsesBeforePixelShaderVersion = 30;

inline bool
EvaluateConstantCondition(uint32_t predicate, uint32_t left, uint32_t right) {
  constexpr uint32_t kFirstIntegerPredicate = 32;
  if (predicate < kFirstIntegerPredicate) {
    float x, y;
    std::memcpy(&x, &left, 4);
    std::memcpy(&y, &right, 4);
    if (std::fpclassify(x) == FP_SUBNORMAL)
      x = 0;
    if (std::fpclassify(y) == FP_SUBNORMAL)
      y = 0;
    uint32_t relation = std::isnan(x) || std::isnan(y) ? 8 : x < y ? 4 : x > y ? 2 : 1;
    return predicate & relation;
  }
  auto signed_left = (int32_t)left, signed_right = (int32_t)right;
  switch (predicate) {
  case 32:
    return left == right;
  case 33:
    return left != right;
  case 34:
    return left > right;
  case 35:
    return left >= right;
  case 36:
    return left < right;
  case 37:
    return left <= right;
  case 38:
    return signed_left > signed_right;
  case 39:
    return signed_left >= signed_right;
  case 40:
    return signed_left < signed_right;
  default:
    return signed_left <= signed_right;
  }
}

} // namespace dxmt
