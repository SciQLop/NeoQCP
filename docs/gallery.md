# Gallery

Complete plots that combine several features.
Each picture is drawn by the code under it: the code is compiled and run by the test suite, like every example in this guide.

Every plot also runs in your browser, built with Qt for WebAssembly: pan, zoom and select as in a desktop application.
"Try it online" opens it in the [live gallery](https://sciqlop.github.io/NeoQCP/), which also has every example of this guide.

## Time series

::::{grid} 2 2 4 4
:gutter: 2

:::{grid-item-card} Space weather overview
:img-top: images/gallery-space-weather.png
:link: gallery-space-weather
:link-type: ref
:::

:::{grid-item-card} Ten million points
:img-top: images/gallery-ten-million-points.png
:link: gallery-ten-million-points
:link-type: ref
:::

:::{grid-item-card} Test bench
:img-top: images/gallery-test-bench.png
:link: gallery-test-bench
:link-type: ref
:::

:::{grid-item-card} Stock chart
:img-top: images/gallery-stock-chart.png
:link: gallery-stock-chart
:link-type: ref
:::

:::{grid-item-card} Fit and residuals
:img-top: images/gallery-fit-residuals.png
:link: gallery-fit-residuals
:link-type: ref
:::

:::{grid-item-card} Stacked areas
:img-top: images/gallery-stacked-areas.png
:link: gallery-stacked-areas
:link-type: ref
:::

:::{grid-item-card} Event ticks
:img-top: images/gallery-events.png
:link: gallery-events
:link-type: ref
:::
::::

(gallery-space-weather)=
### Space weather overview

A spacecraft crosses an interplanetary shock.
The magnetic field jumps and turns turbulent, and the cold ion beam heats into a broad distribution.

- The field is one `QCPGraph` with four columns: four components, one key array, one legend entry expanded to a row per component ({doc}`graphs`).
- The ion spectrogram is a `QCPColorMap` with a log energy axis and a log colour scale ({doc}`colormaps`).
- The two panels share a date axis: linked ranges, an alignment group, tick labels only below ({doc}`layout`).
- A vertical `QCPItemSpan` marks the shock on both panels ({doc}`items`), and the dark theme styles everything ({doc}`styling`).

![Magnetic field and ion spectrogram across a shock](images/gallery-space-weather.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_space_weather
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_space_weather]
:end-before: // [/gallery_space_weather]
:language: cpp
:dedent:
```
:::

(gallery-ten-million-points)=
### Ten million points

Ten million samples, a 1 kHz signal over almost three hours, with rare one-second bursts.
The overview shows all of them; the lower panel shows the seconds under the red band, which you can drag.

- Both views are `QCPGraph`s on one `QCPSoADataSource`: the vectors are moved in once and never copied ({doc}`graphs`).
- Each view reduces the data to its own pixel columns, so both stay fluid while panning ({doc}`performance`).

![Ten million samples, overview and detail](images/gallery-ten-million-points.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_ten_million_points
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_ten_million_points]
:end-before: // [/gallery_ten_million_points]
:language: cpp
:dedent:
```
:::

(gallery-test-bench)=
### Test bench

A motor is asked for a speed and overshoots it. Its current and its temperature are below, and a table sums the run up.

- Each axis rect has a legend of its own, placed where it covers the least data. Drag it, or click a row to hide its line ({doc}`layout`).
- The crosshair snaps to the measured speed ({doc}`interactions`).
- The table is a grid of text elements in the plot's layout.

![Motor speed, current and temperature, with a table of the largest and the last values](images/gallery-test-bench.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_test_bench
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_test_bench]
:end-before: // [/gallery_test_bench]
:language: cpp
:dedent:
```
:::

(gallery-stock-chart)=
### Stock chart

Four months of hourly prices as daily candles, with a 20-day moving average and the traded volume.

- A short loop in the snippet bins the hourly prices into daily candles, drawn with `QCPFinancial` ({doc}`plottables`).
- The volume panel is a second axis rect with two `QCPBars`, one per colour, under a shared date axis ({doc}`layout`, {doc}`axes`).

![Candlesticks, a moving average and volume bars](images/gallery-stock-chart.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_stock_chart
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_stock_chart]
:end-before: // [/gallery_stock_chart]
:language: cpp
:dedent:
```
:::

(gallery-fit-residuals)=
### Fit and residuals

Measurements of a damped oscillator with their uncertainties, the model, and the residuals in units of sigma.

- `QCPErrorBars` attach to the measurement graph ({doc}`plottables`).
- The residual panel uses `lsImpulse` lines and a horizontal `QCPItemSpan` for the ±1σ band ({doc}`graphs`, {doc}`items`).
- The axis labels are LaTeX ({doc}`axes`).

![Measurements with error bars, a model and residuals](images/gallery-fit-residuals.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_fit_residuals
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_fit_residuals]
:end-before: // [/gallery_fit_residuals]
:language: cpp
:dedent:
```
:::

(gallery-stacked-areas)=
### Stacked areas

Three energy sources stacked to one hundred percent over five decades.

- `QCPStackedAreas` takes keys and one column per area, with names for the legend ({doc}`plottables`).
- The default zero baseline stacks the positive columns upward.

![Three stacked areas filling the space under one hundred percent](images/gallery-stacked-areas.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_stacked_areas
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_stacked_areas]
:end-before: // [/gallery_stacked_areas]
:language: cpp
:dedent:
```
:::

(gallery-events)=
### Event ticks

Trigger times of four detectors, two quiet and two stormy.

- `QCPEvents` draws one tick per event on offset lines, with crowded pixel columns merged ({doc}`plottables`).
- `rect->events()` takes one array of times per line and the tick length.

![Four lines of event ticks around two bursts](images/gallery-events.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_events
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_events]
:end-before: // [/gallery_events]
:language: cpp
:dedent:
```
:::

## Maps and fields

::::{grid} 2 2 4 4
:gutter: 2

:::{grid-item-card} Weather map
:img-top: images/gallery-weather-map.png
:link: gallery-weather-map
:link-type: ref
:::

:::{grid-item-card} Zoom inset
:img-top: images/gallery-zoom-inset.png
:link: gallery-zoom-inset
:link-type: ref
:::

:::{grid-item-card} Contour lines
:img-top: images/gallery-contours.png
:link: gallery-contours
:link-type: ref
:::

:::{grid-item-card} Vector field
:img-top: images/gallery-quiver.png
:link: gallery-quiver
:link-type: ref
:::

:::{grid-item-card} Streamlines
:img-top: images/gallery-streamlines.png
:link: gallery-streamlines
:link-type: ref
:::

:::{grid-item-card} Spacecraft orbit
:img-top: images/gallery-orbit.png
:link: gallery-orbit
:link-type: ref
:::
::::

(gallery-weather-map)=
### Weather map

The pressure and the wind at 160 stations around a low over the Atlantic.

- `rect->tricontourf()` fills the areas between the levels straight from the scattered stations, without a grid ({doc}`colormaps`).
- `rect->barbs()` draws the wind as weather maps do: a full barb for 10 knots, half a one for 5 ({doc}`plottables`).

![Filled pressure contours around a low, with a wind barb at each station](images/gallery-weather-map.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_weather_map
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_weather_map]
:end-before: // [/gallery_weather_map]
:language: cpp
:dedent:
```
:::

(gallery-zoom-inset)=
### Zoom inset

The Mandelbrot set, with a closer look at one of its valleys in a corner.

- `rect->addInset()` puts a second axis rect inside the first one, with its own data and its own ranges ({doc}`layout`).
- `rect->zoomIndicator()` frames the part the inset shows and joins the two. Drag or zoom either one: the frame follows.

![The Mandelbrot set with a zoomed inset and the frame of the zoomed part](images/gallery-zoom-inset.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_zoom_inset
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_zoom_inset]
:end-before: // [/gallery_zoom_inset]
:language: cpp
:dedent:
```
:::

(gallery-contours)=
### Contour lines

The electric potential of two charges and a small dipole, with 16 contour lines.

- `QCPColorMap` traces the contour lines itself, on a worker thread, and draws them on the GPU ({doc}`colormaps`).
- A diverging gradient with a range symmetric around zero makes positive and negative regions read at a glance.

![An electric potential with contour lines](images/gallery-contours.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_contours
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_contours]
:end-before: // [/gallery_contours]
:language: cpp
:dedent:
```
:::

(gallery-quiver)=
### Vector field

A vortex on a regular grid, with arrows coloured by their length and a key arrow in the legend.

- `QCPVectorField` draws arrows of `(u, v)` at `(x, y)` with one pixel scale for both components ({doc}`plottables`).
- `colorByLength` takes the arrow colours from the rect's colour scale, and `setKeyArrow()` labels the legend row.

![Arrows turning around a vortex, coloured by length](images/gallery-quiver.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_quiver
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_quiver]
:end-before: // [/gallery_quiver]
:language: cpp
:dedent:
```
:::

(gallery-streamlines)=
### Streamlines

Lines following an outward spiral field, seeded on a spacing grid and stopped where one reaches
another.

- `QCPStreamlines` integrates a grid field with RK4 and draws an arrow head in the middle of each line ({doc}`plottables`).
- The lines are computed in data coordinates once, so panning and zooming reuse the recording.

![Spiral streamlines with arrow heads](images/gallery-streamlines.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_streamlines
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_streamlines]
:end-before: // [/gallery_streamlines]
:language: cpp
:dedent:
```
:::

(gallery-orbit)=
### Spacecraft orbit

An elliptical orbit from 1.5 to 12 Earth radii, coloured by speed, with a dot every hour.
The dots bunch up at apogee, where the spacecraft is slow.

- The track is a chain of short `QCPCurve`s, each coloured by `QCPColorGradient::color()` ({doc}`plottables`).
- The colour scale has no colormap behind it: its gradient and range are set by hand ({doc}`layout`).
- `setScaleRatio()` keeps one Earth radius the same length on both axes, so the Earth is round ({doc}`axes`).

![An elliptical orbit around the Earth, coloured by speed](images/gallery-orbit.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_orbit
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_orbit]
:end-before: // [/gallery_orbit]
:language: cpp
:dedent:
```
:::

## Statistics

::::{grid} 2 2 4 4
:gutter: 2

:::{grid-item-card} Density of points
:img-top: images/gallery-density.png
:link: gallery-density
:link-type: ref
:::

:::{grid-item-card} Joint density
:img-top: images/gallery-joint-density.png
:link: gallery-joint-density
:link-type: ref
:::

:::{grid-item-card} Hexagonal bins
:img-top: images/gallery-hexbin.png
:link: gallery-hexbin
:link-type: ref
:::

:::{grid-item-card} Violins
:img-top: images/gallery-violins.png
:link: gallery-violins
:link-type: ref
:::

:::{grid-item-card} Bubbles
:img-top: images/gallery-bubbles.png
:link: gallery-bubbles
:link-type: ref
:::
::::

(gallery-density)=
### Density of points

1800 eruptions, made up after a geyser with two habits: a short eruption is followed by a short wait.

- `rect->kde()` estimates the density of the points and fills the areas between its levels ({doc}`plottables`).
- The crosshair snaps to the nearest eruption and writes its values ({doc}`interactions`).

![Two clusters of points over their filled density contours](images/gallery-density.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_density
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_density]
:end-before: // [/gallery_density]
:language: cpp
:dedent:
```
:::

(gallery-joint-density)=
### Joint density

400 000 points from two populations, binned in 2D, with the distribution of each coordinate on the sides.

- `QCPHistogram2D` bins the points on a worker thread ({doc}`colormaps`).
- The marginals are `QCPBars`; the right one is horizontal because its key axis is the vertical one ({doc}`plottables`).
- Two alignment groups line the panels up: one for the column, one for the row ({doc}`layout`).

![A 2D histogram with marginal histograms](images/gallery-joint-density.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_joint_density
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_joint_density]
:end-before: // [/gallery_joint_density]
:language: cpp
:dedent:
```
:::

(gallery-hexbin)=
### Hexagonal bins

Four clusters of scattered points binned into hexagons coloured by the mean of a third column.

- `QCPAxisRect::hexbin()` bins scattered points on the pipeline into hexagons fixed in data coordinates ({doc}`plottables`).
- `values` colours each bin by the mean third value; `minimumCount` hides bins with too few points.

![Four clusters of coloured hexagons](images/gallery-hexbin.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_hexbin
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_hexbin]
:end-before: // [/gallery_hexbin]
:language: cpp
:dedent:
```
:::

(gallery-violins)=
### Violins

Four groups whose spread grows with their mean.

- `QCPViolin` draws a Gaussian kernel density per key from one list of samples per key ({doc}`plottables`).
- The median and quartile marks sit inside each body.

![Four violins with median and quartile marks](images/gallery-violins.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_violins
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_violins]
:end-before: // [/gallery_violins]
:language: cpp
:dedent:
```
:::

(gallery-bubbles)=
### Bubbles

Sixty stations drawn as discs whose areas follow their counts, coloured by the same value, with a
size legend.

- `QCPBubbles` draws pixel discs sized by a size range and coloured through the rect's colour scale ({doc}`plottables`).
- `legend->addSizes()` adds rows drawn from the same mapping.

![Discs of several sizes with a size legend](images/gallery-bubbles.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_bubbles
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_bubbles]
:end-before: // [/gallery_bubbles]
:language: cpp
:dedent:
```
:::

## Bars and shares

::::{grid} 2 2 4 4
:gutter: 2

:::{grid-item-card} Broken axis
:img-top: images/gallery-broken-axis.png
:link: gallery-broken-axis
:link-type: ref
:::

:::{grid-item-card} Energy mix
:img-top: images/gallery-energy-mix.png
:link: gallery-energy-mix
:link-type: ref
:::

:::{grid-item-card} Categories
:img-top: images/gallery-categories.png
:link: gallery-categories
:link-type: ref
:::
::::

(gallery-broken-axis)=
### Broken axis

One storm day has ten times the flares of the others. Cutting the axis keeps both readable.

- `customPlot->setBrokenY()` gives one axis rect per part, with the cut marks between them ({doc}`layout`).
- The parts share one scale and one horizontal axis, and zoom together along it.

![Bars of solar flares per day, with a cut axis above fifteen](images/gallery-broken-axis.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_broken_axis
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_broken_axis]
:end-before: // [/gallery_broken_axis]
:language: cpp
:dedent:
```
:::

(gallery-energy-mix)=
### Energy mix

Where a country's electricity comes from, as a ring.

- `area->pie()` on a polar area draws the wedges, their names and their shares ({doc}`plottables`).
- `hole` makes the ring, and `explode` pulls one wedge out.

![A ring of five shares, with the largest pulled out](images/gallery-energy-mix.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_energy_mix
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_energy_mix]
:end-before: // [/gallery_energy_mix]
:language: cpp
:dedent:
```
:::

(gallery-categories)=
### Categories

Bars on an axis labelled with names, at the indices the data hold.

- `QCPAxis::setCategories()` installs a `QCPAxisTickerCategory` with the names ({doc}`axes`).
- `bar()` takes a list of names as keys and stores each name's index.

![Named bars on a category axis](images/gallery-categories.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_categories
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_categories]
:end-before: // [/gallery_categories]
:language: cpp
:dedent:
```
:::

## Polar

::::{grid} 2 2 4 4
:gutter: 2

:::{grid-item-card} Antenna pattern
:img-top: images/gallery-antenna-pattern.png
:link: gallery-antenna-pattern
:link-type: ref
:::

:::{grid-item-card} Polar heatmap
:img-top: images/gallery-polar-heatmap.png
:link: gallery-polar-heatmap
:link-type: ref
:::

:::{grid-item-card} Polar bars
:img-top: images/gallery-polar-bars.png
:link: gallery-polar-bars
:link-type: ref
:::
::::

(gallery-antenna-pattern)=
### Antenna pattern

The gain of a 16-element antenna array steered 20° off axis, in decibels.
A Hann taper widens the main lobe but pushes the side lobes far down.

- `QCPPolarArea`, `QCPPolarAxisAngular` and `QCPPolarGraph` replace the usual axis rect ({doc}`polar`).
- The radial axis runs from -50 dB at the centre to 0 dB at the rim.

![The radiation pattern of an antenna array](images/gallery-antenna-pattern.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_antenna_pattern
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_antenna_pattern]
:end-before: // [/gallery_antenna_pattern]
:language: cpp
:dedent:
```
:::

(gallery-polar-heatmap)=
### Polar heatmap

An annular lobe pattern mapped across a polar disc, with the colour bar placed by the polar area.

- `QCPPolarArea::colorMap()` colours the disc from an angle-by-radius grid ({doc}`plottables`).
- The polar area owns the colour scale and places it in its right margin.

![A viridis-coloured ring pattern on a polar disc](images/gallery-polar-heatmap.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_polar_heatmap
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_polar_heatmap]
:end-before: // [/gallery_polar_heatmap]
:language: cpp
:dedent:
```
:::

(gallery-polar-bars)=
### Polar bars

A ring of wedges whose radii follow a smooth lobe, built in one call on a polar area.

- `QCPPolarArea::bar()` draws wedges between a radial base and each row's radius ({doc}`plottables`).
- The wedges are data-space polygons, so panning and rotating the angular axis keep the recording.

![A ring of green wedges around a polar axis](images/gallery-polar-bars.png)

```{button-link} https://sciqlop.github.io/NeoQCP/?plot=gallery_polar_bars
:color: primary
:outline:

Try it online
```

:::{dropdown} Code
```{literalinclude} snippets/gallery.cpp
:start-after: // [gallery_polar_bars]
:end-before: // [/gallery_polar_bars]
:language: cpp
:dedent:
```
:::
