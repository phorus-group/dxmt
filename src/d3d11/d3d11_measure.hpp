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
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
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
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t window_width = 0;
  uint32_t window_height = 0;
  uint32_t screen_width = 0;
  uint32_t screen_height = 0;
  uint32_t scene_width = 0;
  uint32_t scene_height = 0;
};

struct MeasureOptions {
  std::string path;
  std::string exe;
  std::string scale;
  double limit = 0;
  double passes = 0;
  double known_fps = 0;
  double known_gpu = 0;
};

class Measure {
public:
  static constexpr double kLeastPasses = 2;
  static constexpr int kPlaySeconds = 60;
  static constexpr int kSteadySeconds = 20;
  static constexpr int kWindowSeconds = 10;
  static constexpr int kWindows = 3;
  static constexpr int kWindowsNearLimit = 6;
  static constexpr int kMostWindows = 18;

  bool Active() const { return !options_.path.empty() && !done_; }

  void Start(const MeasureOptions &options, double now, MeasureFiles &files) {
    options_ = options;
    if (options_.path.empty())
      return;
    if (!started_) {
      started_ = true;
      second_start_ = last_frame_ = now;
      load_.Expect(options_.passes);
    }
    if (options_.known_gpu > 0 && !quiet_) {
      quiet_ = finished_ = true;
      result_fps_ = options_.known_fps;
      result_gpu_ = options_.known_gpu;
    }
    if (!finished_ && !files.Read(File(".txt")).empty())
      done_ = true;
  }

  void Resized() {
    Again();
    watched_.clear();
    finished_ = quiet_;
    measuring_ = false;
    steady_seconds_ = 0;
    ClearWindow();
  }

  template <typename InFront>
  void Frame(double now, uint32_t render_passes, uint64_t gpu_busy_ns, InFront &&in_front, const MeasureSurface &surface,
             MeasureFiles &files) {
    if (!Active())
      return;
    frames_++;
    passes_ += render_passes;
    intervals_.push_back(float(now - last_frame_));
    last_frame_ = now;
    double elapsed = now - second_start_;
    if (elapsed < 1.0)
      return;
    Second second;
    second.length = elapsed;
    second.frames = frames_;
    second.fps = frames_ / elapsed;
    second.passes = double(passes_) / frames_;
    second.gpu = double(gpu_busy_ns - last_gpu_) / 1e6;
    second.intervals = std::move(intervals_);
    frames_ = 0;
    passes_ = 0;
    intervals_.clear();
    second_start_ = now;
    last_gpu_ = gpu_busy_ns;
    surface_ = surface;
    current_ = second.fps;
    if (quiet_) {
      Sort(second, in_front());
      if (measuring_) {
        files.Write(File(".heavier"), std::format("fps {:.1f}\ngpu {:.2f}\n", heavier_fps_, heavier_gpu_));
        done_ = true;
      }
      return;
    }
    if (Take(".stop", files)) {
      done_ = true;
      files.Remove(File(".state"));
      return;
    }
    if (Take(".start", files) && !measuring_ && !finished_)
      measuring_ = true;
    Sort(second, in_front());
    number_++;
    files.Append(File(".samples"),
                 std::format("{} {:.1f} {:.2f} {:.2f} {:.1f} {} {} {} {}x{} {}x{}\n", number_, second.fps, second.passes,
                             second.gpu / second.frames, *std::max_element(second.intervals.begin(), second.intervals.end()) * 1000,
                             last_heavy_ ? 1 : 0, last_counted_ ? 1 : 0, last_stage_, surface.width, surface.height,
                             surface.scene_width, surface.scene_height));
    if (!finished_ && (windows_.size() >= Wanted() || history_.size() >= kMostWindows))
      Finish(files);
    WriteStatus(files);
  }

private:
  struct Second {
    double length = 0;
    uint32_t frames = 0;
    double fps = 0;
    double passes = 0;
    double gpu = 0;
    std::vector<float> intervals;
  };

  struct Window {
    double fps = 0;
    double passes = 0;
    double gpu = 0;
    std::vector<float> intervals;
  };

  std::string File(const char *extension) const { return options_.path + "\\" + options_.exe + extension; }

  bool Take(const char *extension, MeasureFiles &files) {
    std::string path = File(extension);
    if (!files.Exists(path))
      return false;
    files.Remove(path);
    return true;
  }

  void Sort(const Second &second, bool front) {
    last_heavy_ = last_counted_ = false;
    paused_ = !front;
    if (!front || second.length > 2.0) {
      resume_ = true;
      steady_seconds_ = 0;
      ClearWindow();
      last_stage_ = front ? -2 : -1;
      return;
    }
    if (resume_) {
      resume_ = false;
      last_fps_ = second.fps;
      last_stage_ = -2;
      return;
    }
    last_heavy_ = load_.Heavy(second.passes) && second.passes >= kLeastPasses;
    bool steady = last_fps_ > 0 && std::abs(second.fps - last_fps_) <= last_fps_ * 0.1;
    last_fps_ = second.fps;
    if (!measuring_ && !finished_) {
      last_stage_ = 0;
      play_seconds_++;
      last_counted_ = last_heavy_ && steady;
      steady_seconds_ = last_counted_ ? steady_seconds_ + 1 : 0;
      if (steady_seconds_ >= kSteadySeconds && play_seconds_ >= kPlaySeconds)
        measuring_ = true;
      return;
    }
    last_stage_ = finished_ ? -3 : int(history_.size()) + 1;
    if (!last_heavy_) {
      ClearWindow();
      return;
    }
    last_counted_ = !finished_;
    window_seconds_++;
    window_length_ += second.length;
    if (!finished_)
      AddScene(second.length);
    window_frames_ += second.frames;
    window_passes_ += second.passes * second.frames;
    window_gpu_ += second.gpu;
    window_.intervals.insert(window_.intervals.end(), second.intervals.begin(), second.intervals.end());
    if (window_seconds_ < kWindowSeconds)
      return;
    window_.fps = window_frames_ / window_length_;
    window_.passes = window_passes_ / window_frames_;
    window_.gpu = window_gpu_ / window_frames_;
    if (finished_) {
      Watch();
      return;
    }
    history_.push_back(window_);
    windows_.push_back(std::move(window_));
    ClearWindow();
    while (!Agree())
      windows_.erase(windows_.begin());
  }

  void Watch() {
    watched_.push_back(std::move(window_));
    ClearWindow();
    if (watched_.size() > 2)
      watched_.erase(watched_.begin());
    bool heavier = watched_.size() == 2 && Apart(watched_, &Window::fps) <= 0.05 && std::all_of(watched_.begin(), watched_.end(), [this](auto &window) {
                     return window.gpu >= result_gpu_ * 1.2 || window.fps <= result_fps_ * 0.9;
                   });
    if (!heavier)
      return;
    heavier_fps_ = watched_.back().fps;
    heavier_gpu_ = watched_.back().gpu;
    Again();
    watched_.clear();
    finished_ = false;
    measuring_ = true;
  }

  void Again() {
    windows_.clear();
    history_.clear();
    scenes_.clear();
  }

  void ClearWindow() {
    window_ = {};
    window_seconds_ = 0;
    window_length_ = 0;
    window_frames_ = 0;
    window_passes_ = 0;
    window_gpu_ = 0;
  }

  static double Apart(const std::vector<Window> &windows, double Window::*value) {
    double low = windows[0].*value, high = low;
    for (auto &window : windows) {
      low = std::min(low, window.*value);
      high = std::max(high, window.*value);
    }
    return high > 0 ? (high - low) / high : 0;
  }

  bool Agree() const {
    return windows_.size() < 2 || (Apart(windows_, &Window::fps) <= 0.05 && Apart(windows_, &Window::passes) <= 0.25);
  }

  double Average(double Window::*value) const {
    double sum = 0;
    for (auto &window : windows_)
      sum += window.*value;
    return windows_.empty() ? 0 : sum / windows_.size();
  }

  bool NearLimit() const {
    if (options_.limit <= 0 || windows_.empty())
      return false;
    double fps = Average(&Window::fps);
    return std::abs(fps - options_.limit) <= std::max(options_.limit * 0.05, fps * Apart(windows_, &Window::fps));
  }

  size_t Wanted() const { return NearLimit() ? kWindowsNearLimit : kWindows; }

  void Finish(MeasureFiles &files) {
    bool agree = windows_.size() >= kWindows;
    if (!agree) {
      windows_ = history_;
      std::sort(windows_.begin(), windows_.end(), [](auto &a, auto &b) { return a.fps < b.fps; });
      windows_.erase(windows_.end() - windows_.size() / 4, windows_.end());
      windows_.erase(windows_.begin(), windows_.begin() + history_.size() / 4);
    }
    std::vector<float> intervals;
    for (auto &window : windows_)
      intervals.insert(intervals.end(), window.intervals.begin(), window.intervals.end());
    std::sort(intervals.begin(), intervals.end(), std::greater<float>());
    size_t slow = std::max<size_t>(intervals.size() / 100, 1);
    double slowest = 0;
    for (size_t i = 0; i < slow; i++)
      slowest += intervals[i];
    std::string text = std::format(
        "{}fps {:.1f}\nlow {:.1f}\nlongest {:.1f}\ngpu {:.2f}\npasses {:.2f}\nspread {:.1f}\nsteady {}\nseconds {}\n", Sizes(),
        Average(&Window::fps), slow / slowest, intervals[0] * 1000.0, Average(&Window::gpu), Average(&Window::passes),
        Apart(windows_, &Window::fps) * 100, agree ? 1 : 0, windows_.size() * kWindowSeconds
    );
    files.Write(File(".txt"), text + Windows());
    result_fps_ = Average(&Window::fps);
    result_gpu_ = Average(&Window::gpu);
    finished_ = true;
    measuring_ = false;
  }

  std::string Sizes() const {
    return std::format("scale {}\nsize {}x{}\noutput {}x{}\nscreen {}x{}\nscene {}x{}\n", options_.scale.empty() ? "1/1" : options_.scale, surface_.width, surface_.height, surface_.window_width,
                       surface_.window_height, surface_.screen_width, surface_.screen_height,
                       Scene().width, Scene().height);
  }

  struct SceneTime {
    uint32_t width = 0;
    uint32_t height = 0;
    double seconds = 0;
  };

  void AddScene(double seconds) {
    if (!surface_.scene_width)
      return;
    for (auto &scene : scenes_)
      if (scene.width == surface_.scene_width && scene.height == surface_.scene_height) {
        scene.seconds += seconds;
        return;
      }
    scenes_.push_back({surface_.scene_width, surface_.scene_height, seconds});
  }

  SceneTime Scene() const {
    SceneTime most;
    for (auto &scene : scenes_)
      if (scene.seconds > most.seconds)
        most = scene;
    return most;
  }

  std::string Windows() const {
    std::string text;
    for (auto &window : history_)
      text += std::format("window {:.1f} {:.2f} {:.2f}\n", window.fps, window.passes, window.gpu);
    return text;
  }

  void WriteStatus(MeasureFiles &files) {
    const char *phase = finished_ ? "done" : measuring_ ? "measure" : play_seconds_ < kPlaySeconds ? "start" : "steady";
    size_t wanted = finished_ ? windows_.size() : Wanted();
    files.Write(File(".state"), std::format("phase {}\npaused {}\nwait {} {}\nsteady {} {}\nwindow {} {}\nsecond {} {}\nnow {:.1f}\n{}{}",
                                            phase, paused_ ? 1 : 0, std::min(play_seconds_, kPlaySeconds), kPlaySeconds,
                                            std::min(steady_seconds_, kSteadySeconds), kSteadySeconds, windows_.size(), wanted,
                                            window_seconds_, kWindowSeconds, current_, Sizes(), Windows()));
  }

  MeasureOptions options_;
  bool started_ = false;
  bool done_ = false;
  bool finished_ = false;
  double result_fps_ = 0;
  double result_gpu_ = 0;
  std::vector<Window> watched_;
  bool quiet_ = false;
  double heavier_fps_ = 0;
  double heavier_gpu_ = 0;
  bool measuring_ = false;
  bool paused_ = false;
  bool resume_ = false;
  double second_start_ = 0;
  double last_frame_ = 0;
  uint64_t last_gpu_ = 0;
  uint32_t frames_ = 0;
  uint64_t passes_ = 0;
  std::vector<float> intervals_;
  MeasureSurface surface_;
  PlayLoad load_;
  double last_fps_ = 0;
  double current_ = 0;
  int play_seconds_ = 0;
  int steady_seconds_ = 0;
  int number_ = 0;
  bool last_heavy_ = false;
  bool last_counted_ = false;
  int last_stage_ = 0;
  Window window_;
  int window_seconds_ = 0;
  double window_length_ = 0;
  double window_frames_ = 0;
  double window_passes_ = 0;
  double window_gpu_ = 0;
  std::vector<Window> windows_;
  std::vector<Window> history_;
  std::vector<SceneTime> scenes_;
};

} // namespace dxmt
