#!/usr/bin/env python3
"""Reproduce hypothetical antenna loss conversions. No radio data is calibrated here."""
import math

# Ideal impedance mismatch at the load, with a matched source and no
# transmitter foldback or separate feedline loss.
swr_values = (1.0, 1.2, 1.5, 2.0, 3.0, 5.0, 10.0)
print("ideal_load_mismatch_no_line_loss")
print("swr reflection_coefficient reflected_fraction accepted_fraction loss_db")
for s in swr_values:
    rho = (s - 1.0) / (s + 1.0)
    reflected = rho * rho
    accepted = 1.0 - reflected
    loss = -10.0 * math.log10(accepted)
    print(f"{s:.1f} {rho:.6f} {reflected:.6f} {accepted:.6f} {loss:.3f}")

nominal_w = 20.3
reference_eirp = 5.0 * 10**(7.0 / 10.0)
net_gain_db = 10.0 * math.log10(reference_eirp / nominal_w)
print("\nconditional_reference")
print(f"nominal_setting_w={nominal_w:.1f}")
print(f"net_gain_db_for_reference_eirp={net_gain_db:.3f}")
for loss_db in (0.0, 0.25, 0.5, 1.0, 3.0, 6.0):
    p = nominal_w * 10.0 ** (-loss_db / 10.0)
    relative_pct = 100.0 * (1.0 - p / nominal_w)
    eirp = p * 10.0 ** (net_gain_db / 10.0)
    print(f"loss_db={loss_db:.2f} remaining_from_20.3W={p:.3f}W reduction_pct={relative_pct:.1f} conditional_EIRP={eirp:.2f}W")
