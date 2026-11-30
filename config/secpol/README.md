# Security policy

The promise: the decoder, the process that is allowed to fail, has no path to the bus the
servo board sits on. Only the hand controller does, and it moves the hand only on decisions
that pass its deadline and grip rules.

The policy is not written by hand. QNX's `secpolgenerate` recorded it on the QEMU target
while the system booted, took SSH logins, and ran Unspilt with each component in its own
type (`emgd_t`, `decoder_t`, `handd_t`, started by SLM), clean and with planted faults:

- [qemu-recorded.secpol](qemu-recorded.secpol): everything the target did, as recorded.
  It includes one connection the decoder must never have: `target/secpol_check.sh` opens the
  I2C bus (type `i2c_t`) once as `handd_t` and once as `decoder_t`.
- [qemu-enforced.secpol](qemu-enforced.secpol): the same policy with exactly that grant
  removed, written by [host/secpol_enforce.py](../../host/secpol_enforce.py). One line differs.

The recording shows what each Unspilt process needs: the decoder connects only to the file
system (`devb_t`), `emgd_t` and `handd_t`; `emgd_t` attaches `/dev/emg`; `handd_t` attaches
`/dev/hand` and its decision channel and connects to the bus and to the system logger
(slogger2, for its slog2 events). The hand controller kills a
hung decoder without any extra ability, because both run as the same user.

Result with the enforced policy (results/qnx-secpol-secure/): `handd_t` opens the bus,
`decoder_t` is refused with EPERM, and amputee 1's replay is identical to the reference,
with all four planted faults held. QEMU has no I2C hardware, so `secprobe` stands in for the
bus driver at `/dev/i2c1`. Reproduce with `scripts/qemu_secpol.sh record`, then `enforce`.

A second check (`scripts/qemu_secpol.sh tune`): booting with the enforced policy as
secpolgenerate's base, a fresh full run (boot, SSH, copies, the typed replay with faults,
the bus check) produced no rule the enforced policy lacks
([results/qnx-secpol-tune/policy-updates.txt](../../results/qnx-secpol-tune/policy-updates.txt)).

The image that boots straight into Unspilt (`scripts/qemu_boot.sh`) has its own pair,
recorded and enforced the same way, because its system starts from SLM rather than a
script: [boot-recorded.secpol](boot-recorded.secpol) and
[boot-enforced.secpol](boot-enforced.secpol). The recording run includes what a browser
does to the web view (its type, `unspilt_web_t`, may connect to `handd_t`, `emgd_t`, the
network stack and the file system), a crash and a hang of the decoder, and the bus check.
Under the enforced policy: the page and the live stream work, the hand controller kills
the hung decoder and SLM restarts it, and `decoder_t` is refused the bus
([results/qnx-boot-enforce/](../../results/qnx-boot-enforce/)).

Not yet on the Raspberry Pi: its quick start image runs without a policy, and its own
driver types would be recorded the same way.
