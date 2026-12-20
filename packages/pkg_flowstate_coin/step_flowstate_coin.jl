# GroundPay SSOT v1.1 (Julia 0-GC) — Zero-Inflation State-Space Conservation Money
# x(k+1) = clamp(exp(-lambda * dt_s) * x(k) + beta * novelty * rhythm_ok * u_k, 0, x_max)
# Zero-Inflation Conservation Law: sum(wallets) + ConservationPool(P) == M_fixed (Delta M == 0)
# Good spend (100 -> up to 120): Receiver gets amount + min(P, amount * 0.20 * tanh(x) * governor)
# Wash/Speculate (100 -> 95): 5% friction fee flows back into ConservationPool(P)

struct FlowStateOut
    x_next::Float64
    bonus_ratio::Float64
    friction_ratio::Float64
    effective_mult::Float64
    decay_factor::Float64
end

@inline function step_flowstate_coin(
    x_prev::Float64,
    dt_sec::Float64,
    u_activity::Float64,
    novelty::Float64,
    rhythm_ok::Float64,
    pool_governor::Float64,
    lambda_decay::Float64,
    beta_gain::Float64,
    x_max::Float64,
)::FlowStateOut
    dt = dt_sec < 0.0 ? 0.0 : (dt_sec > 86400.0 ? 86400.0 : dt_sec)
    decay = exp(-lambda_decay * dt)
    u_clamped = u_activity < 0.0 ? 0.0 : (u_activity > 2.0 ? 2.0 : u_activity)
    nov = novelty < 0.0 ? 0.0 : (novelty > 1.0 ? 1.0 : novelty)
    rhy = rhythm_ok < 0.0 ? 0.0 : (rhythm_ok > 1.0 ? 1.0 : rhythm_ok)
    gov = pool_governor < 0.0 ? 0.0 : (pool_governor > 1.0 ? 1.0 : pool_governor)
    raw = decay * x_prev + beta_gain * nov * rhy * u_clamped
    x_next = raw < 0.0 ? 0.0 : (raw > x_max ? x_max : raw)
    is_wash = (nov <= 0.01) || (u_clamped <= 0.01)
    friction = is_wash ? 0.05 : 0.0
    bonus = (!is_wash && nov > 0.5 && u_clamped >= 0.70) ? (0.20 * tanh(x_next) * gov) : 0.0
    return FlowStateOut(x_next, bonus, friction, 1.0 + bonus - friction, decay)
end
