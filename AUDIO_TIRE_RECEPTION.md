> Archive du banc Big Red à la révision `44dec185`. Utiliser `audio_bigred.bat` pour retrouver ce banc. Le lancement courant de `team/audio` ouvre la GT sur la Transcanadienne.

# AUDIO #250 — Big Red reception 01
Run `pull_compile_run.bat` on `team/audio`, then `run.bat` for subsequent sessions. Both select the audio lab on this branch.
- The Big Red is the only ground vehicle admitted. Two adjacent strips (805 m × 16 m each) begin at its parking site and have separate surface coefficients. Steering across the seam changes each contact independently.
- Asphalt: stronger periodic lug excitation, brighter spectrum. Packed dirt: more broadband granular rolling, softer impacts. These are authored starting points, not recorded measurements.
- Front and rear have separate tread signatures. The two rear tires share one angular clock with fixed tread indexing, independent contact/material, noise and stereo position. The rig currently assigns identical travel to the front and rear: no independent front slip, tire load or pressure is fabricated. Future mechanical telemetry can supply distinct wheel speeds without changing the mixer.
- Existing 48 kHz/480-frame engine stream; stereo mixing before PCM16. No additional device or worker per tire. No Doppler, HRTF or other vehicle signatures in this increment.
- Limited local forest population, original buildings retained as acoustic/visual references. No global engine/asset branch modifications.
- Windows/Quest listening, compile and timing acceptance still required; no claim of measured performance.

## Live perceptual calibration
VEHICULES > TIRES: ON/OFF, SOLO, master dB, eight fixed speed knots (0/10/25/50/75/100/150/250 km/h) with -24..+24 dB each. Linear interpolation in dB; no frequency changes. SET - on FACTORY RESET restores all tire parameters. Existing profile persistence applies to each live value; SET + marks the current user value.
VEHICULES > TIRES COEFF: independent front and rear gains, rolling/impact gains, brightness, impact resonance time, separate asphalt/dirt gain, lug energy and filter tone, stereo width. Factory multipliers 100% preserve the initial sound. Coefficients are perceptual, not changes to the vehicle mechanics. Extreme boosts can saturate PCM output; SOLO separates tire audition from engine mixing.

## Tonal iteration
The lug component now includes a phase-coherent band-limited harmonic bank (orders 1..5 of each existing lug-passage fundamental), with authored broad carcass response and a smooth speed-dependent crossfade. No synthetic fixed musical notes: frequencies track the two mechanical clocks. CHANT=0 restores the previous noise-only path. TIRES COEFF exposes CHANT, HARMONIQUE 2, HARMONIQUE 3, HARMONIQUES 4/5, CHANT TERRE and CHANT PLEIN. Defaults: 100%, 100%, 100%, 100%, 55%, 35 km/h respectively. Existing tuning and profile ordinals retained. No measured tire resonance data or VR listening validation yet.
