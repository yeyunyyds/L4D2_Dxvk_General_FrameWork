# Strict resident fixture compilation

5cd7d53 CI 47972092482 passed 24 full GPU output comparisons (348960 equal
bytes) and 12288 direct projections, then failed compiling the linked
fixture under -Werror=narrowing: Candidate::sequence is uint64_t but
SceneCapture::drawUid was uint32_t. No fixture rendering happened.

Keep the producer width in the scene capture record and comparison, rather
than cast away high bits. Generation remains uint32_t. A wrap/discontinuity
of the actual 32-bit D3D command UID still rejects the ordered comparison;
the widening does not invent a rollover extension. Three compile-time
checks cover wide ordering, truncation rejection and wrap rejection.
Use the same strict compiler warning settings for the quick header check
as the linked fixture, and build the linked fixture before the GPU parity
tests. Preserve all prior pixel, fallback and validation requirements.
No added hooks, runtime resources, FSR3 changes, artifacts or release changes.
