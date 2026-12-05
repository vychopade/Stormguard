# Demo checklist (vehicle)

## The day before
- [ ] NiMH cells charged; spare set charged; spare 3 A time-lag fuse
- [ ] Power bank charged
- [ ] Track taped (25 mm matte gaffer), box ready, placed on a straight
- [ ] RWU tile in a freezer (or outside, below −5 °C) ≥ 20 min before recording; spray bottle and towel
- [ ] Line-sensor, wheel and wetness calibration done and in `car.args` (`docs/hardware/COMPONENT_TESTING.md` T5, T6, R3)
- [ ] `sg_tests` and `sh qnx_features_test.sh` pass on the Pi under QNX
- [ ] AC-1 to AC-11 passed on hardware for every segment you plan to show (`demo/storyboard.md`, "Needs")
- [ ] Benchmark results in `docs/BENCHMARKS.md`, or segment 10 shows only the A/B table (marked simulation if it is)
- [ ] Laptop: `npm run build` done

## Setup
- [ ] Car on the stand first: E-stop released, wheels clear
- [ ] Pi boots QNX, Wi-Fi up (`qnxpi.local`), UART check passed (`docs/hardware/QNX_DEPLOYMENT.md` §5)
- [ ] `sh start_stormguard.sh --record` (supervisor, controller, telemetry and `/dev/stormguard`, as uid 1000; picks up `car.args`); `cat /dev/stormguard/processes` shows all three running
- [ ] Laptop: console (`docs/hardware/QNX_DEPLOYMENT.md` §10); on Windows `python scripts\hw\rwu_forward.py COMx qnxpi.local:7601` for the RWU; `telemetry_log.py` recording
- [ ] Console shows **HARDWARE**, car link and RWU `alive`, all channels `ok`
- [ ] Short stand test: ARM, **Manual**, gentle W, both wheels forward; E-stop stops them and latches (ARM again to continue)
- [ ] Theme dark; browser zoom 100 %; 1920 × 1080; notifications off
- [ ] Screen recorder and both cameras running

## During
- [ ] ARM, **Line following**, low speed for the first lap
- [ ] Each segment matches the storyboard; say "simulation" for any simulated footage
- [ ] After the E-stop or a line-lost stop: release, then ARM and select the mode again (the car never restarts on its own)
- [ ] Keep `runs/demo.sglog` for replay and as evidence

## After
- [ ] `sg-replay runs/demo.sglog --realtime --port 7600` reproduces the run (source shows REPLAY)
- [ ] Video under 3:00 (judges stop at 3:00), uploaded to YouTube as **Public**, not unlisted
- [ ] Shows the car running on the Pi under QNX: one shot of the Pi's shell with `uname -a` (QNX 8.0) and `pidin` or `cat /dev/stormguard/processes` next to the moving car
- [ ] No music, or only music you made or have written permission to use; no third-party logos, product shots or overlays beyond the parts themselves
- [ ] Simulated or VM footage is labelled on screen
- [ ] Repository public (owner approval) and linked in Devpost
