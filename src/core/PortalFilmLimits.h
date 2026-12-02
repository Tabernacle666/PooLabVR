#pragma once
namespace OASIS::PortalFilmLimits {
// Physical transmission cannot become negative even at grazing incidence.
inline constexpr float OpacityMax=1.f/1.30f;
// Reference output width of the existing normalized screen-space shift.
inline constexpr float RefractionMax=2720.f;
// Highest idle angular frequency is .53 radians per unit of pattern time.
// Nyquist at the 72 Hz product target, radians/second.
inline constexpr float PatternMax=3.14159265358979323846f*72.f/.53f;
// One isolated ripple reaches the existing crest saturation at this gain.
inline constexpr float StrengthMax=4.f/.55f;
// One displayed frame at the original slowed ripple clock.
inline constexpr float DurationMin=.40f/72.f;
// Beyond this age the inner edge (.016+.55*t)-(.038+.036*t)
// has left even a diameter of the normalized disk.
inline constexpr float DurationMax=(2.f+.022f)/.514f;
}
