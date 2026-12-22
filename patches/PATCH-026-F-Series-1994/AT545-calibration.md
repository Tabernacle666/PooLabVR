# AT545 / TC-290 — calibration and evidence

Sources:
- Allison service manual SM1241EN (1996), sections 2-13/14/18, table 3-8, page 47 of scan: https://www.manualslib.com/manual/2887156/Allison-Transmission-At-540.html?page=47
- Allison capacity-band diagram C-6-PB60-08, March 1984: https://www.numeralkod.com/cross/archivemanuals/allison/cycling%20sales%20tech%20data%20book%20sa1862/part%207.pdf#page=3
- TC-290 specification (1.72, Kp 80.8 SI): https://www.scribd.com/document/942556929/at545-gr
- Ford 6.6L diesel service manual, engine systems and components, governor: https://www.dtnaecomponents.com/Ford/DieselEngine/1986DieselEngine6_6Liters/Ford6_6LiterDieselEngine1986.pdf

Selected configuration: AT545 later-production 2600-rpm G/M valve body, TC-290 non-lockup, Ford 6.6 L.
Full-throttle transmission-output shift ranges: 595–655, 955–1090, 1595–1735 rpm.
Closed-throttle automatic downshift ranges: 40–370, 460–650, 550–780 rpm.
The exact valve body installed on a particular B700 is not identified. Intermediate throttle, automatic D kickdown and clutch transition are modeled estimates. Manual-range forced downshift figures are not substituted for D kickdown.

Converter uses the published stall capacity and ratio. The 1984 general capacity band has reference lines at speed ratios .80 and .915; rounded normalized capacity values are estimates inferred from this diagram, not a digitization of the TC-19082 map. Off-stall torque-ratio curve, coupling point and overrun curve are estimated. No lockup; both shaft speeds and torques are computed independently of audio. The converter cannot create mechanical power. Heat-loss power is computed from input minus output. A reduced-order continuous effective ratio approximates the hydraulic clutch transition; not a complete hydraulic circuit or clutch heat model. The Ford all-speed governor is retained, with a centrifugal-force-based assumed linkage law. Real linkage calibration and measured pump/turbine curves remain required for exact fidelity.

Regression: tools/BusRoadBench.cpp checks stall, signed energy balance, hysteresis and 72 Hz road response at full and half throttle. No target speed or timed gear-change script.
