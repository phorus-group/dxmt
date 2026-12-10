/*
 * Copyright 2026 Phorus Group
 *
 * This library is free software; you can redistribute it and/or modify it under the terms of the
 * GNU Lesser General Public License as published by the Free Software Foundation; either version
 * 2.1 of the License, or (at your option) any later version.
 */
#pragma once

#include "d3d11_play_load.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>
#include <vector>

namespace dxmt {

class MeasureFiles {
public:
  virtual ~MeasureFiles() = default;
  virtual void Append(const std::string &path, const std::string &text) = 0;
  virtual void Write(const std::string &path, const std::string &text) = 0;
  virtual std::string Read(const std::string &path) = 0;
  virtual bool Exists(const std::string &path) = 0;
  virtual void Remove(const std::string &path) = 0;
};

struct MeasureSurface {
  bool upscale = false;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t output_width = 0;
  uint32_t output_height = 0;
};

inline std::string MeasureFolder(const std::string &path, const std::string &apps, const std::string &steam_app) {
  if (apps.empty())
    return path;
  if (steam_app.empty())
    return std::string();
  size_t start = 0;
  while (start <= apps.size()) {
    size_t end = apps.find(',', start);
    if (apps.substr(start, end == std::string::npos ? std::string::npos : end - start) == steam_app)
      return path + "\\" + steam_app;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return std::string();
}

class Measure {
public:
  bool Active() const { return !path_.empty(); }
  bool Plain() const { return plain_.load(std::memory_order_relaxed); }
  bool Off() const { return off_.load(std::memory_order_relaxed); }

  void Start(const std::string &path, double keep, const std::string &exe, double now, MeasureFiles &files) {
    path_ = path;
    keep_ = keep;
    exe_ = exe;
    if (!started_) {
      second_start_ = now;
      started_ = true;
    }
    ReadMeasurement(files);
  }

  void Resized() {
    if (step_ < 0)
      return;
    step_ = -1;
    steady_seconds_ = 0;
    plain_ = false;
  }

  template <typename InFront>
  void Frame(double now, uint32_t render_passes, InFront &&in_front, const MeasureSurface &surface, MeasureFiles &files) {
    if (path_.empty() || done_)
      return;
    frames_++;
    passes_ += render_passes;
    double elapsed = now - second_start_;
    if (elapsed < 1.0)
      return;
    double fps = frames_ / elapsed;
    double passes = double(passes_) / frames_;
    frames_ = 0;
    passes_ = 0;
    second_start_ = now;
    if (Take(".stop", files)) {
      step_ = -1;
      plain_ = false;
      done_ = true;
      files.Remove(File(".state"));
      return;
    }
    if (Take(".start", files) && step_ < 0)
      StartComparison(surface, files);
    bool front = in_front();
    int measurement = int(runs_.size()) + failed_ + 1;
    bool metalfx = surface.upscale && !Plain() && !Off();
    int step = -1;
    bool heavy = false, steady = false, counted = false;
    current_fps_ = fps;
    if (!front || elapsed > 2.0) {
      paused_ = !front;
      resume_ = true;
      steady_seconds_ = 0;
      window_second_ = 0;
      window_fps_ = 0;
      window_passes_ = 0;
      step = front ? -2 : -1;
    } else if (resume_) {
      paused_ = false;
      resume_ = false;
      last_fps_ = fps;
      step = -2;
    } else if (step_ < 0) {
      WaitForPlay(fps, passes, surface, files);
      step = 0;
      heavy = last_heavy_;
      steady = last_steady_;
      counted = heavy && steady;
    } else {
      step = step_ + 1;
      counted = window_second_ > 0;
      CompareSecond(fps, passes, surface, files);
    }
    sample_second_++;
    files.Append(File(".samples"), std::format("{} {:.1f} {:.2f} {} {} {} {} {} {}\n", sample_second_, fps, passes, metalfx ? 1 : 0,
                                               heavy ? 1 : 0, steady ? 1 : 0, counted ? 1 : 0, measurement, step));
    WriteStatus(files);
  }

private:
  struct Run {
    double with;
    double without;
    bool keep;
    double fps[4];
  };

  std::string File(const char *extension) const { return path_ + "\\" + exe_ + extension; }

  bool Take(const char *extension, MeasureFiles &files) {
    std::string path = File(extension);
    if (!files.Exists(path))
      return false;
    files.Remove(path);
    return true;
  }

  void WriteStatus(MeasureFiles &files) {
    std::string path = File(".state");
    bool stopped = failed_ >= 6;
    if (done_ && !stopped && decision_.empty()) {
      files.Remove(path);
      return;
    }
    const char *phase = stopped ? "stopped" : done_ ? "done" : step_ >= 0 ? "measure" : play_seconds_ < 60 ? "start" : "steady";
    size_t kept = std::count_if(runs_.begin(), runs_.end(), [](auto &run) { return run.keep; });
    std::string text = std::format(
        "phase {}\npaused {}\nwait {} 60\nsteady {} 20\nwindow {} 4\nsecond {} 6\nrun {}\nfailed {} 6\nagreed {} 2\n", phase,
        paused_ ? 1 : 0, std::min(play_seconds_, 60), std::min(steady_seconds_, 20), std::max(step_ + 1, 0), window_second_,
        runs_.size() + failed_ + (step_ >= 0 ? 1 : 0), failed_, std::max(kept, runs_.size() - kept)
    );
    if (!reason_.empty())
      text += "reason " + reason_ + "\n";
    text += std::format("keep {:.2f}\nfps {:.1f}\n", keep_, current_fps_);
    text += history_;
    if (!decision_.empty())
      text += decision_;
    files.Write(path, text);
  }

  void WaitForPlay(double fps, double passes, const MeasureSurface &surface, MeasureFiles &files) {
    play_seconds_++;
    bool heavy = load_.Heavy(passes);
    bool steady = last_fps_ > 0 && std::abs(fps - last_fps_) <= last_fps_ * 0.1;
    last_fps_ = fps;
    last_heavy_ = heavy;
    last_steady_ = steady;
    steady_seconds_ = heavy && steady ? steady_seconds_ + 1 : 0;
    if (steady_seconds_ < 20 || play_seconds_ < 60)
      return;
    StartComparison(surface, files);
  }

  void StartComparison(const MeasureSurface &surface, MeasureFiles &files) {
    if (!surface.upscale) {
      files.Write(File(".txt"), std::format("full {}x{}\n", surface.width, surface.height));
      decision_ = std::format("decision full {}x{}\n", surface.width, surface.height);
      done_ = true;
      return;
    }
    step_ = 0;
    window_second_ = 0;
    window_fps_ = 0;
    window_passes_ = 0;
    plain_ = false;
  }

  void CompareSecond(double fps, double passes, const MeasureSurface &surface, MeasureFiles &files) {
    if (window_second_++ > 0) {
      window_fps_ += fps / 5;
      window_passes_ += passes / 5;
    }
    if (window_second_ <= 5)
      return;
    fps_[step_] = window_fps_;
    window_passes_all_[step_] = window_passes_;
    window_second_ = 0;
    window_fps_ = 0;
    window_passes_ = 0;
    if (step_ < 3) {
      step_++;
      plain_ = step_ == 1 || step_ == 2;
      return;
    }
    step_ = -1;
    plain_ = false;
    steady_seconds_ = 0;
    auto close = [](double a, double b, double within) { return std::abs(a - b) <= std::max(a, b) * within; };
    double low = *std::min_element(window_passes_all_, window_passes_all_ + 4);
    double high = *std::max_element(window_passes_all_, window_passes_all_ + 4);
    bool steady = close(fps_[0], fps_[3], 0.1) && close(fps_[1], fps_[2], 0.1);
    bool clean = steady && close(low, high, 0.25);
    int number = int(runs_.size()) + failed_ + 1;
    std::string numbers = std::format(
        "{:.1f} {:.1f} {:.1f} {:.1f} {:.2f} {:.2f} {:.2f} {:.2f}", fps_[0], fps_[1], fps_[2], fps_[3], window_passes_all_[0],
        window_passes_all_[1], window_passes_all_[2], window_passes_all_[3]
    );
    if (!clean) {
      history_ += std::format("measurement {} {} {}\n", number, steady ? "scene" : "fps", numbers);
      reason_ = steady ? "scene" : "fps";
      if (++failed_ >= 6)
        done_ = true;
      return;
    }
    double with = (fps_[0] + fps_[3]) / 2, without = (fps_[1] + fps_[2]) / 2;
    bool keep = with >= without * keep_;
    history_ += std::format("measurement {} kept {} {}\n", number, numbers, keep ? "on" : "off");
    runs_.push_back({with, without, keep, {fps_[0], fps_[1], fps_[2], fps_[3]}});
    size_t agreeing = std::count_if(runs_.begin(), runs_.end(), [keep](auto &run) { return run.keep == keep; });
    if (agreeing < 2)
      return;
    double sum_with = 0, sum_without = 0;
    for (auto &run : runs_) {
      if (run.keep == keep) {
        sum_with += run.with;
        sum_without += run.without;
      }
    }
    done_ = true;
    off_ = !keep;
    decision_ = std::format("decision {} {:.1f} {:.1f}\n", keep ? "on" : "off", sum_with / agreeing, sum_without / agreeing);
    std::string runs;
    for (auto &run : runs_)
      runs += std::format("run {:.1f} {:.1f} {:.1f} {:.1f}\n", run.fps[0], run.fps[1], run.fps[2], run.fps[3]);
    files.Write(
        File(".txt"), std::format(
                          "input {}x{}\noutput {}x{}\non {:.1f}\noff {:.1f}\nruns {}\n{}", surface.width, surface.height,
                          surface.output_width, surface.output_height, sum_with / agreeing, sum_without / agreeing, runs_.size(), runs
                      )
    );
  }

  void ReadMeasurement(MeasureFiles &files) {
    if (path_.empty())
      return;
    std::string text = files.Read(File(".txt"));
    if (text.empty())
      return;
    double with = -1, without = -1;
    size_t start = 0;
    while (start < text.size()) {
      size_t end = text.find('\n', start);
      std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
      std::sscanf(line.c_str(), "on %lf", &with);
      std::sscanf(line.c_str(), "off %lf", &without);
      if (line.rfind("full", 0) == 0)
        done_ = true;
      if (end == std::string::npos)
        break;
      start = end + 1;
    }
    if (with >= 0 && without >= 0) {
      done_ = true;
      off_ = with < without * keep_;
    }
  }

  std::string path_;
  std::string exe_;
  double keep_ = 0.97;
  bool started_ = false;
  double second_start_ = 0;
  int step_ = -1;
  std::atomic<bool> plain_ = false;
  std::atomic<bool> off_ = false;
  bool done_ = false;
  uint32_t frames_ = 0;
  uint64_t passes_ = 0;
  PlayLoad load_;
  double last_fps_ = 0;
  int steady_seconds_ = 0;
  int window_second_ = 0;
  double window_fps_ = 0;
  double window_passes_ = 0;
  double window_passes_all_[4] = {};
  int failed_ = 0;
  std::string reason_;
  int play_seconds_ = 0;
  bool paused_ = false;
  bool resume_ = false;
  double fps_[4] = {};
  std::vector<Run> runs_;
  double current_fps_ = 0;
  bool last_heavy_ = false;
  bool last_steady_ = false;
  int sample_second_ = 0;
  std::string history_;
  std::string decision_;
};

} // namespace dxmt
