# Mutation testing (core suite)

Mutants: 44; killed 44; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M01 | KILLED | disabled processing slots must never run | [ FAIL ] mix.disabled_or_unknown_slots_cost_nothing_t_e19 (1 ms); [ FAIL ] mix.e_disabled_or_idle_processing_does_no_work (84 ms) (4 s) |
| M02 | KILLED | block-size invariance of processing chains (BETA-E-01) | [ FAIL ] mix.block_size_invariance_with_buses_and_chains (135 ms) (4 s) |
| M03 | KILLED | bus routing must survive save/load | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms); [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms) (7 s) |
| M04 | KILLED | monolith path traversal rejected | [ FAIL ] presets.z02_hostile_monoliths_are_rejected_with_a_reason (46 ms) (4 s) |
| M05 | KILLED | damaged monolith data is reported | [ FAIL ] presets.monolith_write_validate_open_and_cache (9 ms) (4 s) |
| M06 | KILLED | a pad preset never changes the target's note map | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (9 s) |
| M07 | KILLED | rolling backups are capped | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (110 ms) (5 s) |
| M08 | KILLED | a temp file of a save in progress is never deleted | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (104 ms) (4 s) |
| M09 | KILLED | High-quality-when-rendering applies offline only (13 §4.6) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (22 ms) (4 s) |
| M10 | KILLED | macro values persist in the kit | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms); [ FAIL ] compat_releases.portable_kit_opens_with_every_value (42 ms) (9 s) |
| M11 | KILLED | meters only while the editor is open (closed editor = no work) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (22 ms) (4 s) |
| M12 | KILLED | pad presets keep the target's routing unless asked | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (9 s) |
| M13 | KILLED | a pad render excludes bus processing and always reaches the main output | [ FAIL ] render.pad_render_equals_live_playback_of_the_pad_alone (4 ms) (7 s) |
| M14 | KILLED | render never overwrites an existing file | [ FAIL ] render.writes_a_new_wav_and_never_overwrites (11 ms) (5 s) |
| M15 | KILLED | GPT-BETA-01: an EQ band at 0 dB clears its history | [ FAIL ] v021.beta01_eq_band_at_zero_gain_never_resurrects_old_audio (80 ms); [ FAIL ] v021.beta01_macro_through_zero_gain_after_a_hit_stays_silent (28 ms) (7 s) |
| M16 | KILLED | GPT-BETA-11: macro ranges are clamped to the target's range | [ FAIL ] v021.beta11_hostile_macro_targets_are_bounded_finite_and_cheap (302 ms) (8 s) |
| M17 | KILLED | GPT-BETA-12: gain ramps are independent of the callback size | [ FAIL ] v021.beta12_dynamic_parameter_changes_are_block_size_invariant (7 ms) (34 s) |
| M18 | KILLED | GPT-BETA-08: cached files are verified before reuse | [ FAIL ] v021.beta08_damaged_cache_files_are_detected_and_extracted_again (6 ms) (34 s) |
| M19 | KILLED | GPT-BETA-09: central directory bounded before allocation | [ FAIL ] v021.beta09_oversized_central_directory_and_kit_json_are_rejected_before_allocation (1149 ms) (8 s) |
| M20 | KILLED | GPT-BETA-07: a collect reports saved only when it wrote the kit | [ FAIL ] v021api.collect_reports_a_failed_save_and_leaves_the_existing_kit_alone (3 ms) (4 s) |
| M21 | KILLED | CLAUDE-V021-01 (+GPT-V021-07 verified marker): the cache stamp must match on reopen (cache reuse) | [ FAIL ] v023.reopening_the_same_archive_extracts_nothing (5 ms) (8 s) |
| M22 | KILLED | GPT-V021-05: an existing file under the name is adopted only if identical | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (1320 ms); [ FAIL ] v022.v021_05_collect_never_overwrites_or_adopts_a_different_existing_file (4 ms) (6 s) |
| M23 | KILLED | GPT-V021-05: publication never replaces a file another collect published | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (1529 ms) (6 s) |
| M24 | KILLED | GPT-V021-07: no new version without a complete copy of the previous one | [ FAIL ] v022.v021_07_failed_rolling_backup_keeps_the_good_backups (11 ms) (6 s) |
| M25 | KILLED | GPT-V021-07: a damaged index that could not be preserved is never overwritten | [ FAIL ] v022.v021_07_damaged_index_is_never_lost (1 ms) (6 s) |
| M26 | KILLED | GPT-V021-05/06: a folder created by a concurrent collect is not an error | [ FAIL ] v022.v021_05_concurrent_collect_never_swaps_a_sample (552 ms) (6 s) |
| M27 | KILLED | GPT-V022-03: an incomplete extraction never replaces an existing cache folder (the last verified copy survives) | [ FAIL ] v023.v022_03_incomplete_extraction_never_replaces_an_existing_folder (12 ms) (5 s) |
| M28 | KILLED | T-03: a velocity token glued to the word before it ("KickV1") is not a series | [ FAIL ] v024.names_that_are_not_velocity_series_are_left_alone (0 ms) (5 s) |
| M29 | KILLED | T-03: the even split has no overlaps (every velocity selects exactly one layer) | [ FAIL ] v024.even_split_covers_1_to_127_without_gaps_or_overlaps (0 ms) (2 s) |
| M30 | KILLED | T-03: a series with duplicate velocity numbers is ambiguous and never grouped | [ FAIL ] v024.ambiguous_series_are_not_grouped (0 ms) (2 s) |
| M31 | KILLED | T-03: same-named series in two folders are never merged | [ FAIL ] v024.ambiguous_series_are_not_grouped (0 ms) (2 s) |
| M32 | KILLED | C2 (v0.1.2+ files): a reference saved before its identity was known stays "identity pending" | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (54 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M33 | KILLED | C2 (all releases): the layer selection mode names written since v0.1.1 keep their meaning | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (58 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M34 | KILLED | C2 (all releases): the pad envelope release written since v0.1.1 is read | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (57 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M35 | KILLED | C2 (v0.2.0+ files): velocity crossfades are read into the layer, not kept as unknown fields | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M36 | KILLED | C2 (v0.2.0+ files): layer probability weights are read | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M37 | KILLED | C2 (v0.2.0+ files): macro values are read | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M38 | KILLED | C2 (v0.2.0+ files): unknown fields of a bus are preserved | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (58 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M39 | KILLED | C2 (v0.2.2+ files): the portable-kit provenance of a sample is read | [ FAIL ] compat_releases.kit_file_loads_with_every_value (5 ms); [ FAIL ] compat_releases.kit_file_writes_back_losslessly (55 ms); [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms) (3 s) |
| M40 | KILLED | C2 (all releases): the plugin part of a saved host state is returned | [ FAIL ] compat_releases.host_state_decodes_with_every_value (5 ms); [ FAIL ] compat_releases.host_state_writes_back_losslessly (7 ms) (3 s) |
| M41 | KILLED | C2 (v0.2.0+ pad presets): the routing saved with a pad preset includes its choke group | [ FAIL ] compat_releases.pad_preset_loads_and_writes_back (7 ms) (5 s) |
| M42 | KILLED | C2 (v0.2.0+ MIDI maps): the map name is read | [ FAIL ] compat_releases.midi_map_loads_and_writes_back (2 ms) (5 s) |
| M43 | KILLED | C2 (v0.2.0+ processing presets): a saved voice filter is applied | [ FAIL ] compat_releases.fx_preset_loads_and_writes_back (2 ms) (5 s) |
| M44 | KILLED | C2 (v0.2.0+ portable kits): an opened portable kit records where each sample came from | [ FAIL ] compat_releases.portable_kit_opens_with_every_value (411 ms) (5 s) |
