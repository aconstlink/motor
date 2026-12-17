# Audio: from capture to a kick

**Source trace at `f9934c9`, Windows / OpenAL.** Do not generalize this
loopback path to playback, another backend or another operating system.

## Whose samples are these?

1. The [Win32 carrier](../platform/application/win32/win32_carrier.cpp)
   starts the OpenAL backend. [app::carrier_update](../application/app.cpp)
   gates audio independently of fixed updates. [system::on_audio](../audio/system.cpp)
   calls the app on the submitting thread only when the command engine accepts
   a frame. The audio thread runs backend `begin`, queued work and `end`.
2. [the_app::on_audio](../demo/the_app/on_audio.cpp) configures `what_u_hear`
   on the first callback, calls `capture(&_co)` and copies data from `_co`.
   [frontend::capture](../audio/frontend.hpp) queues that pointer. The copy
   does **not** wait for the command just submitted. The first spectrum can
   be empty. Keep the [capture object](../audio/object/capture_object.hpp)
   alive through command consumption.
3. [oal_backend::capture](../platform/audio/oal/oal.cpp) refreshes a shared
   capture window on the first active request in the batch, then copies it
   to requesting objects. The Windows [capture helper](../platform/audio/audio_capture_helper.cpp)
   selects [WASAPI loopback](../platform/audio/wasapi/wasapi_capture_helper.cpp).
   Inspect the active `capture_what_u_hear_samples` path, not the disabled
   synthetic source or older normalization experiments.

## What the numbers mean

- The rolling window keeps the latest 2,048 mono samples. It applies a Hann
  window before [the FFT](../math/dsp/fft.hpp). The 1,025 reported bins
  include DC and Nyquist. For each bin the backend divides the magnitude by
  the Hann window sum, doubles interior amplitudes, then **squares** the
  result. These are not amplitudes, decibels or fractions of the loudest bin.
- [frequency_bands::for_each](../audio/util/frequency_bands.hpp) maps both
  ends with `ceil(hz / bin_width)`, caps them at the bin count and excludes
  the end. Use callback index `g` for the full spectrum, `i` within the band.
  At the configured 48 kHz, spacing is 23.4375 Hz. The demo sums bins 2
  through 10 for `[40, 250)` Hz. This is a calculation, not a measured rate.
- [envelope](../audio/util/envelope.hpp) selects attack on a rise, release
  otherwise. Its coefficient is `1 - exp(-dt / tau)`, in seconds.
  [onset_detector::update](../audio/util/onset_detector.hpp) compares that
  envelope with a floor and the **previous** moving reference times the
  trigger ratio. It disarms on a hit and rearms below the lower ratio or
  floor. It then updates the reference.
- `update` returns the event for this evaluation. `onset_value()` returns
  a signal set to 1 on a hit and multiplied by `exp(-dt / 0.1)` even on the
  triggering update. A threshold on this value can stay true across several
  scene updates. Do not count those samples as independent kicks.

## Checks before tuning the detector

These are diagnostic suggestions, not established failures.

- **Wrong frequency:** compare the endpoint mix rate from `GetMixFormat`
  with the rate used by `capture_samples` for bin labels. A 93.75 Hz tone
  at 48 kHz should peak near bin 4. Check the peak, not a single nonzero bin.
- **Late or repeated events:** compare the audio callback interval, the
  supplied `ad.sec_dt` and the number of scene updates. The app builds the
  audio delta from `_update_interval`, although `before_audio` uses
  `_audio_interval`. Log raw band sum, envelope, reference, armed state,
  event and decay separately before changing thresholds.
- **Timeline replay:** live capture is independent of demo time. For a
  reproducible [wire](architecture.md) check, replay fixed events or drive
  a manual trigger before adding the capture path back.
