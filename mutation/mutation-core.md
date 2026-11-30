# Mutation testing (core suite)

Mutants: 14; killed 14; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M01 | KILLED | disabled processing slots must never run | [ FAIL ] mix.disabled_or_unknown_slots_cost_nothing_t_e19 (1 ms); [ FAIL ] mix.e_disabled_or_idle_processing_does_no_work (80 ms) (4 s) |
| M02 | KILLED | block-size invariance of processing chains (BETA-E-01) | [ FAIL ] mix.block_size_invariance_with_buses_and_chains (106 ms) (4 s) |
| M03 | KILLED | bus routing must survive save/load | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms) (5 s) |
| M04 | KILLED | monolith path traversal rejected | [ FAIL ] presets.z02_hostile_monoliths_are_rejected_with_a_reason (42 ms) (4 s) |
| M05 | KILLED | damaged monolith data is reported | [ FAIL ] presets.monolith_write_validate_open_and_cache (5 ms) (4 s) |
| M06 | KILLED | a pad preset never changes the target's note map | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (8 s) |
| M07 | KILLED | rolling backups are capped | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (38 ms) (4 s) |
| M08 | KILLED | a temp file of a save in progress is never deleted | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (37 ms) (4 s) |
| M09 | KILLED | High-quality-when-rendering applies offline only (13 §4.6) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (18 ms) (4 s) |
| M10 | KILLED | macro values persist in the kit | [ FAIL ] kit.v2_fields_round_trip_completely (2 ms) (7 s) |
| M11 | KILLED | meters only while the editor is open (closed editor = no work) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (18 ms) (3 s) |
| M12 | KILLED | pad presets keep the target's routing unless asked | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (3 ms) (8 s) |
| M13 | KILLED | a pad render excludes bus processing and always reaches the main output | [ FAIL ] render.pad_render_equals_live_playback_of_the_pad_alone (5 ms) (6 s) |
| M14 | KILLED | render never overwrites an existing file | [ FAIL ] render.writes_a_new_wav_and_never_overwrites (10 ms) (4 s) |
