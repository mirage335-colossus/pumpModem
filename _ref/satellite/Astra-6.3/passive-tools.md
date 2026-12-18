# Passive orbit fitting in practice

This note describes ways to produce a **candidate** TLE from received radio observations and known observation times. The workflow assumes either a usable orbital prior or an explicit search over alternatives. One pass can leave multiple solutions. No transmission is needed. Use only signals and recordings that may lawfully be received and processed in the relevant jurisdiction. Do not automatically install a fitted orbit for radio control.

## What the operator needs

1. Obtain a known satellite identity and a reasonably recent seed TLE when possible. Record its source, retrieval time, epoch and exact lines. Use an old TLE as a starting guess and check it against measurements. For an unidentified signal, compare multiple plausible catalog objects and retain ambiguous matches.
2. Use a calibrated receiver with transmission disabled. Record UTC reception times, the receiver's location and height, frequency measurements or timestamped IQ, the receiver frequency convention, and the correction history. Keep raw data and calibration separately. Record the clock source, estimated time error, reference oscillator accuracy and drift, tuning changes and any automatic frequency correction. Do not rely on a file's modification time as the sample epoch.
3. Select a continuous, identifiable spectral feature. A changing modulation spectrum can move the strongest peak without any change in Doppler. Prefer a stable carrier or a repeatable estimator of the same feature. Exclude interference, ambiguous crossings and gaps instead of interpolating invented measurements. Save the selection and uncertainties.
4. Fit a small set of parameters with a trusted SGP4/TLE implementation. Start with frequency offset and along-track phase, then test mean motion and possibly node or other elements as geometry and multiple arcs justify. Keep the seed and fitted result separately. Estimate nuisance frequency terms only to the extent supported by calibration and the data.
5. Predict a withheld pass, preferably from another station or with an independently calibrated receiver. Compare frequency residuals against time as well as their RMS. Compare with the seed using the same data and uncertainty model. Reject or quarantine candidates that fail the operational error budget or have unresolved identification or correction-state ambiguity.

A TLE is a set of SGP4 mean elements, with an epoch and model conventions. An instantaneous Cartesian state or osculating Keplerian elements cannot be copied into the two lines. A new epoch requires a proper refit or conversion. See the [measurement model](passive-measurements.md) and [element conventions](tle-and-omm.md).

## STRF interactive route

The upstream [STRF repository](https://github.com/cbassa/strf) describes a Linux-oriented RF acquisition and Doppler-analysis toolkit. Its [rffit source](https://github.com/cbassa/strf/blob/6699814debfe418efd8a5933cfdffc34e0b7d91e/rffit.c) and [site parser](https://github.com/cbassa/strf/blob/6699814debfe418efd8a5933cfdffc34e0b7d91e/rfsites.c) are the authority for the interface described here. The [license](https://github.com/cbassa/strf/blob/main/LICENSE) is GPL version 3. Check source notices and licensing obligations before integrating or redistributing code. This is an external analysis tool.

The upstream README documents building with `make` on Linux and lists distribution-specific dependencies, including PGPLOT, X11, GSL and FFTW. Interactive plotting requires a graphical PGPLOT device. Build in a separate checkout, following the upstream instructions for the local distribution. Record the exact revision and local changes with the result. For example, from that checkout run the following read-only checks after building.

```sh
git rev-parse HEAD
git status --short
./rffit -h
```

To select the [source revision inspected here](https://github.com/cbassa/strf/commit/6699814debfe418efd8a5933cfdffc34e0b7d91e) in a separate checkout before building, use `git checkout --detach 6699814debfe418efd8a5933cfdffc34e0b7d91e`. We checked the two parsers and interactive controls at that revision by reading the source. Verify the local help and parser too. A locally supplied catalog suffices for the fitting command below. No credentials are needed for an offline fit. The interactive program opens an X display and redirects standard error to a fixed `/tmp/stderr.txt` with truncation. Use a private temporary environment with no competing instance or existing file of that name.

### Prepare an observation file

The numeric MJD format accepted by the current `decode_line` implementation is one line per point, with no header. Columns are UTC modified Julian date, received frequency in **Hz**, flux or a numeric placeholder, and a numeric site ID. An optional fifth field is a second site ID for a particular two-leg geometry. Omit it for ordinary one-way satellite-to-ground reception. Do not use a second site ID to represent an unknown uplink.

For illustration only, the following line shows the syntax. It is not an observation or a valid orbit-fitting dataset.

```text
59000.500000000 435640096.0 1.0 4321
```

The parser recognizes the MJD form when the decimal point is the sixth character, so preserve the five-digit integer part. It converts Hz to kHz internally. The flux field does not provide a general uncertainty-weighting interface to the fit. Use multiple actual points across a pass and retain their original times and estimated errors in a separate file. The code expects a nonempty file and does not robustly validate malformed input. Do not include comments or blank lines. MJD is JD minus 2400000.5. Nine fractional day digits give 86.4 microsecond steps. Keep sufficient digits for the actual timing evidence. Treat leap-second boundaries carefully and preserve the original UTC timestamps and time scale in the archive.

For each site, supply geodetic latitude in degrees, east-positive longitude in degrees and altitude in metres. The site parser expects a four-digit integer ID, a two-character abbreviation and the three numeric values. The station name begins at character offset 38. For example, this small Python snippet creates an illustrative site file with the correct fixed-position name. Replace the coordinates and height with surveyed station values before use.

```sh
python3 - <<'PY'
line = f"{4321:04d} XX {40.0:10.4f} {-78.0:11.4f} {0:6.0f}"
print(line.ljust(38) + "Example station")
PY
```

Put the generated line in a separate site file, for example `sites.txt` in the working directory. IDs must match the measurement rows. The source skips lines containing `#` and uses the last duplicate ID, so avoid duplicate IDs and preserve the required alignment. Keep paths short because the current implementation uses fixed-size path buffers.

### Fit a seed

Set `ST_DATADIR` to the short path of the STRF checkout and `ST_SITES_TXT` to the site file. Supply your own real `measurements.dat` and a catalog containing the intended object's TLE. The following example assumes catalog number 44909 is present and site 4321 is defined. Substitute the correct values for the observation. Run from the STRF checkout or use the appropriate executable path.

```sh
export ST_DATADIR="$PWD"
export ST_SITES_TXT="$PWD/sites.txt"
./rffit -d measurements.dat -c catalog.tle -i 44909 -s 4321
```

The `-s` option supplies the default site for the program (including the LEO template). **Each numeric data row still needs a site ID.** The reader initializes that ID to −1 and looks it up before applying any program default. `-m` adds a frequency offset in Hz to the data. The interactive `m` command moves selected points in kHz, so record any correction and do not apply it twice. Avoid `-g` for this one-way use case. That option selects the special GRAVES radar model and fixed transmitter frequency.

The interactive help is available with `h`. Plot interaction may require placing the cursor in the plot window and using the keyboard there. The terminal displays prompts and fit statistics.

1. Inspect points **before selecting**. With the cursor at one corner of unwanted points press `d`, then at the opposite corner press `A` or click the left mouse button. Repeat as needed. Press `s` to select the remaining visible points. The [box operation](https://github.com/cbassa/strf/blob/6699814debfe418efd8a5933cfdffc34e0b7d91e/rffit.c#L1524-L1556) skips highlighted points. If already selected, press lowercase `u` to clear highlights first. Uppercase `U` also restores deleted points in this revision. Check the count and keep the original file unchanged.
2. Press `f` for the current fit. The source initializes frequency fitting on for ordinary one-way data. Initially, with orbital parameter toggles off, this estimates the frequency shift with the orbit fixed. Inspect the residual pattern and the implied frequency. The terminal prints fitted MHz and RMS in kHz. The `j` key toggles residual display and overwrites `residuals.dat` in the current directory. Only highlighted points receive freshly computed residuals even though the writer loops over all rows. Keep a separate selection mask.
3. Toggle `5` for mean anomaly and press `f` again. Consider `6` for mean motion only if the time span and geometry support it. Keys `1`, `2`, `3`, `4` and `7` toggle inclination, ascending node, eccentricity, argument of perigee and B* respectively. Key `8` toggles frequency fitting. Each toggle changes the fit configuration, so record it. Avoid freeing all parameters at once on a short arc.
4. Use `w` and enter a **new** short filename for the candidate TLE. Save the seed, measurement selection, tool revision, toggles, frequency result, residual plots and fit settings alongside it. Check the file contents and format independently. `q` exits.
5. Repeat with alternative seeds and subset choices. The fit is local and may settle at different solutions. Inspect whether fitted parameters and predicted tracks remain plausible and stable. Refit only after investigating systematic residuals.

For an unknown signal, `i` searches the supplied catalog using the selected Doppler data and prompts for an RMS limit in kHz. A match depends on the catalog, frequency assumptions and site/time metadata. Use the catalog identification as a hypothesis, then load the appropriate seed with `g` and validate against independent observations. The [Estévez worked tutorial](https://destevez.net/2019/01/an-strf-crash-course/) illustrates selection, fitting and identification using a historical recording. Its exact interface and data should be checked against the revision used.

Three traps are visible in this revision. The `c` menu item 12 accepts a fixed frequency in **MHz** and disables frequency fitting. The `e` shortcut replaces the epoch with the current closest-approach time without preserving the original trajectory by refitting. Finally, [format_tle](https://github.com/cbassa/strf/blob/6699814debfe418efd8a5933cfdffc34e0b7d91e/rffit.c#L111-L146) supplies zero derivative, element-set and revolution fields and formats the year relative to 2000. Preserve the actual source metadata separately and inspect any name retained from a previous catalog selection. The [export checks](passive-orbit-estimation.md#export-and-verify) apply here too.

STRF's current fit uses its own numerical optimizer, selected element toggles and an unweighted frequency fit. It does not implement a general calibrated covariance model or arbitrary oscillator drift estimation. The two-site option assumes a particular two-leg geometry and a multiplicative frequency model. A linear satellite's frequency translation, inversion and unknown uplink can change the measurement equation. A beacon is usually simpler when its frequency behavior is known.

### Starting without a usable seed

The current interactive source implements `t` to cycle through LEO, GTO, GSO and HEO templates. It sets a placeholder catalog number 99999 and designation. Its epoch is the mean MJD of the selected points or, if none are selected, the midpoint between the earliest and latest observations. The LEO template uses a simple site-based orientation and a fixed initial mean motion. These are initial guesses that still need a fit to observations. Start the program with a valid local catalog as above, then press `t` until the relevant template is printed. Use `c` to inspect or change individual parameters where independently known. Select the data with `s`, enable a limited subset of parameters, and use `f` to fit. Changing the template resets the guess, so save each trial separately. The help and prompts in the installed revision govern the exact interaction.

A template can be far from the real solution. A single short Doppler arc may admit many trajectories, and an unconstrained local fit may fail or converge to the wrong one. For genuinely unknown objects, use independently justified orbit bounds and multiple initial guesses, seek geographically separated or subsequent passes, and retain competing solutions. If no candidate predicts a withheld arc, report insufficient information. A placeholder catalog number must never be represented as a real catalog assignment.

## SatNOGS waterfall route

The [auto-STRF fork](https://github.com/VerdantFoster/auto-strf/tree/acc23b5e802aab9f7d2f15c7f39c886e00cfa1be) documents an experimental pipeline that fetches supported SatNOGS waterfall observations, proposes ridge points, reconstructs frequencies and uses a native STRF batch fitter. Its [November 2026 announcement](https://community.libre.space/t/update-auto-strf-satnogs-waterfall-processing-and-candidate-tle-fitting-done/15597) explicitly warns that the reconstruction assumes ideal continuous tracking from the observation's TLE. Actual tuning logs may disagree. A tracked waterfall can otherwise appear to have little Doppler. Reconstructing with the wrong TLE or correction convention can introduce a false orbit signal.

Follow the fork's installation instructions in an isolated checkout. The README describes creating a Python virtual environment, installing its requirements, running `make` and `make rffit-batch`. The fork includes its own license file. Record its commit and environment. Network access is required to fetch observations. Check the observation has a supported image with calibration metadata and a tracking TLE. Replace the placeholder ID below with an actual completed observation ID.

```sh
OBS_ID=12345678
python -m satnogs_waterfall fetch "$OBS_ID"
python -m satnogs_waterfall inspect "$OBS_ID"
python -m satnogs_waterfall suggest "$OBS_ID"
python -m satnogs_waterfall mark "$OBS_ID"
python -m satnogs_waterfall export "$OBS_ID" --source selection
python -m satnogs_waterfall.fit_outputs "$OBS_ID" --mode mamm
```

The graphical marking step allows review of proposed tracks. According to the README, click points, `u` undoes, `c` clears and `f` saves. In this example `mamm` fits mean anomaly and mean motion, with transmitter frequency also estimated. The fork also documents `fixed`, `ma`, `raan`, `maraan` and `mammraan`. Outputs under `data/waterfall/<observation_id>/` include the seed, exported measurements, candidate TLE, residual CSV, plot and provenance. Inspect the files and logs, including the exact correction assumptions. Existing outputs may require the documented `--replace` option, so preserve them before rerunning.

For an observation independently known to be uncorrected, the README gives the following alternative export. Use it only when the evidence is true for that observation.

```sh
python -m satnogs_waterfall export "$OBS_ID" --source selection \
  --correction uncorrected --evidence "Receiver recorded without Doppler correction"
```

The fork's fit processes observations separately. Its candidate and small fitted residual are not an independent validation. PNG palette and metadata assumptions may fail, and a tracking TLE used to reconstruct frequency can leak the seed model into the measurements. Prefer raw IQ with tuning logs when available. The earlier [Libre Space tutorial](https://community.libre.space/t/tutorial-using-artifact-h5-strf-to-accurately-find-another-satellites-in-one-waterfall/14808) discusses extracting tracks from H5 artifacts and passing a measurement file to STRF. Consult its data and permissions before reuse.

### A metadata check on a public observation

The [satnogs-id Doppler collection](https://huggingface.co/datasets/ryroeu/satnogs-id-doppler) credits SatNOGS Network and DB under CC BY-SA 4.0. The tracks are reconstructed from waterfalls. Compare its observation 13494755 with the [original network API record](https://network.satnogs.org/api/observations/13494755/) before treating the arrays as physical measurements. On inspection both associated station 4394 with object 64879. The collection lists 33.893° N, 130.849° E, while the observation API gave 33.895° N, 130.84° E. Both heights were 10 m. The difference in horizontal location is roughly 0.86 km. The collection's frequency field was 436,938,900 Hz. The API's nominal transmitter downlink was 436,940,000 Hz and had a separate drift field. Its TLE name was OBJECT D, while the collection labels Geoscan-6.

This is a GFSK example. Different metadata versions, rounding or compensation conventions can change the inputs. A 1,100 Hz difference between two reference fields is **not** an observed Doppler residual. Resolve the effective station and oscillator settings at acquisition and the actual tracking history. Compare the measurement series with the [original waterfall processing assumptions](https://community.libre.space/t/converting-waterfall-into-data/10559). A catalog label or particularly good reconstruction cannot provide independent orbit truth.

## Alternative implementation with Orekit

[Orekit's estimation guide](https://www.orekit.org/site-orekit-latest/architecture/estimation.html) describes batch least-squares and sequential estimation with TLE and other propagators. The [RangeRate source](https://github.com/CS-SI/Orekit/blob/develop/src/main/java/org/orekit/estimation/measurements/RangeRate.java) distinguishes one-way satellite-to-sensor and two-way measurements, in metres per second. Orekit is Java software under Apache License 2.0. Verify the API against the version selected, since constructors and data requirements change.

A possible design uses a TLE propagator builder initialized with a seed, a ground observer and station coordinates, one-way range-rate measurements, and a batch least-squares estimator. Configure UTC, Earth orientation and reference-frame data, and record the exact data bundle and version. Convert a calibrated one-way frequency observation to range rate using the chosen sign convention, approximately `rangeRate = -c * (f_rx - f_tx) / f_tx` for recession positive. This approximation presupposes a known stable emitted frequency and sufficiently small velocities. Its uncertainty is approximately `sigma_rangeRate = c * sigma_frequency / f_tx`. A free frequency offset or drift is not represented by simply treating all derived range rates as independent unbiased observations. Model these nuisance terms explicitly or calibrate them independently. Do not select the two-way option merely because a communication transponder is involved.

Inspect parameter drivers, convergence, residuals and parameter correlations before obtaining a TLE from the fitted TLE model. Use the library's supported TLE generation and serialization interfaces and repropagate the serialized result. This proposed Orekit route still requires development, including checks for which frequency nuisance parameters need custom code. An independent SGP4 implementation should check the exported lines and future predictions.

## Validation and interpretation

Preserve an evidence bundle containing the seed, candidate, timestamps, measured and reconstructed frequencies, corrections, site coordinates, calibration records, software revision, selection masks and fit configuration. Hash source files when practical. Keep the input and output identity distinct from any subsequently downloaded catalog element set.

* Check syntax, matching satellite identifiers, epoch, checksum and field ranges. Parse and propagate both the seed and output with an independent implementation at the fit epoch, across the fitted arc and across the withheld arc.
* Compare observed-minus-predicted frequency versus UTC for each station and pass. Report bias, RMS, maximum absolute residual, sampling and uncertainty. Look for systematic slope, curvature, discontinuities, station-specific offsets and residuals correlated with tuning changes.
* Compare the seed and candidate on identical held-out measurements. Fit and validation data must remain separate. If the same tracking TLE was used to reconstruct both, report that dependency. A catalog TLE provides an external comparison with its own uncertainty.
* Test whether the proposed downlink frequency model keeps the predicted signal within the receiver's acquisition window over the required horizon. For a linear transponder, evaluate uplink and downlink legs using its actual mapping and uncertainty. If frequency behavior, maneuver timing or identity is unresolved, do not claim a reliable operational correction.
* Short arcs, a single station, correlated frequency errors and free oscillator drift can produce a small residual with poor future predictions. Drag is especially difficult to infer from a short pass. Retain uncertainty and competing solutions. Gather longer and geometrically diverse arcs when possible.

These instructions were checked against the linked documentation and source on 2026-12-17. No live radio, local STRF build, downloaded waterfall fit or independent orbital truth validation was performed for this note. The [separate replay](passive-replay.md) has measured results using published data and the accompanying calculation programs.
