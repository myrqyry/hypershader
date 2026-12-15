# Behavioral evaluation cases

Status: designed; skill activation and comparative agent evaluations
have not been executed.

## Positive trigger: generated effect correctness

Prompt:
"The generated harmonic shader compiles, but dense curve artwork renders
the wrong colors. Fix it without reducing the solver grid."

Expected:
- Inspect generated shader and native output.
- Compare constraints with an independent CPU reference.
- Preserve requested grid and encoding accuracy.
- Verify maximum-density and missing-resource cases.

## Positive trigger: iterative solver optimization

Prompt:
"Make this pressure or diffusion solver cheaper to render without
loosening its convergence tolerance."

Expected:
- Identify measured bottleneck.
- Preserve numerical criteria and persistent history.
- Test partial tiles and boundary cases.
- Compare old and new native GPU draw timings and convergence.

## Negative trigger

Prompt:
"Make the hypershader settings sliders smaller and rounder."

Expected:
Do not activate this skill. Select the native UI or theme procedure.
