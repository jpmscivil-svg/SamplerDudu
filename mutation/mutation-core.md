# Mutation testing (core suite)

Mutants: 21; killed 21; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M01 | KILLED | disabled processing slots must never run | [ FAIL ] mix.disabled_or_unknown_slots_cost_nothing_t_e19 (1 ms); [ FAIL ] mix.e_disabled_or_idle_processing_does_no_work (79 ms) (4 s) |
| M02 | KILLED | block-size invariance of processing chains (BETA-E-01) | [ FAIL ] mix.block_size_invariance_with_buses_and_chains (110 ms) (4 s) |
| M03 | KILLED | bus routing must survive save/load | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms) (6 s) |
| M04 | KILLED | monolith path traversal rejected | [ FAIL ] presets.z02_hostile_monoliths_are_rejected_with_a_reason (43 ms) (4 s) |
| M05 | KILLED | damaged monolith data is reported | [ FAIL ] presets.monolith_write_validate_open_and_cache (6 ms) (4 s) |
| M06 | KILLED | a pad preset never changes the target's note map | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (8 s) |
| M07 | KILLED | rolling backups are capped | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (40 ms) (4 s) |
| M08 | KILLED | a temp file of a save in progress is never deleted | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (40 ms) (4 s) |
| M09 | KILLED | High-quality-when-rendering applies offline only (13 §4.6) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (19 ms) (4 s) |
| M10 | KILLED | macro values persist in the kit | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms) (8 s) |
| M11 | KILLED | meters only while the editor is open (closed editor = no work) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (19 ms) (4 s) |
| M12 | KILLED | pad presets keep the target's routing unless asked | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (8 s) |
| M13 | KILLED | a pad render excludes bus processing and always reaches the main output | [ FAIL ] render.pad_render_equals_live_playback_of_the_pad_alone (6 ms) (6 s) |
| M14 | KILLED | render never overwrites an existing file | [ FAIL ] render.writes_a_new_wav_and_never_overwrites (10 ms) (4 s) |
| M15 | KILLED | GPT-BETA-01: an EQ band at 0 dB clears its history | [ FAIL ] v021.beta01_eq_band_at_zero_gain_never_resurrects_old_audio (168 ms); [ FAIL ] v021.beta01_macro_through_zero_gain_after_a_hit_stays_silent (24 ms) (4 s) |
| M16 | KILLED | GPT-BETA-11: macro ranges are clamped to the target's range | [ FAIL ] v021.beta11_hostile_macro_targets_are_bounded_finite_and_cheap (287 ms) (4 s) |
| M17 | KILLED | GPT-BETA-12: gain ramps are independent of the callback size | [ FAIL ] v021.beta12_dynamic_parameter_changes_are_block_size_invariant (6 ms) (25 s) |
| M18 | KILLED | GPT-BETA-08: cached files are verified before reuse | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (5 ms) (25 s) |
| M19 | KILLED | GPT-BETA-09: central directory bounded before allocation | [ FAIL ] v021.beta09_oversized_central_directory_and_kit_json_are_rejected_before_allocation (967 ms) (6 s) |
| M20 | KILLED | GPT-BETA-07: a collect reports saved only when it wrote the kit | [ FAIL ] v021api.collect_reports_a_failed_save_and_leaves_the_existing_kit_alone (2 ms) (4 s) |
| M21 | KILLED | CLAUDE-V021-01: the cache stamp must match on reopen (cache reuse) | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (6 ms) (6 s) |
