#include "../../src/d3d11/d3d11_play_load.hpp"
#include <cstdio>
#include <vector>

static int failures = 0;

static void expect(bool condition, const char *what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    failures++;
  }
}

int main() {
  dxmt::PlayLoad load;
  std::vector<double> menu(15, 2.0);
  for (double passes : menu)
    load.Heavy(passes);
  load.Heavy(47.2);
  load.Heavy(66.5);
  load.Heavy(25.6);
  load.Heavy(31.4);
  for (int second = 0; second < 40; second++)
    load.Heavy(4.5);
  expect(!load.Heavy(4.5), "a menu after the loading burst counts as play");
  int heavy = 0;
  for (int second = 0; second < 30; second++)
    heavy += load.Heavy(second % 2 ? 17.0 : 19.0);
  expect(heavy == 30, "play at about 18 render passes after one loading burst is not heavy");
  expect(!load.Heavy(4.5), "a menu after play counts as play");

  dxmt::PlayLoad spike;
  for (int second = 0; second < 15; second++)
    spike.Heavy(2.0);
  spike.Heavy(66.5);
  int after = 0;
  for (int second = 0; second < 30; second++)
    after += spike.Heavy(18.0);
  expect(after == 30, "play at 18 render passes after one second of 66.5 is not heavy");

  dxmt::PlayLoad loading;
  for (int second = 0; second < 14; second++)
    loading.Heavy(3.0);
  loading.Heavy(126.3);
  loading.Heavy(45.6);
  loading.Heavy(46.2);
  for (int second = 0; second < 10; second++)
    loading.Heavy(4.0);
  int played = 0;
  for (int second = 0; second < 30; second++)
    played += loading.Heavy(second % 2 ? 20.5 : 23.0);
  expect(played == 30, "play at about 22 render passes after a loading screen of 3 seconds is not heavy");

  dxmt::PlayLoad steady;
  for (int second = 0; second < 30; second++)
    steady.Heavy(18.0);
  expect(!steady.Heavy(4.5), "a menu after play counts as play, without a burst");

  if (failures)
    return 1;
  std::printf("PASS\n");
  return 0;
}
