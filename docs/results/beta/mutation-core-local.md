# Mutation testing (core suite)

Mutants: 12; killed 12; survived 0; stale 0.

| ID | Result | Property guarded | Detail |
|---|---|---|---|
| M01 | KILLED | disabled processing slots must never run | [ FAIL ] mix.disabled_or_unknown_slots_cost_nothing_t_e19 (1 ms); [ FAIL ] mix.e_disabled_or_idle_processing_does_no_work (116 ms) (6 s) |
| M02 | KILLED | block-size invariance of processing chains (BETA-E-01) | [ FAIL ] mix.block_size_invariance_with_buses_and_chains (160 ms) (6 s) |
| M03 | KILLED | bus routing must survive save/load | [ FAIL ] kit.v2_fields_round_trip_completely (3 ms) (3 s) |
| M04 | KILLED | monolith path traversal rejected | [ FAIL ] presets.z02_hostile_monoliths_are_rejected_with_a_reason (70 ms) (6 s) |
| M05 | KILLED | damaged monolith data is reported | [ FAIL ] presets.monolith_write_validate_open_and_cache (8 ms) (6 s) |
| M06 | KILLED | a pad preset never changes the target's note map | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (4 ms) (10 s) |
| M07 | KILLED | rolling backups are capped | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (48 ms) (6 s) |
| M08 | KILLED | a temp file of a save in progress is never deleted | [ FAIL ] presets.rolling_backups_keep_ten_and_orphan_temps_are_cleaned (55 ms) (6 s) |
| M09 | KILLED | High-quality-when-rendering applies offline only (13 §4.6) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (25 ms) (6 s) |
| M10 | KILLED | macro values persist in the kit | [ FAIL ] kit.v2_fields_round_trip_completely (3 ms) (6 s) |
| M11 | KILLED | meters only while the editor is open (closed editor = no work) | [ FAIL ] mix.meters_only_while_listening_and_hq_render_switch_engine_level (31 ms) (6 s) |
| M12 | KILLED | pad presets keep the target's routing unless asked | [ FAIL ] presets.applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked (4 ms) (10 s) |
