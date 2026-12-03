# Demo checklist

## The day before
- [ ] Tile outside (below −5 °C) at least 30 minutes before recording, or in a freezer
- [ ] Spray bottle with room-temperature water; towel
- [ ] Wetness calibration done (`hardware/ASSEMBLY.md`)
- [ ] `sg_tests` passes on the Pi (run natively on QNX)
- [ ] Benchmark results in `docs/BENCHMARKS.md`, or segment 9 replaced
- [ ] Laptop: `npm run build` done; bridge starts with `--lat 53.55 --lon -113.49`
- [ ] Forecast cache exists (`dashboard/bridge/.cache/forecast.json`) in case the venue network fails

## Setup
- [ ] E-stop released; 12 V connected; wheel clear of cables
- [ ] Pi boots QNX; UART driver started (`docs/QNX.md`)
- [ ] `sg-controld -d /dev/ser1 --record runs/demo.sglog &` and `sg-telemetryd --port 7600 &`
- [ ] Console shows **HARDWARE** in the top bar, all sensors `ok`, link alive
- [ ] Theme: dark; browser zoom 100 %; window 1920 × 1080; notifications off
- [ ] Screen recorder running; second camera on the bench

## During
- [ ] Each segment matches the storyboard; say "simulation" if any simulated footage is used
- [ ] After the E-stop, wait for the 2 s hold before continuing
- [ ] Keep the recording (`runs/demo.sglog`) for replay and as evidence

## After
- [ ] `sg-replay runs/demo.sglog --realtime --port 7600` reproduces the run in the console (source shows REPLAY)
- [ ] Video under 3:00; uploaded to YouTube (public or unlisted, as the rules require)
- [ ] Repository public (owner approval) and linked in Devpost
