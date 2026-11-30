# Mutation testing (core suite)

Mutants: 7; killed 7; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M15 | KILLED | GPT-BETA-01: an EQ band at 0 dB clears its history | [ FAIL ] v021.beta01_eq_band_at_zero_gain_never_resurrects_old_audio (230 ms); [ FAIL ] v021.beta01_macro_through_zero_gain_after_a_hit_stays_silent (31 ms) (4 s) |
| M16 | KILLED | GPT-BETA-11: macro ranges are clamped to the target's range | [ FAIL ] v021.beta11_hostile_macro_targets_are_bounded_finite_and_cheap (542 ms) (7 s) |
| M17 | KILLED | GPT-BETA-12: gain ramps are independent of the callback size | [ FAIL ] v021.beta12_dynamic_parameter_changes_are_block_size_invariant (16 ms) (55 s) |
| M18 | KILLED | GPT-BETA-08: cached files are verified before reuse | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (9 ms) (55 s) |
| M19 | KILLED | GPT-BETA-09: central directory bounded before allocation | [ FAIL ] v021.beta09_oversized_central_directory_and_kit_json_are_rejected_before_allocation (1779 ms) (10 s) |
| M20 | KILLED | GPT-BETA-07: a collect reports saved only when it wrote the kit | [ FAIL ] v021api.collect_reports_a_failed_save_and_leaves_the_existing_kit_alone (6 ms) (7 s) |
| M21 | KILLED | CLAUDE-V021-01: the cache stamp must match on reopen (cache reuse) | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (12 ms); [ FAIL ] v021.beta08_concurrent_opens_share_one_verified_cache (450 ms) (10 s) |
