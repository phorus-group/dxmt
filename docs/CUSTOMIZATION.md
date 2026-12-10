# Customization

### Config file

- `DXMT_CONFIG_FILE=/xxx/dxmt.conf` Sets path to the configuration file. Check `dxmt.conf` in the project directory for reference.
- `DXMT_CONFIG="d3d11.preferredMaxFrameRate=30;"` Can be used to set config variables through the environment instead of a configuration file using the same syntax. `;` is used as a seperator.

### MetalFX Spatial Upscaling for Swapchain

Set environment variable `DXMT_METALFX_SPATIAL_SWAPCHAIN=1` to enable MetalFX spatial upscaler on output swapchain. By default it will double the output resolution. Set `d3d11.metalSpatialUpscaleFactor` to a value between 1.0 and 2.0 to change the scale factor.

Set `DXMT_METALFX_SPATIAL_SWAPCHAIN=auto` to upscale to the size of the window instead, in screen pixels also for a DPI-unaware window, whose size the program sees at 96 DPI. A swapchain whose buffers are already as large as the window is presented without the upscaler. `d3d11.metalSpatialUpscaleFactor` is not read in this mode.

With `auto`, set `DXMT_METALFX_MEASURE` to a Windows folder to compare the frame rate with and without the upscaler during play. The swapchain waits at least 60 seconds and until it has seen 20 seconds in a row with a steady frame rate and at least half the render passes per frame of the busiest second so far, which leaves out menus and loading screens. It then counts frames for 5 seconds with the upscaler, twice without and once more with, each after one second to settle. A comparison counts only when both parts of each pair are within 10% and the render passes of the four parts are within 25%, otherwise it waits for play again, up to six times. Without the upscaler the buffer is drawn into the same drawable with the presenter's own scaling. The game's buffers and the drawable keep their size.

When two comparisons agree, the swapchain keeps the upscaler if its frame rate with it is at least `DXMT_METALFX_MEASURE_KEEP` times the rate without, 0.97 when the variable is not set, and turns it off at once otherwise. It writes `<program>.txt` in that folder with the lines `input WxH`, `output WxH`, `on <fps>`, `off <fps>`, `runs <n>` and one `run` line per counted comparison with the frame rates of its four parts in order, or `full WxH` when the game plays at the window's size and there is nothing to compare. A swapchain that finds the file applies it and does not measure again.

While it measures, the swapchain writes `<program>.state` in the same folder once a second, so a launcher can show the progress. Its lines are `phase` with `start` for the first 60 seconds of play, `steady` while it waits for steady play, `measure` during a comparison or `stopped` after six comparisons that did not count, then `wait`, `steady`, `window`, `second`, `failed` and `agreed`, each with its value and its limit, `run` with the number of the current or last comparison, and `reason` with `fps` or `scene` for why the last comparison did not count. The file is replaced, never written in place, and it is deleted when `<program>.txt` is written. After the sixth comparison that did not count it stays with `phase stopped`.

The swapchain measures only while a window of its process is the foreground window and its own window is not minimized. A second in the background, or a second in which the program presented nothing for more than two seconds, counts toward none of the waits, restarts the current part of a comparison and writes `paused 1` to the state file while the program is in the background. The first second back in front only sets the frame rate the next second is compared with. A launcher that creates an empty `<program>.start` in the folder makes the swapchain start a comparison at its next second without the wait for the first minute and for steady play; the swapchain deletes the file. An empty `<program>.stop` ends the measuring at the next second: the swapchain deletes it and the state file, keeps the upscaler on as it started, and writes no result. The parts and the checks of the comparison stay the same. All swapchains of a program share the waits, the comparison in progress and the counts. A program that makes a new swapchain, as some do when their window loses focus, goes on where the last one was. Only a change of the buffer size stops a comparison in progress.

### Metal Frame Pacing

`d3d11.preferredMaxFrameRate` can be set to enforce the application's frame pacing being controled by Metal. The value must be a factor of your display's refresh rate. (e.g. 15/30/40/60/120 is valid for a 120hz display).