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

static const std::string folder = "C:\\tannin\\metalfx\\1";
static const std::string samples = folder + "\\game.exe.samples";
static const std::string state = folder + "\\game.exe.state";
static const std::string result = folder + "\\game.exe.txt";
static const std::string start = folder + "\\game.exe.start";

struct Game {
  dxmt::Measure measure;
  MemoryFiles files;
  dxmt::MeasureSurface surface{true, 1280, 720, 2560, 1440};
  double now = 100;

  Game() { measure.Start(folder, 0.97, "game.exe", now, files); }

  void Second(int fps, uint32_t passes, bool front = true, double length = 1.0) {
    for (int frame = 1; frame <= fps; frame++) {
      double at = frame == fps ? now + length : now + length * frame / fps * 0.999;
      measure.Frame(at, passes, [front] { return front; }, surface, files);
    }
    now += length;
  }

  std::vector<std::string> Samples() {
    std::vector<std::string> lines;
    std::stringstream stream(files.files[samples]);
    for (std::string line; std::getline(stream, line);)
      lines.push_back(line);
    return lines;
  }

  std::string Field(const std::string &name) {
    std::stringstream stream(files.files[state]);
    for (std::string line; std::getline(stream, line);)
      if (line.rfind(name + " ", 0) == 0)
        return line.substr(name.size() + 1);
    return "";
  }
};

static void PlaySteady(Game &game) {
  for (int second = 0; second < 60; second++)
    game.Second(60, 18);
}

static void StreakOf19(Game &game) {
  for (int second = 0; second < 41; second++)
    game.Second(60, 18);
  game.Second(80, 18);
  game.Second(60, 18);
  for (int second = 0; second < 19; second++)
    game.Second(60, 18);
  expect(game.Field("steady") == "19 20" && game.Field("phase") == "steady",
         "the streak has 19 steady seconds after 60 seconds of play, steady " + game.Field("steady"));
}

static void Compare(Game &game, int with, int without, uint32_t passes = 18) {
  int rates[4] = {with, without, without, with};
  for (int step = 0; step < 4; step++)
    for (int second = 0; second < 6; second++)
      game.Second(rates[step], passes);
}

int main() {
  {
    Game game;
    game.Second(60, 18);
    auto lines = game.Samples();
    expect(lines.size() == 1, "one sample is written for the first second");
    expect(lines.size() == 1 && lines[0] == "1 60.0 18.00 1 1 0 0 1 0",
           "the first sample has its second, frame rate, render passes, MetalFX, heavy, steady, counted, measurement and step, got " +
               (lines.empty() ? std::string() : lines[0]));
    expect(game.Field("phase") == "start", "the state starts in the wait phase");
  }

  {
    Game game;
    PlaySteady(game);
    expect(game.Field("phase") == "measure", "60 steady seconds start a measurement, phase " + game.Field("phase"));
    Compare(game, 100, 100);
    auto lines = game.Samples();
    std::vector<std::string> steps;
    for (size_t line = 60; line < lines.size(); line++) {
      std::stringstream fields(lines[line]);
      std::string second, fps, passes, metalfx, heavy, steady, counted, measurement, step;
      fields >> second >> fps >> passes >> metalfx >> heavy >> steady >> counted >> measurement >> step;
      steps.push_back(step + ":" + metalfx + ":" + counted);
    }
    std::vector<std::string> expected;
    for (int step = 1; step <= 4; step++)
      for (int second = 0; second < 6; second++)
        expected.push_back(std::to_string(step) + ":" + (step == 1 || step == 4 ? "1" : "0") + ":" + (second == 0 ? "0" : "1"));
    expect(steps == expected, "the samples go through steps 1 to 4, MetalFX on, off, off, on, with the first second of each step left out");
    expect(game.Field("measurement 1 kept").rfind("100.0 100.0 100.0 100.0", 0) == 0,
           "the first measurement ends with its four step averages, got " + game.Field("measurement 1 kept"));
    expect(game.Field("phase") == "steady", "after one kept measurement the next wait starts, phase " + game.Field("phase"));
    expect(!game.files.Exists(result), "one kept measurement writes no result");
    for (int second = 0; second < 20; second++)
      game.Second(60, 18);
    expect(game.Field("phase") == "measure", "20 steady seconds start the second measurement, phase " + game.Field("phase"));
    Compare(game, 100, 100);
    expect(game.Field("decision") == "on 100.0 100.0", "two kept measurements that agree end with a decision, got " + game.Field("decision"));
    expect(game.Field("phase") == "done", "the state says done, phase " + game.Field("phase"));
    expect(game.files.Read(result).find("on 100.0\noff 100.0\nruns 2\n") != std::string::npos,
           "the result file has both averages and the number of runs, got " + game.files.Read(result));
    size_t before = game.Samples().size();
    game.Second(60, 18);
    expect(game.Samples().size() == before, "no sample is written after the decision");
  }

  {
    Game game;
    for (int second = 0; second < 40; second++)
      game.Second(60, 18);
    game.files.Write(start, "");
    game.Second(60, 18);
    expect(game.Field("phase") == "measure", "a start request begins a measurement during the wait, phase " + game.Field("phase"));
    expect(!game.files.Exists(start), "the start request is removed once read");
  }

  {
    Game game;
    for (int second = 0; second < 10; second++)
      game.Second(60, 18);
    game.Second(66, 18);
    expect(game.Field("steady") == "10 20", "a frame rate 10% above the second before counts as steady, steady " + game.Field("steady"));
    game.Second(73, 18);
    expect(game.Field("steady") == "0 20", "a frame rate more than 10% above the second before breaks the steady seconds, steady " +
                                               game.Field("steady"));
  }

  {
    Game game;
    StreakOf19(game);
    game.Second(60, 18, false);
    game.Second(60, 18);
    game.Second(60, 18);
    expect(game.Field("phase") != "measure", "steady seconds before a pause do not join those after it, phase " + game.Field("phase"));
    expect(game.Field("steady") == "1 20", "the steady count starts again after a pause, steady " + game.Field("steady"));
  }

  {
    Game game;
    StreakOf19(game);
    game.Second(1, 18, true, 3.0);
    game.Second(60, 18);
    game.Second(60, 18);
    expect(game.Field("phase") != "measure", "steady seconds before a long frame do not join those after it, phase " + game.Field("phase"));
    expect(game.Field("steady") == "1 20", "the steady count starts again after a long frame, steady " + game.Field("steady"));
  }

  {
    dxmt::PlayLoad load;
    for (int second = 0; second < 4; second++)
      load.Heavy(100.0);
    expect(load.Heavy(10.0), "before the first 10 seconds are seen, a burst does not set the level");
  }

  expect(dxmt::MeasureFolder("C:\\tannin\\metalfx\\5", "", "7") == "C:\\tannin\\metalfx\\5",
         "without a list of games the folder is used as given");
  expect(dxmt::MeasureFolder("C:\\tannin\\metalfx", "5,7", "7") == "C:\\tannin\\metalfx\\7",
         "a game on the list is measured in the folder of its Steam app id");
  expect(dxmt::MeasureFolder("C:\\tannin\\metalfx", "5,7", "70").empty(), "a game missing from the list is not measured");
  expect(dxmt::MeasureFolder("C:\\tannin\\metalfx", "5,7", "").empty(), "a program without a Steam app id is not measured");

  if (failures)
    return 1;
  std::printf("PASS\n");
  return 0;
}
