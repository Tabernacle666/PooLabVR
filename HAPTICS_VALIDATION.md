# HAPTICS validation — two commits

Creator Tool HAPTICS / PRESETS: SELECT up/down chooses preset; AUX cycles fields (A–Q); ADJUST changes the current field; SET up adds at NEW PRESET, auditions in TEST, or copies in COPY/DELETE; SET down deletes user presets only in COPY/DELETE. SET also requests persistence. HAPTICS / ACTIONS: SELECT up/down chooses action, right jumps category, left goes back. SET up/down selects preset including NO HAPTIC. ADJUST changes gain. AUX or right-stick click while SELECT is held toggles 0% / remembered gain without moving the cursor. A dash denotes mute; a question mark denotes not wired.

The existing 12 FeedbackCue events are routed through the same runtime; their audio path remains unchanged. Custom legacy haptics.ini values are imported once if no new library exists. File haptic_library.ini is under the persistent ORBIT profile directory. Default presets and actions are editable. Pending semantic events are intentionally not simulated; no synthetic collision / door event is inferred from proximity.

Runtime chooses PCM, then envelope, then standard OpenXR based on extension availability and success. Diagnostic line haptic_backend reports hand, backend and device rate. Runtime chunks are fixed-size; no scene traversal or GPU compute. Windows build and Meta Link validation are required; no measured frame-time claim.

Acceptance: launch BETA, open tool with empty right hand, test TOC/CLICK left/right/both, create a multi-segment preset and bind it, toggle mute via SELECT + stick click across several actions, restart and verify the preset, binding, intensity and restore gain, test shifts and turbine delta while cruising, validate no persistent vibration after focus or vehicle exit, check existing forest altitude graph and ship air impurity remain functional.


## Output calibration / no vibration
HAPTICS / OUTPUT: MASTER GAIN 0–500%, default 300%; 0 is global mute. BACKEND CORE (default during diagnosis) or AUTO (PCM/envelope/core). TEST LEFT, TEST RIGHT, TEST BOTH: SET up sends a 250 ms core vibration, independent of presets and action bindings, at master gain capped to 1.0. Select a test only when ready. Logs haptic_route (profile, mapping, bound sources, XR state), haptic_probe (actual XR result, amplitude, duration), haptic_submit (result transitions), haptic_backend (selected backend). XR_SUCCESS does not establish physical output. No Windows/Quest test in this environment.
