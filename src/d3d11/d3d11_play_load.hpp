/*
 * Copyright 2026 Phorus Group
 *
 * This library is free software; you can redistribute it and/or modify it under the terms of the
 * GNU Lesser General Public License as published by the Free Software Foundation; either version
 * 2.1 of the License, or (at your option) any later version.
 */
#pragma once

#include <algorithm>

namespace dxmt {

class PlayLoad {
public:
  bool Heavy(double passes) {
    recent_[next_] = passes;
    next_ = (next_ + 1) % 5;
    seen_ = std::min(seen_ + 1, 5);
    double sorted[5];
    std::copy(recent_, recent_ + seen_, sorted);
    std::sort(sorted, sorted + seen_);
    peak_ = std::max(peak_, sorted[seen_ / 2]);
    return passes >= 1 && passes >= peak_ / 2;
  }

private:
  double recent_[5] = {};
  int next_ = 0;
  int seen_ = 0;
  double peak_ = 0;
};

} // namespace dxmt
