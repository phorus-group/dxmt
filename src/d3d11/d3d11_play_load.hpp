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
  void Expect(double passes) { peak_ = passes; }

  bool Heavy(double passes) {
    recent_[next_] = passes;
    next_ = (next_ + 1) % 10;
    seen_ = std::min(seen_ + 1, 10);
    if (seen_ == 10) {
      double sorted[10];
      std::copy(recent_, recent_ + 10, sorted);
      std::sort(sorted, sorted + 10);
      peak_ = std::max(peak_, sorted[6]);
    }
    return passes >= 1 && passes >= peak_ / 2;
  }

private:
  double recent_[10] = {};
  int next_ = 0;
  int seen_ = 0;
  double peak_ = 0;
};

} // namespace dxmt
