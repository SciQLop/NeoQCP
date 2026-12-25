# NeoQCP 3.0 — one colour map: rulings and results

Project 3, step 3. `b04e20a1..de3b9f70`. Plan: `docs/superpowers/plans/2026-12-25-neoqcp-3-one-colour-map.md`. Design:
`docs/superpowers/specs/2026-12-25-neoqcp-3-one-colour-map-design.md`. What changes for users: "One colour map" in
`docs/migrating.md`.

## Rulings made on the way

1. **Cells go to the output bins by the borders of the bins**, in the space of the axis. They were compared with the centres
   of the bins, in data space. On a log axis a row then took samples of the next one.
2. **A sliver of a thousandth of a bin does not count.** Two borders at one place come out a rounding error apart.
3. **Uneven cells meet halfway on a linear axis too.** They left blank stripes. Found by the final review.
4. **A grid built from a `QVector` owns its numbers**, unless the vector is moved in. The caller could write under a job.
5. **A click in a gap selects the map**, as before: the drawn extent decides, not each cell. The data locator finds nothing.
6. **A log axis with a negative range is gridded linearly**, as before. It is in `docs/limits.md`.
7. **Python: an array handed to the feed is viewed**, as for a graph. Do not write to it again.

## Results

Coder workspace (GCC 16, Qt 6.12.0), release build, median of 5 rounds in turn, 2026-12-25.

| Benchmark | Before | After |
|---|---|---|
| Resampling, 6 benchmarks | | -19 % to +4 % |
| Colouring the image | 0.42 ms | 0.08 ms |
| A small map | 0.91 ms | 0.70 ms |
| A million `setCell()` | 28 ms | 42 ms |
| Building a 2000 x 2000 grid | 3.0 ms | 6.8 ms |

Suites: C++ 7358 passed, ASan 7346, Python 1560, with a display 7510. Three reference pictures fail in each C++ run:
`spectrogram-single-rect.png`, `spectrogram-target.png`, `inset-zoom-target.png`.

## Pictures replaced

- Those three, and six guide pictures (`colormaps-cells`, `-gradients`, `-interpolation`, `-nan`, `layout-color-scale`,
  `gallery-space-weather`), changed on purpose. The maintainer agreed to replace
  them on 2026-12-25.
