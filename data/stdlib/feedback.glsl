// Feedback coefficients calibrated to the existing 60 Hz preset values.
// hs_delta_time is the host's speed-scaled tick delta, not a wall clock.
// Limit a single step after a stall; zero elapsed time retains the state.
float hs_feedback_steps(float dt) {
    return clamp(dt, 0.0, 0.25) * 60.0;
}
float hs_feedback_retention(float retention, float dt) {
    float steps = hs_feedback_steps(dt);
    if (steps <= 0.0) return 1.0;
    if (retention <= 0.0) return 0.0;
    return pow(saturate(retention), steps);
}
// Exact geometric sum for constant additive input at the reference rate.
float hs_feedback_injection(float retention, float dt) {
    float r = saturate(retention);
    if (r >= 0.9999) return hs_feedback_steps(dt);
    return (1.0 - hs_feedback_retention(r, dt)) / (1.0 - r);
}
// Captured source pixels are associated; the native Draw output is straight.
// No SDR clamp here: preserve extended-range source color on the dry path.
float3 hs_feedback_straight(float4 c) {
    return c.a > 0.00001 ? c.rgb / c.a : float3(0.0,0.0,0.0);
}
