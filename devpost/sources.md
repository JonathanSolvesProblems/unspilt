# Sources

Every number the product uses or the page states traces to a line here: a named
published source, or the file in this repository that measured it.

## Published

| Claim on the page | Source |
|---|---|
| The recordings: 11 transradial amputees, 12 Delsys Trigno electrodes at 2 kHz, up to 10 repetitions of up to 49 movements | Atzori M. et al., "Electromyography data for non-invasive naturally-controlled robotic hand prostheses", Scientific Data 1, 140053 (2014). https://www.nature.com/articles/sdata201453 ; data: https://ninapro.hevs.ch/instructions/DB3.html |
| The train/test protocol (repetitions 1, 3, 4, 6 train; 2 and 5 test) | Same paper, as used across Ninapro benchmarks |
| Controller delay should be about 100 ms (fast grasps) to 125 ms (slow), and performance falls as delay grows | Farrell T.R., Weir R.F., "The Optimal Controller Delay for Myoelectric Prostheses", IEEE Trans. Neural Syst. Rehabil. Eng. 15(1):111-118 (2007). doi:10.1109/TNSRE.2007.891391. 20 able-bodied subjects, Box and Block Test, delays from about 0 to 300 ms |
| Adults reject 23% of electric and 26% of body-powered upper-limb prostheses (mean over 25 years of studies) | Biddiss E., Chau T., "Upper limb prosthesis use and abandonment: a survey of the last 25 years", Prosthetics and Orthotics International 31(3):236-257 (2007). PMID 17979010 |
| Time-domain EMG features (mean absolute value, waveform length, zero crossings, slope sign changes) | Hudgins B., Parker P., Scott R.N., "A new strategy for multifunction myoelectric control", IEEE Trans. Biomed. Eng. 40(1):82-94 (1993) |
| Shrinkage covariance in the decoder | Ledoit O., Wolf M., "A well-conditioned estimator for large-dimensional covariance matrices", J. Multivariate Analysis 88(2):365-411 (2004); as implemented in scikit-learn's LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto") |
| Pattern-recognition control is a clinical method (Coapt, from the Shirley Ryan AbilityLab) | Shirley Ryan AbilityLab, Levi Hargrove profile: https://www.sralab.org/researchers/levi-hargrove-phd |
| Electrode shift can make a myoelectric hand open or close unexpectedly; "Imagine you are carrying a drink and your hand suddenly opens, or that you are reaching for your glass and your hand will not open."; "This unpredictability can limit how much the person trusts the prosthesis and how well they can control it."; 14 of 20 NHS prosthesis users (70%) had the hand move when it should not | Chadwell A., Prince M., Head J. (clinical prosthetist, over 30 years), Galpin A., Thies S., Kenney L., "Why Does My Prosthetic Hand Not Always Do What It Is Told?", Frontiers for Young Minds 10:786663, published Sept 15, 2022. doi:10.3389/frym.2022.786663, https://kids.frontiersin.org/articles/10.3389/frym.2022.786663 . Wording checked on the page Dec 6, 2026. Limit, stated by the same article: the number of unexpected activations was not related to how long people wore the hand at home, so cite it for trust, not abandonment |
| The demo's recording: Ninapro DB3 subject 3, right hand amputated (right-handed), age 50, accident | Ninapro DB3 page, subject table, row 03: https://ninapro.hevs.ch/instructions/DB3.html . Checked Dec 6, 2026. Not used: the same row's prosthesis-use years (8) exceed its years since amputation (5), so neither figure is quoted |
| QNX licence: no published performance or functional evaluations of QNX-provided software; evaluating your own software is fine | QNX Global Hackathon forum, thread 45882, John Hanam (Nov 27, 2026) and Sara S (Nov 30, 2026) |

## Measured in this repository

| Claim | File |
|---|---|
| 126 held-out attempts; first try, let go, moved on its own, held through | `results/validation_db3_v1.json` (host/validate_db3.py) |
| C equals Python on every decision | `make test` (scripts/check_equivalence.sh) |
| Pre-registered faults and their expected outcomes | `faults/expected.json`, committed in 4b08906 before any fault run |
| Tuning choices, made on training repetitions only | `results/tuning.json` (host/tune.py) |
| QNX runs: decisions identical to the reference, faults held, both ablations | `results/qnx/report.json` and its `*_totals` / `*_summary` keys (host/score_qnx.py; runs of Nov 30, QEMU x86_64, `scripts/qemu_eval.sh`) |
| The same 44 runs on the Raspberry Pi 4 give the same grip results in every mode, and the clean runs match the Python reference decision for decision in 11 of 11 | `results/pi/report.json` (runs of Dec 6, QNX 8.0 quick start image, `scripts/pi_eval.sh`; compared with `results/qnx/report.json` grip count by grip count) |
