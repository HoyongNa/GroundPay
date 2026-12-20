# GroundPay SSOT (Julia 0-GC) — State-Space Provenance Money
# x(k+1) = clamp(exp(-lambda * dt_s) * x(k) + beta * novelty * rhythm_ok * u_k, 0, x_max)
# Value(k) = 1.00 (Base Stable) + 0.25 * tanh(x(k+1)) (Provenance Bonus)

struct FlowStateOut
    x_next::Float64
    bonus_ratio::Float64
    effective_mult::Float64
    decay_factor::Float64
end

@inline function step_flowstate_coin(
    x_prev::Float64,
    dt_sec::Float64,
    u_activity::Float64,
    novelty::Float64,
    rhythm_ok::Float64,
    lambda_decay::Float64,
    beta_gain::Float64,
    x_max::Float64,
)::FlowStateOut
    dt = dt_sec < 0.0 ? 0.0 : (dt_sec > 86400.0 ? 86400.0 : dt_sec)
    decay = exp(-lambda_decay * dt)
    u_clamped = u_activity < 0.0 ? 0.0 : (u_activity > 2.0 ? 2.0 : u_activity)
    nov = novelty < 0.0 ? 0.0 : (novelty > 1.0 ? 1.0 : novelty)
    rhy = rhythm_ok < 0.0 ? 0.0 : (rhythm_ok > 1.0 ? 1.0 : rhythm_ok)
    raw = decay * x_prev + beta_gain * nov * rhy * u_clamped
    x_next = raw < 0.0 ? 0.0 : (raw > x_max ? x_max : raw)
    bonus = 0.25 * tanh(x_next)
    return FlowStateOut(x_next, bonus, 1.0 + bonus, decay)
end
