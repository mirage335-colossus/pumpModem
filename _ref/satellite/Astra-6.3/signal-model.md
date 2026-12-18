# From satellite motion to the tones in the sound card

The quantity to predict is a **trajectory on each leg**, evaluated when the samples actually travel. A large, smooth shift can be easier to remove than a much smaller unpredictable step. Acquisition also needs the right tone order, word address and sample timing. A receiver can have the correct nominal frequency and still hear no useful signal.

The formulas here are derivations for a transparent frequency converter. [ITU-R M.1225, appendix on satellite Doppler, equations 3–6](https://www.itu.int/dms_pubrec/itu-r/rec/m/r-rec-m.1225-0-199702-i%21%21pdf-e.pdf#page=48) gives circular-orbit geometry including Earth rotation. [Kohl and Jondral, EUSIPCO 1996, Figs. 1–3](https://www.eurasip.org/Proceedings/Eusipco/1996/paper/c_7.pdf) show how inclination, orbit and observer displacement alter the curve and its symmetry. Their examples use 18 GHz. The geometry transfers through fractional frequency. Their RF hardware and channel assumptions need separate treatment. [JPL's DSN handbook 810-005, module 202D, §1.2](https://deepspace.jpl.nasa.gov/dsndocs/810-005/202/202D.pdf#page=6) distinguishes phase counting, one-way observations and coherent turnaround. Its turnaround ratio and sign convention must not be imported blindly into an inverting SSB payload.

## What moves quickly, and where?

With all vectors in one frame, define $\mathbf r=\mathbf r_s-\mathbf r_g$, $\rho=|\mathbf r|$, $\mathbf n=\mathbf r/\rho$, relative velocity $\mathbf v$ and acceleration $\mathbf a$. Positive range rate means recession. The first-order change, received minus emitted RF, and its rate are

$$
\dot\rho=\mathbf n\cdot\mathbf v,\qquad
\ddot\rho=\mathbf n\cdot\mathbf a+
\frac{|\mathbf v|^2-\dot\rho^2}{\rho},\qquad
d_f=-\frac{f}{c}\dot\rho,\qquad
\dot d_f=-\frac{f}{c}\ddot\rho .
$$

The angular motion term can dominate at close approach. At shortest range the first derivative of range vanishes, precisely where the frequency can be changing fastest. Peak elevation and minimum range need not coincide in an elliptical orbit. Approaching the horizon often reverses the problem, with large offset and modest rate, a long path, clutter and more precise pointing or masking requirements. A pass missing zenith can have a much smaller rate. The elevation at A need not resemble the elevation at B.

A checkable limit uses a stationary spherical Earth of radius $R$ and a circular overhead pass of radius $r=R+h$ with $n=\sqrt{\mu/r^3}$. Set closest approach at zero. Then

$$
\rho^2=h^2+4Rr\sin^2(nt/2),\quad \dot\rho=Rrn\sin(nt)/\rho .
$$

At the geometric horizon $\cos(nt)=R/r$ gives $|\dot\rho|=Rn$. At zenith $\ddot\rho=Rrn^2/h$. The [program](calculations/limits.py) and [output](calculations/limits.txt) use $R=6{,}371$ km, $\mu=398600.4418$ km³/s² and $c=299792.458$ km/s. Each cell below is **magnitude of shift at horizon in Hz / magnitude of slope at zenith in Hz/s** for one leg. It is inappropriate to place both maxima at the same point on a pass.

| Height | 29.450 MHz | 145.965 MHz | 435.640 MHz | UHF sweep over 5.12 s centered on zenith |
|---|---:|---:|---:|---:|
| 400 km | 709 / 13.6 | 3,515 / 67.4 | 10,491 / 201.2 | 1,029 Hz |
| 500 km | 694 / 10.6 | 3,439 / 52.4 | 10,262 / 156.3 | 800 Hz |
| 800 km | 651 / 6.1 | 3,225 / 30.1 | 9,625 / 89.7 | 459 Hz |
| 1,350 km | 582 / 3.1 | 2,887 / 15.4 | 8,615 / 45.8 | 235 Hz |

The 29 MHz column is relevant to an HF **downlink** such as AO-7 mode A. It gives no assurance of ionospheric penetration or reception with a small HF antenna. The VHF and UHF columns can be reversed for a U/V plan. The heights are illustrative, without identifying the spacecraft. Earth's rotation can increase or decrease the figures. They are not universal extrema. For an eccentric orbit use the actual velocity and range at each point. A fast low perigee can have greater curvature than any entry. The [earlier eccentric-orbit calculations](../Fable-5.2/calc/README.md) include a hypothetical 250 × 6,000 km orbit with about 421 Hz/s at 435.1 MHz at overhead perigee. It is a stress test, not an identified amateur service.

## Keep the three events separate

Let A emit at $t_1$, the satellite receive and translate at $t_2$, and B receive at $t_3$. For now assume zero transponder delay. Add a distinct satellite output time when delay matters. In a common inertial approximation,

$$
c(t_2-t_1)=|\mathbf r_s(t_2)-\mathbf r_A(t_1)|,\qquad
c(t_3-t_2)=|\mathbf r_B(t_3)-\mathbf r_s(t_2)|.
$$

For any such leg let $\mathbf l$ point **from emitter to receiver**, with velocities at the emission and reception events. Differentiating the travel equation gives the coordinate-time frequency factor

$$
q=\frac{dt_e}{dt_r}=\frac{c-\mathbf l\cdot\mathbf v_r}{c-\mathbf l\cdot\mathbf v_e}
\simeq 1-\dot\rho/c .
$$

Approach gives $q>1$. This is a vacuum propagation derivative for phase expressed in a common time coordinate. It omits proper-clock rate, refractive delay, polarization, multipath and electronics. A scale for a term of order $v^2/(2c^2)$ at 7.6 km/s is 0.14 Hz at 435.64 MHz. That is no complete relativistic correction. Time-varying hardware delay and phase have their own derivatives. [Jin et al., 2021, §2](https://www.raa-journal.org/issues/all/2021/v21n8/202203/P020220324599027769288.pdf#page=3) discuss additional light-time terms and numerical sensitivity in precision two-way tracking. Their accuracy goal goes well beyond this study.

Let the nominal satellite input and output centers be $U,D$. The mapping in satellite frequency coordinates is $F_{out}=D+s(F_{in}-U)+b_T$, with $s=-1$ for inversion, $+1$ otherwise, and translation error $b_T$ in Hz. With leg factors $q_u$ and $q_d$,

$$
F_B=q_d\{D+s[q_u F_A-U]+b_T\}.
$$

A frequency perturbation at A is multiplied by $s q_u q_d$. A perturbation of the translator is multiplied by $q_d$. This formula models a locally unit-magnitude conversion slope. Other architectures need their actual mapping. An ideal bent pipe carries user waveform phase through mixers, sometimes conjugated. A radio that decodes bits and remodulates them can reset phase and timing completely.

For fixed emission $F_A=U$ and zero translator error, the first-order remote shift is $s d_U(A)+d_D(B)$. The same-station echo approximately has shift $-(D+sU)\dot\rho_A/c$. The difference-frequency rule is a special case. It does not hold between independent stations. Even the echo need not have the same sign as the remote path, as the [historical replay](historical-replay.md) demonstrates.

**Sign check.** On the nominal RS-44 frequency pair, A approaching at 5 km/s gives +2,434.43 Hz at the satellite. B receding at 3 km/s gives −4,359.42 Hz on its leg. Inverting combines these to −6,793.85 Hz. A hypothetical noninverting conversion gives −1,924.98 Hz. These signed rates are an algebra test, without a claim that a particular pass attains them together. At A the uplink needs a **lower** transmitted RF to keep the satellite input fixed. At B the expected RF is **lower** because the satellite is receding. The causes differ.

## Place the signal once in satellite coordinates

[Paul Williamson's AMSAT article](https://www.amsat.org/the-one-true-rule-for-doppler-tuning/) explains why correcting both radios reduces the tendency of simultaneous contacts to drift into one another. A useful cooperative hypothesis is that peers agree on a fixed nominal satellite input $U+x$ and output $D+sx$. The sender commands $(U+x)/\hat q_u$ and the receiver predicts $\hat q_d(D+sx+\hat b_T)$. Each can do this using its own location. The sender need not know every listener's position to remove its own motion. Both locations are needed to predict a specific common window or reconstruct a noncompensating sender's uplink from geometry.

If $\delta\dot\rho$ is actual minus predicted range rate, the approximate post-correction error in RF coordinates is

$$
e_B \simeq -s\,(U+x)\delta\dot\rho_A/c
-(D+sx)\delta\dot\rho_B/c+s b_A+(b_T-\hat b_T)+b_{R,B}+s p_u+p_d .
$$

Here $b_A$ is emitted RF error, $b_{R,B}$ is the signed error in the reported RF at B, and $p_u,p_d$ include additional propagation frequency terms. Add measurement noise at the observation step. Carry timing error either through the range-rate evaluation or as its linearized derivative, never twice. The same state error projects onto both legs. An independent root-sum-square calculation may destroy genuine cancellation or miss reinforcement. Given shared state covariance $P$ and signed Jacobian $J$, use $JPJ^T$ with cross terms or a bounded perturbation set when no distribution is defensible.

With incomplete oscillator knowledge there are two objectives. Maintain the input inside the satellite receiver's usable band and put the output inside the remote capture. Moving the uplink to chase a translator error inferred at B may help the latter while violating the former. If several users independently chase a common drift, their relative placements can change. A conservative first comparison keeps the input assignment stable and absorbs translation uncertainty at reception where feasible. A validated common uplink correction might work better if the payload's own receive filter moves. The filter center and the output frequency law must be measured separately.

## Sideband, tone order and the time axis

Define $a_T,a_R=+1$ for upper sideband, −1 for lower. With suppressed-carrier dials $L_T,L_R$, transmit audio $u>0$ becomes $F_A=L_T+a_Tu$. Receive audio is $v=a_R(F_B-L_R)$ when that sideband passes. Thus $dv/du=a_R s a_T q_d q_u$. For an inverting transponder, LSB transmit and USB receive preserve the order, as do USB transmit and LSB receive if permitted. The same sideband at both ends reverses the order. A known pair of asymmetric test tones catches a sign error that a center tone cannot. Check complex phase convention too. A double conjugation can preserve tone order while an unintended residual rotation still destroys coherent scoring.

For illustration in the satellite rest frame with zero errors and motion, use LSB at A, USB at B, and a 1,550 Hz audio center. The algebra gives $L_T=145{,}966{,}550$ Hz and $L_R=435{,}638{,}450$ Hz. Raising the input audio by 100 Hz lowers input RF by 100 Hz, raises output RF by 100 Hz and raises recovered audio by 100 Hz. These are synthetic sign checks, not a channel assignment or instructions to transmit. A radio displaying a passband center or applying a data-mode offset needs a different dial translation.

The transmitted waveform envelope is evaluated at $t_1(t_3)$, so its time scale changes by $q_u q_d$ **regardless of inversion**. Conjugation reverses spectral offsets, not causality. At 40 ppm a 5.12 s word compresses by about 205 µs and 1.1 kHz of baseband offset changes by 0.044 Hz. Over 600 s a constant 40 ppm would move a sample boundary by 24 ms. Real Doppler varies and changes sign, so integrate the trajectory. Audio reference errors can be larger. A common carrier derotation does not remove time dilation. Compare residual timing with the receiver's actual grid and search before deciding whether to resample. See [clock measurements](clocks-and-stability.md) and [Matrix evidence](matrix-receiver.md).

A time-dependent mixer uses phase $2\pi\int^t f_{\rm corr}(\tau)d\tau$ with the sign appropriate to the signal plane. Multiplying instantaneous frequency by elapsed time generally introduces an extra $t\dot f$ term. If a causal controller holds the previous value for $\Delta$ seconds under bounded rate $L$, its frequency error can reach $L\Delta$. A known midpoint value limits this component to $L\Delta/2$. Linear interpolation with bounded second derivative $M$ gives a maximum interpolation error $M\Delta^2/8$ between exact knots. These elementary bounds do not include command latency, phase jumps, filter transients or missed commands. Even a perfect numerical oscillator after the radio cannot restore missing spectrum.

## How much of a time shift can a beacon reveal?

The [observation chapter](observations.md) motivates a scalar time correction. Its usefulness depends on what else is unknown. For frequency samples at times $t_i$ with a small curve shift $\delta$, write $y_i-d(t_i)\approx a_i\delta+b_0+b_1(t_i-\bar t)+\epsilon_i$ with $a_i=d'(t_i)$. Let $a_\perp$ be the derivative column after projecting away whichever nuisance columns are fitted. For independent equal-variance errors of standard deviation $\sigma_f$, the linearized least-squares standard deviation of time is $\sigma_f/\|a_\perp\|$. A zero norm means the timing information is absent. For colored noise whiten first. If the assumed oscillator class is wrong, a low formal variance can coexist with a biased prediction.

The [calculation](calculations/limits.txt) uses a 500 km circular overhead pass at 435.64 MHz, one independent 1 Hz standard-deviation estimate per second including both endpoints. Center times are measured from zenith. Values are **formal local standard deviations in milliseconds**. Large values indicate weak conditioning and can exceed the regime in which linearization is meaningful.

| Center | Span | Samples | Known offset and slope | Fit offset | Fit offset and slope |
|---:|---:|---:|---:|---:|---:|
| 0 s | 4 s | 5 | 2.86 | 5,293 | 5,293 |
| 0 s | 12 s | 13 | 1.78 | 446 | 446 |
| 0 s | 60 s | 61 | 0.89 | 11.1 | 11.1 |
| 0 s | 180 s | 181 | 0.73 | 1.82 | 1.82 |
| +60 s | 12 s | 13 | 4.18 | 51.2 | 1,579 |
| +60 s | 60 s | 61 | 1.72 | 5.01 | 36.9 |

Near the symmetric center the derivative column is even, so a linear drift column adds no loss after removing the mean in this idealization. On a shoulder, an unknown slope can absorb almost all the variation left after removing offset. High slew produces sensitivity to a timestamp error and may still provide very little ability to *estimate* that error. A calibrated clock, a longer arc containing curvature, a second independent view or simply refreshing the elements can be worth more than denser short-arc samples. This calculation assumes no missed detections, aliasing, phase slips, selective fading or false locks. None of those assumptions should be built into a service forecast.
