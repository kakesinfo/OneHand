# One Hand

Play one-handed on Linux by steering the game view with head rotations. A webcam is all you need, no extra hardware. All processing stays on the PC.

## Getting started

With DroidCam connected on `/dev/video0`, launch the simulation with the OpenGL preview:

```sh
/tmp/one-hand-build/one-hand
```

Look at the center of the screen until the green frame appears. The further your head moves away from the center, the faster the view turns. Hold that angle to keep turning, and come back inside the blue circle to stop. **Space** recalibrates, **↑ ↓** adjust the speed, **← →** adjust the neutral zone, and **Esc** quits.

To enable the mouse after the trial, relaunch with `/tmp/one-hand-build/one-hand --live`. Movements are paused if tracking is lost.

To try the [gaze-tracking prototype](Sources/GUIDE.md#test-du-regard), launch `/tmp/one-hand-build/one-hand --gaze`. On the first run, press **Space** and follow the nine targets twice (calibration, then automatic verification). This visual mode never controls the mouse. Calibrations are loaded automatically from the private file placed next to the executable.

After calibration, launch [the combined mode](Sources/GUIDE.md#mode-combiné) with `/tmp/one-hand-build/one-hand --hybrid`. The head drives continuous rotations and the eyes provide a brief correction toward the center. Add `--live` to play. **Space** in this window pauses or resumes control.

## Building

You need C++23, CMake ≥ 3.20, OpenCV 5, SDL2, Cairo, OpenGL, pkg-config, and the Linux V4L2 and uinput headers.

```sh
cmake -S Sources -B /tmp/one-hand-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/one-hand-build
ctest --test-dir /tmp/one-hand-build
```

**OpenTrack** provides the two models needed for face tracking, `head-localizer.onnx` and `head-pose-0.5-small.onnx`. They are included in Git under `ThirdParty/opentrack/tracker-neuralnet/models/`.

**LinuxTrack** was used as a reference for V4L2 capture and relative mouse movements via uinput. It is not required at runtime.

## Licenses

The face-tracking models come from **OpenTrack** (Stanisław Halik and contributors); its license, warranty disclaimer, authors and third-party notices are in `ThirdParty/opentrack/` (`OPENTRACK-LICENSING.txt`, `WARRANTY.txt`, `AUTHORS.md`, `3rdparty-notices/`). **LinuxTrack** is MIT-licensed (`ThirdParty/linuxtrack/LICENSE.md`, `AUTHORS`).

[Settings, other webcams and troubleshooting](Sources/GUIDE.md)
