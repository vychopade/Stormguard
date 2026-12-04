# Demo checklist (vehicle)

## The day before
- [ ] NiMH cells charged; spare set charged; spare 3 A time-lag fuse
- [ ] Power bank charged
- [ ] Track taped (25 mm matte gaffer), box ready, placed on a straight
- [ ] RWU tile in a freezer (or outside, below −5 °C) ≥ 20 min before recording; spray bottle and towel
- [ ] Line-sensor and wetness calibration done (`hardware/ASSEMBLY.md` §6)
- [ ] `sg_tests` and `sh qnx_features_test.sh` pass on the Pi under QNX
- [ ] AC-1 to AC-11 passed on hardware for every segment you plan to show (`demo/storyboard.md`, "Needs")
- [ ] Benchmark results in `docs/BENCHMARKS.md`, or segment 10 shows only the A/B table (marked simulation if it is)
- [ ] Laptop: `npm run build` done

## Setup
- [ ] Car on the stand first: E-stop released, wheels clear
- [ ] Pi boots QNX, Wi-Fi up (`qnxpi.local`), UART driver started (`docs/QNX.md`)
- [ ] `sh start_stormguard.sh` (supervisor, controller, telemetry and `/dev/stormguard`, as uid 1000); `cat /dev/stormguard/processes` shows all three running
- [ ] Laptop: `node dashboard/bridge/server.mjs --runtime qnxpi.local:7600 --rwu <RWU serial port>`
- [ ] Console shows **HARDWARE**, car link and RWU `alive`, all channels `ok`
- [ ] Short stand test: small demand, both wheels forward, E-stop stops them
- [ ] Theme dark; browser zoom 100 %; 1920 × 1080; notifications off
- [ ] Screen recorder and both cameras running

## During
- [ ] Low demand for the first lap
- [ ] Each segment matches the storyboard; say "simulation" for any simulated footage
- [ ] After the E-stop, wait for the 2 s hold before continuing
- [ ] Keep `runs/demo.sglog` for replay and as evidence

## After
- [ ] `sg-replay runs/demo.sglog --realtime --port 7600` reproduces the run (source shows REPLAY)
- [ ] Video under 3:00; uploaded as the rules require
- [ ] Repository public (owner approval) and linked in Devpost
