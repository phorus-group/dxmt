#include "../../src/d3d11/d3d11_measure.hpp"
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

static int failures = 0;

static void expect(bool condition, const std::string &what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what.c_str());
    failures++;
  }
}

class MemoryFiles final : public dxmt::MeasureFiles {
public:
  std::map<std::string, std::string> files;
  void Append(const std::string &path, const std::string &text) override { files[path] += text; }
  void Write(const std::string &path, const std::string &text) override { files[path] = text; }
  std::string Read(const std::string &path) override { return files.count(path) ? files[path] : ""; }
  bool Exists(const std::string &path) override { return files.count(path) > 0; }
  void Remove(const std::string &path) override { files.erase(path); }
};

static const std::string folder = "C:\\measure";
static const std::string samples = folder + "\\game.exe.samples";
static const std::string state = folder + "\\game.exe.state";
static const std::string result = folder + "\\game.exe.txt";
static const std::string start = folder + "\\game.exe.start";
static const std::string heavier = folder + "\\game.exe.heavier";

struct Game {
  dxmt::Measure measure;
  MemoryFiles files;
  dxmt::MeasureSurface surface{1728, 1117, 3456, 2234, 3456, 2234, 1152, 745};
  double now = 100;
  uint64_t gpu = 0;
  double gpu_ms = 5;

  explicit Game(double limit = 0, double passes = 0, double known_fps = 0, double known_gpu = 0) {
    measure.Start({folder, "game.exe", "1/2", limit, passes, known_fps, known_gpu}, now, files);
  }

  void Second(int fps, uint32_t passes = 18, bool front = true, double length = 1.0) {
    for (int frame = 1; frame <= fps; frame++) {
      double at = frame == fps ? now + length : now + length * frame / fps * 0.99999;
      gpu += uint64_t(gpu_ms * 1e6);
      measure.Frame(at, passes, gpu, [front] { return front; }, surface, files);
    }
    now += length;
  }

  void Seconds(int count, int fps, uint32_t passes = 18) {
    for (int second = 0; second < count; second++)
      Second(fps, passes);
  }

  size_t Samples() {
    std::stringstream stream(files.files[samples]);
    size_t count = 0;
    for (std::string line; std::getline(stream, line);)
      count++;
    return count;
  }

  std::string Field(const std::string &name, const std::string &file = state) {
    std::stringstream stream(files.files[file]);
    for (std::string line; std::getline(stream, line);)
      if (line.rfind(name + " ", 0) == 0)
        return line.substr(name.size() + 1);
    return "";
  }
};

int main() {
  {
    Game game;
    game.Second(60);
    expect(game.files.files[samples] == "1 60.0 18.00 5.00 16.7 1 0 0 1728x1117 1152x745\n",
           "the first sample has second, frame rate, passes, GPU time, longest frame, heavy, counted, stage, size and scene, got " +
               game.files.files[samples]);
    expect(game.Field("phase") == "start", "the state starts in the wait phase");
    expect(game.Field("size") == "1728x1117" && game.Field("output") == "3456x2234", "the state has the sizes");
  }

  {
    Game game;
    game.Seconds(60, 60);
    expect(game.Field("phase") == "measure", "60 steady seconds start the measuring, phase " + game.Field("phase"));
    game.Seconds(29, 60);
    expect(!game.files.Exists(result), "29 measured seconds write no result");
    game.Second(60);
    expect(game.Field("phase") == "done", "three windows that agree end it, phase " + game.Field("phase"));
    expect(game.Field("fps", result) == "60.0", "the result has the frame rate, got " + game.Field("fps", result));
    expect(game.Field("gpu", result) == "5.00", "the result has the GPU time of a frame, got " + game.Field("gpu", result));
    expect(game.Field("seconds", result) == "30", "the result says how long it counted, got " + game.Field("seconds", result));
    expect(game.Field("size", result) == "1728x1117" && game.Field("scale", result) == "1/2", "the result has the size that was drawn and the scale");
    expect(game.Field("scene", result) == "1152x745", "the result has the size of the 3D scene, got " + game.Field("scene", result));
  }

  {
    Game game;
    game.gpu_ms = 8;
    game.Seconds(90, 58, 20);
    expect(game.Field("fps", result) == "58.0", "a title screen is measured when the player stays in it");
    game.files.Remove(result);
    game.Seconds(60, 58, 20);
    expect(!game.files.Exists(result), "the same scene is not measured twice");
    game.gpu_ms = 55;
    game.Second(1, 20, true, 4.0);
    game.Seconds(11, 18, 80);
    expect(game.Field("phase") == "done", "ten seconds of a heavier scene do not start it again, phase " + game.Field("phase"));
    game.Seconds(10, 18, 80);
    expect(game.Field("phase") == "measure", "twenty seconds of a heavier scene do, phase " + game.Field("phase"));
    game.Seconds(30, 18, 80);
    expect(game.Field("fps", result) == "18.0" && game.Field("gpu", result) == "55.00", "the heavier scene replaces the title screen, got " +
                                                                                             game.Field("fps", result));
    game.files.Remove(result);
    game.gpu_ms = 9;
    game.Seconds(60, 60, 20);
    expect(!game.files.Exists(result), "a lighter scene later changes nothing");
  }

  {
    Game game(0, 0, 60.3, 16.5);
    game.gpu_ms = 16.6;
    game.Seconds(120, 60, 78);
    expect(game.files.files.empty(), "later play as heavy as the calibration writes nothing");
    game.gpu_ms = 30;
    game.Seconds(21, 33, 90);
    expect(game.Field("fps", heavier) == "33.0" && game.Field("gpu", heavier) == "30.00", "later play that is much heavier is written once, got " +
                                                                                              game.files.Read(heavier));
    game.files.Remove(heavier);
    game.Seconds(60, 33, 90);
    expect(game.files.files.empty(), "and not again in the same session");
  }

  {
    Game game;
    game.Seconds(60, 100);
    game.Seconds(10, 100);
    game.Seconds(10, 80);
    game.Seconds(20, 80);
    expect(game.Field("fps", result) == "80.0", "a window that differs is left out, got " + game.Field("fps", result));
  }

  {
    Game game(57);
    game.Seconds(60, 58);
    game.Seconds(30, 58);
    expect(!game.files.Exists(result), "near the limit three windows are not enough");
    expect(game.Field("window") == "3 6", "near the limit six windows are wanted, got " + game.Field("window"));
    game.Seconds(30, 58);
    expect(game.Field("seconds", result) == "60", "near the limit it counts 60 seconds, got " + game.Field("seconds", result));
  }

  {
    Game game;
    game.Seconds(60, 60);
    for (int window = 0; window < 18; window++)
      game.Seconds(10, window % 2 ? 40 : 60);
    expect(game.Field("steady", result) == "0", "a frame rate that keeps moving is marked");
    expect(game.Field("fps", result) == "50.0", "then the middle windows decide, got " + game.Field("fps", result));
  }

  {
    Game game;
    game.Seconds(60, 60);
    game.Seconds(5, 60);
    game.Second(60, 18, false);
    expect(game.Field("paused") == "1", "in the background it is paused");
    game.Second(60);
    game.Seconds(29, 60);
    expect(!game.files.Exists(result), "a pause starts the window again");
    game.Second(60);
    expect(game.files.Exists(result), "and ten seconds later it ends");
  }

  {
    Game game;
    game.Seconds(60, 60, 18);
    game.Seconds(5, 60, 18);
    game.Seconds(20, 100, 2);
    expect(!game.files.Exists(result) && game.Field("window") == "0 3", "a menu is not counted, window " + game.Field("window"));
  }

  {
    Game game;
    game.files.Write(start, "");
    game.Seconds(120, 60, 1);
    expect(!game.files.Exists(result), "a screen drawn in one render pass, such as an error message, never gives a result");
  }

  {
    Game game(0, 40);
    game.Seconds(90, 60, 18);
    expect(game.Field("phase") == "steady", "a place much lighter than the one before is not measured, phase " + game.Field("phase"));
    game.Seconds(20, 60, 30);
    expect(game.Field("phase") == "measure", "a place as busy is, phase " + game.Field("phase"));
  }

  {
    Game game;
    game.Seconds(40, 60);
    game.files.Write(start, "");
    game.Second(60);
    expect(game.Field("phase") == "measure", "a start request begins measuring, phase " + game.Field("phase"));
    expect(!game.files.Exists(start), "the start request is removed once read");
  }

  {
    Game game;
    game.Seconds(41, 60);
    game.Second(80);
    game.Second(60);
    game.Seconds(19, 60);
    expect(game.Field("steady") == "19 20" && game.Field("phase") == "steady", "19 steady seconds, steady " + game.Field("steady"));
    game.Second(1, 18, true, 3.0);
    game.Second(60);
    game.Second(60);
    expect(game.Field("steady") == "1 20", "the steady count starts again after a long frame, steady " + game.Field("steady"));
  }

  {
    Game game;
    game.Seconds(70, 60);
    game.surface = {2304, 1489, 3456, 2234, 3456, 2234};
    game.measure.Resized();
    game.Second(60);
    expect(game.Field("phase") == "steady" && game.Field("window") == "0 3", "a new size starts again, phase " + game.Field("phase"));
  }

  {
    dxmt::PlayLoad load;
    for (int second = 0; second < 4; second++)
      load.Heavy(100.0);
    expect(load.Heavy(10.0), "before the first 10 seconds are seen, a burst does not set the level");
  }

  if (failures)
    return 1;
  std::printf("PASS\n");
  return 0;
}
