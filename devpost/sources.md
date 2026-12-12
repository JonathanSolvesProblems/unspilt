# Sources

Every number the product uses or the page states traces to a line here: a named
published source, or the file in this repository that measured it.

## Published

| Claim or method | Source |
|---|---|
| The recordings: 11 transradial amputees, 12 Delsys Trigno electrodes at 2 kHz, up to 10 repetitions of up to 49 movements | Atzori M. et al., "Electromyography data for non-invasive naturally-controlled robotic hand prostheses", Scientific Data 1, 140053 (2014). https://www.nature.com/articles/sdata201453 ; data: https://ninapro.hevs.ch/instructions/DB3.html |
| The train/test protocol (repetitions 1, 3, 4, 6 train; 2 and 5 test) | Same paper, as used across Ninapro benchmarks |
| Adults reject 23% of electric and 26% of body-powered upper-limb prostheses (mean over 25 years of studies) | Biddiss E., Chau T., "Upper limb prosthesis use and abandonment: a survey of the last 25 years", Prosthetics and Orthotics International 31(3):236-257 (2007). PMID 17979010 |
| Time-domain EMG features (mean absolute value, waveform length, zero crossings, slope sign changes) | Hudgins B., Parker P., Scott R.N., "A new strategy for multifunction myoelectric control", IEEE Trans. Biomed. Eng. 40(1):82-94 (1993) |
| Shrinkage covariance in the decoder | Ledoit O., Wolf M., "A well-conditioned estimator for large-dimensional covariance matrices", J. Multivariate Analysis 88(2):365-411 (2004); as implemented in scikit-learn's LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto") |
| Electrode shift can make a myoelectric hand open or close unexpectedly; "Imagine you are carrying a drink and your hand suddenly opens, or that you are reaching for your glass and your hand will not open."; "This unpredictability can limit how much the person trusts the prosthesis and how well they can control it."; 14 of 20 NHS prosthesis users (70%) had the hand move when it should not | Chadwell A., Prince M., Head J. (clinical prosthetist, over 30 years), Galpin A., Thies S., Kenney L., "Why Does My Prosthetic Hand Not Always Do What It Is Told?", Frontiers for Young Minds 10:786663, published Sept 15, 2022. doi:10.3389/frym.2022.786663, https://kids.frontiersin.org/articles/10.3389/frym.2022.786663 . Wording checked on the page Dec 6, 2026. Limit, stated by the same article: the number of unexpected activations was not related to how long people wore the hand at home, so cite it for trust, not abandonment |
| The cup shot's recording: Ninapro DB3 subject 9, right hand amputated (right-handed), age 44, accident, 14 years since the amputation, 14 years of myoelectric prosthesis use | Ninapro DB3 page, subject table, row 09: https://ninapro.hevs.ch/instructions/DB3.html . Checked Dec 12, 2026 |
| Why subject 9 for the cup shot | Measured with `scripts/cup_loop.py 9 0 0`: their first held-out power attempt, then their own first "open" attempt, looped; the Python reference hand goes open, power, open on every pass at 20 of 20 window alignments. The same loop for subject 3 does so at 0 of 20 (their power attempts often close in tripod), so subject 3 stays on the other replays. On the Pi, Dec 12: three passes, then a crash and a hang each held mid-grip, then three more passes, all open, power, open |
| The other replays' recording: Ninapro DB3 subject 3, right hand amputated (right-handed), age 50, accident | Ninapro DB3 page, subject table, row 03: https://ninapro.hevs.ch/instructions/DB3.html . Checked Dec 6, 2026. Not used: the same row's prosthesis-use years (8) exceed its years since amputation (5), so neither figure is quoted |
| QNX licence: no published performance or functional evaluations of QNX-provided software; evaluating your own software is fine | QNX Everywhere licence, section 4.6(i), as read by the organisers on the QNX Global Hackathon forum, thread 45882, John Hanam (Nov 27, 2026) and Sara S (Nov 30, 2026) |

## Measured in this repository

| Claim | File |
|---|---|
| 126 held-out attempts by 11 amputees; right grip on the first try, let go, moved on its own, held to the end of the rest; per-amputee median time from the start of the movement to the grip | `results/reference/summary.json` (the Python reference, host/export.py), and the same counts from the QNX runs in `results/qnx/report.json` |
| C equals Python on all 24,400 decisions; the C trainer equals scikit-learn | `make test` (scripts/check_equivalence.sh, scripts/check_trainer.sh) |
| What a decision needs to move the hand (deadline, order, confidence) | `tests/test_gate.c`, `tests/test_controller.c` (`make test-unit`) |
| The 79 planted failures and the expected outcome of each | `faults/expected.json`, committed Nov 30, 2026 at 06:10 (the commit "Tuned controller ..."), before the first failure run, whose results were committed the same day at 11:51 |
| Tuning choices, made on training repetitions only | `results/tuning.json` (host/tune.py) |
| 74 of the 79 planted failures came while the hand held a grip, and no held grip let go in any of them, on either target; the final runs held all 79; in an earlier QEMU run that morning one of the 5 planted on an open hand closed it (amputee 3, attempt 1, a garbage burst) | `faults/expected.json` (the `grip` of each failure: 1 is open), and each failure's `held` in the `faults` section of `results/qnx/report.json` and `results/pi/report.json`; the earlier run in `results/qnx-dec12-first/` (its `report.json`, and `s3-faults.csv` with `s3-faults.status.json`) |
| A burst of 20 random decisions closes an open hand about 1 time in 87, and opens a held grip about 1 time in 40,000 | `host/garbage_odds.py` (exact, from the garbage generator in src/decoder/decoder.c and the tuned rule in results/tuning.json) |
| QNX runs: decisions identical to the reference, failures held, both ablations | `results/qnx/report.json`, its `*_totals` and `*_summary` keys (host/score_qnx.py; runs of Dec 12, 2026, QEMU x86_64, `scripts/qemu_eval.sh`; the build in the repository) |
| The same 44 runs on the Raspberry Pi 4 give the same grip results in every mode, the clean runs match the Python reference decision for decision in 11 of 11, and every run drove the real servo board with no failed write | `results/pi/report.json` and the `"output"` and `"output_errors"` fields of `results/pi/*.status.json` (runs of Dec 12, 2026, QNX 8.0 quick start image, `scripts/pi_eval.sh` with `UNSPILT_OUTPUT=pca9685`, on the build of that morning; see the README for what changed after) |
| The decoder's type is refused the I2C bus under the enforced policy, and the replay still matches the reference | `results/qnx-secpol-secure/secpol-check.txt` and `report.json` (`scripts/qemu_secpol.sh`) |
| The decoder trained on the QNX target gives the reference's decisions for all 11 amputees | `results/qnx-trainer/` (`scripts/qemu_trainer.sh`) |
