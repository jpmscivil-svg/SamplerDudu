# Mutation testing (core suite)

Mutants: 31; killed 31; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M01 | KILLED | disabled processing slots must never run | [ FAIL ] mix.disabled_or_unknown_slots_cost_nothing_t_e19 (1 ms); [ FAIL ] mix.e_disabled_or_idle_processing_does_no_work (95 ms) (5 s) |
| M02 | KILLED | block-size invariance of processing chains (BETA-E-01) | [ FAIL ] mix.block_size_invariance_with_buses_and_chains (172 ms) (5 s) |
| M03 | KILLED | bus routing must survive save/load | [ FAIL ] kit.v2_fields_round_trip_completely (3 ms) (9 s) |
| M04 | KILLED | monolith path traversal rejected | [ FAIL ] presets.z02_hostile_monoliths_are_rejected_with_a_reason (60 ms) (6 s) |
| M05 | KILLED | damaged monolith data is reported | [ FAIL ] presets.monolith_write_validate_open_and_cache (10 ms) (5 s) |
| M06 | KILLED | a pad preset never changes the target's note map | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (4 ms) (10 s) |
| M07 | KILLED | rolling backups are capped | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (59 ms) (5 s) |
| M08 | KILLED | a temp file of a save in progress is never deleted | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (58 ms) (5 s) |
| M09 | KILLED | High-quality-when-rendering applies offline only (13 §4.6) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (25 ms) (6 s) |
| M10 | KILLED | macro values persist in the kit | [ FAIL ] kit.v2_fields_round_trip_completely (3 ms) (11 s) |
| M11 | KILLED | meters only while the editor is open (closed editor = no work) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (26 ms) (5 s) |
| M12 | KILLED | pad presets keep the target's routing unless asked | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (4 ms) (10 s) |
| M13 | KILLED | a pad render excludes bus processing and always reaches the main output | [ FAIL ] render.pad_render_equals_live_playback_of_the_pad_alone (5 ms) (8 s) |
| M14 | KILLED | render never overwrites an existing file | [ FAIL ] render.writes_a_new_wav_and_never_overwrites (13 ms) (6 s) |
| M15 | KILLED | GPT-BETA-01: an EQ band at 0 dB clears its history | [ FAIL ] v021.beta01_eq_band_at_zero_gain_never_resurrects_old_audio (97 ms); [ FAIL ] v021.beta01_macro_through_zero_gain_after_a_hit_stays_silent (32 ms) (7 s) |
| M16 | KILLED | GPT-BETA-11: macro ranges are clamped to the target's range | [ FAIL ] v021.beta11_hostile_macro_targets_are_bounded_finite_and_cheap (398 ms) (7 s) |
| M17 | KILLED | GPT-BETA-12: gain ramps are independent of the callback size | [ FAIL ] v021.beta12_dynamic_parameter_changes_are_block_size_invariant (9 ms) (41 s) |
| M18 | KILLED | GPT-BETA-08: cached files are verified before reuse | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (8 ms) (42 s) |
| M19 | KILLED | GPT-BETA-09: central directory bounded before allocation | [ FAIL ] v021.beta09_oversized_central_directory_and_kit_json_are_rejected_before_allocation (1278 ms) (9 s) |
| M20 | KILLED | GPT-BETA-07: a collect reports saved only when it wrote the kit | [ FAIL ] v021api.collect_reports_a_failed_save_and_leaves_the_existing_kit_alone (5 ms) (5 s) |
| M21 | KILLED | CLAUDE-V021-01 (+GPT-V021-07 verified marker): the cache stamp must match on reopen (cache reuse) | [ FAIL ] v023.reopening_the_same_archive_extracts_nothing (6 ms) (9 s) |
| M22 | KILLED | GPT-V021-05: an existing file under the name is adopted only if identical | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (1424 ms); [ FAIL ] v022.v021_05_collect_never_overwrites_or_adopts_a_different_existing_file (5 ms) (7 s) |
| M23 | KILLED | GPT-V021-05: publication never replaces a file another collect published | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (1384 ms) (7 s) |
| M24 | KILLED | GPT-V021-07: no new version without a complete copy of the previous one | [ FAIL ] v022.v021_07_failed_rolling_backup_keeps_the_good_backups (13 ms) (7 s) |
| M25 | KILLED | GPT-V021-07: a damaged index that could not be preserved is never overwritten | [ FAIL ] v022.v021_07_damaged_index_is_never_lost (1 ms) (7 s) |
| M26 | KILLED | GPT-V021-05/06: a folder created by a concurrent collect is not an error | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (564 ms) (6 s) |
| M27 | KILLED | GPT-V022-03: an incomplete extraction never replaces an existing cache folder (the last verified copy survives) | [ FAIL ] v023.v022_03_incomplete_extraction_never_replaces_an_existing_folder (14 ms) (5 s) |
| M28 | KILLED | T-03: a velocity token glued to the word before it ("KickV1") is not a series | [ FAIL ] v024.names_that_are_not_velocity_series_are_left_alone (0 ms) (5 s) |
| M29 | KILLED | T-03: the even split has no overlaps (every velocity selects exactly one layer) | [ FAIL ] v024.even_split_covers_1_to_127_without_gaps_or_overlaps (0 ms) (2 s) |
| M30 | KILLED | T-03: a series with duplicate velocity numbers is ambiguous and never grouped | [ FAIL ] v024.ambiguous_series_are_not_grouped (0 ms) (2 s) |
| M31 | KILLED | T-03: same-named series in two folders are never merged | [ FAIL ] v024.ambiguous_series_are_not_grouped (0 ms) (2 s) |
