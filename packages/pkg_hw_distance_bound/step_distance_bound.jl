# GroundPay SSOT (Julia 0-GC) — Nanosecond Hardware Clock Distance Bounding
# Detects NFC/BLE Relay Attacks using ARMv8-A CNTVCT_EL0 round-trip excess over Kalman floor.

struct DistanceBoundOut
    ok::Int32
    floor_ns::Float64
    excess_ns::Float64
    est_extra_m::Float64
end

@inline function step_distance_bound(
    floor_ns::Float64,
    rtt_ns::Float64,
    max_excess_ns::Float64,
    alpha_down::Float64,
    alpha_up::Float64,
)::DistanceBoundOut
    f = floor_ns <= 0.0 ? rtt_ns : floor_ns
    excess = rtt_ns - f
    relay_ok = excess <= max_excess_ns ? Int32(1) : Int32(0)
    # Asymmetric Kalman floor tracker: tracks true local NFC hardware floor, immune to relay spikes!
    next_floor = if relay_ok == Int32(1)
        rtt_ns < f ? (f + alpha_down * (rtt_ns - f)) : (f + alpha_up * (rtt_ns - f))
    else
        f
    end
    # Speed of light c = 0.299792458 m/ns; round-trip = 2x distance -> 0.149896 m/ns
    extra_m = excess > 0.0 ? (excess * 0.149896229) : 0.0
    return DistanceBoundOut(relay_ok, next_floor, excess > 0.0 ? excess : 0.0, extra_m)
end
