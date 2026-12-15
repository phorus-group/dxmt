# Customization

### Config file

- `DXMT_CONFIG_FILE=/xxx/dxmt.conf` Sets path to the configuration file. Check `dxmt.conf` in the project directory for reference.
- `DXMT_CONFIG="d3d11.preferredMaxFrameRate=30;"` Can be used to set config variables through the environment instead of a configuration file using the same syntax. `;` is used as a seperator.

### MetalFX Spatial Upscaling for Swapchain

Set environment variable `DXMT_METALFX_SPATIAL_SWAPCHAIN=1` to enable MetalFX spatial upscaler on output swapchain. By default it will double the output resolution. Set `d3d11.metalSpatialUpscaleFactor` to a value between 1.0 and 2.0 to change the scale factor.

Set `DXMT_METALFX_SPATIAL_SWAPCHAIN=auto` to upscale to the size of the window instead, in screen pixels also for a program that sees a smaller screen than the real one, through a lower DPI or a smaller display mode. A swapchain whose buffers are already as large as the window is presented without the upscaler. `d3d11.metalSpatialUpscaleFactor` is not read in this mode. The sizes of every swapchain are written to the log.

With `auto`, set `DXMT_METALFX_MEASURE` to a Windows folder to measure the program at the resolution it runs at. The swapchain waits for 60 seconds of play and for 20 seconds in a row with a frame rate within 10% of the second before and at least half the render passes per frame of the play level. The play level is the fourth busiest second of the last 10. `DXMT_METALFX_MEASURE_PASSES` sets the level it starts from, for a second run in the same place. A second drawn in fewer than 2 render passes per frame never counts, which leaves out error messages and empty windows. The swapchain then counts frames in windows of 10 seconds, until 3 windows in a row are within 5% in frame rate and 25% in render passes. Within 5% of `DXMT_METALFX_MEASURE_LIMIT`, a frame rate, it wants 6. After 18 windows it takes the middle half of them and writes `steady 0`.

The result is `<program>.txt` in that folder, with `scale` from `WINE_RENDER_SCALE`, `size` of the back buffers, `output` of the window and `screen` in screen pixels, `scene`, `fps`, `low` for the frame rate of the slowest 1% of frames, `longest` frame and `gpu` time of a frame in ms, `passes`, `spread` of the windows in %, `steady`, `seconds` counted, and one `window` line each with frame rate, render passes and GPU time. `scene` is the size the 3D scene is drawn at, the viewport with the most draws among the render passes with a depth buffer, square ones left out. After the result the swapchain keeps counting. When two windows in a row need at least 20% more GPU time than the result, or run at least 10% slower, it measures that place and replaces the file, so a title screen does not stand for the game. A program that finds the file at its start does not measure.

While it measures, the swapchain writes `<program>.state` once a second with `phase` as `start`, `steady`, `measure` or `done`, `paused`, `wait`, `steady`, `window` and `second` each with its value and limit, `now` with the frame rate, and the sizes. The file is replaced, never written in place. `<program>.samples` gets one line per second: second, frame rate, render passes, GPU time in ms, longest frame in ms, under load, counted, stage, size and scene. The stage is 0 for the wait, the number of the window while measuring, -1 in the background -2 for a second with a frame of more than 2 seconds and the one after it, and -3 after the result.

With `DXMT_METALFX_MEASURE_KNOWN` as `<fps>/<gpu ms>`, an earlier result, the swapchain only compares. It writes nothing until two windows in a row are that much heavier, and then `<program>.heavier` with their `fps` and `gpu`, once per session.

Seconds in the background and menus restart the current window. A launcher that creates an empty `<program>.start` in the folder ends the wait, and an empty `<program>.stop` ends the measuring without a result. The swapchain deletes both. All swapchains of a program share the measuring, and a new buffer size starts it again.

### Metal Frame Pacing

`d3d11.preferredMaxFrameRate` can be set to enforce the application's frame pacing being controled by Metal. The value must be a factor of your display's refresh rate. (e.g. 15/30/40/60/120 is valid for a 120hz display).