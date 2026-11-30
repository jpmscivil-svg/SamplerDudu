# Sampler Dudu run 4 (v0.2.3) – isolated REAPER

63 of 63 checks passed.

| Area | Check | Result | Detail |
|---|---|---|---|
| tones | stems rendered (16 outputs + instrument) | PASS | 17 files |
| tones | output track 'Dudu 10 tone 1650 Hz' | PASS | tones present: [1650] |
| tones | output track 'Dudu 11 tone 1800 Hz' | PASS | tones present: [1800] |
| tones | output track 'Dudu 12 tone 1950 Hz' | PASS | tones present: [1950] |
| tones | output track 'Dudu 13 tone 2100 Hz' | PASS | tones present: [2100] |
| tones | output track 'Dudu 14 tone 2250 Hz' | PASS | tones present: [2250] |
| tones | output track 'Dudu 15 tone 2400 Hz' | PASS | tones present: [2400] |
| tones | output track 'Dudu 16 tone 2550 Hz' | PASS | tones present: [2550] |
| tones | output track 'Dudu 17 tone 2700 Hz' | PASS | tones present: [2700] |
| tones | output track 'Dudu 2 tone 450 Hz' | PASS | tones present: [450] |
| tones | output track 'Dudu 3 tone 600 Hz' | PASS | tones present: [600] |
| tones | output track 'Dudu 4 tone 750 Hz' | PASS | tones present: [750] |
| tones | output track 'Dudu 5 tone 900 Hz' | PASS | tones present: [900] |
| tones | output track 'Dudu 6 tone 1050 Hz' | PASS | tones present: [1050] |
| tones | output track 'Dudu 7 tone 1200 Hz' | PASS | tones present: [1200] |
| tones | output track 'Dudu 8 tone 1350 Hz' | PASS | tones present: [1350] |
| tones | output track 'Dudu 9 tone 1500 Hz' | PASS | tones present: [1500] |
| tones | instrument track (main pair) | PASS | tones present: [300] |
| stop | r4_stop_kitBeta_Dudu 2 kick | PASS | before -36.9 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitBeta_Dudu 3 hat_c | PASS | before -59.3 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitBeta_Dudu 4 Toms | PASS | before -23.7 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitBeta_Stop kitBeta | PASS | before -22.9 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 10 tone 1650 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 11 tone 1800 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 12 tone 1950 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 13 tone 2100 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 14 tone 2250 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 15 tone 2400 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 16 tone 2550 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 17 tone 2700 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 2 tone 450 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 3 tone 600 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 4 tone 750 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 5 tone 900 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 6 tone 1050 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 7 tone 1200 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 8 tone 1350 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Dudu 9 tone 1500 Hz | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| stop | r4_stop_kitTone_Stop kitTone | PASS | before -26.0 dBFS, after stop -240.0 dBFS |
| recall | render not silent | PASS | peak -5.8 dBFS |
| recall | r4_recall_before_again identical to the first render | PASS | max difference -240.0 dB, lengths 240000/240000 |
| recall | r4_recall_after identical to the first render | PASS | max difference -240.0 dB, lengths 240000/240000 |
| recall | r4_recall_after_cache_cleared identical to the first render | PASS | max difference -240.0 dB, lengths 240000/240000 |
| script | none: apply + idempotent rerun verified | PASS |  case=none apply_verified=true rerun_actions=0 rerun_verified=true |
| script | none: verification verified, nothing changed | PASS |  case=none verify_only_verified=true unchanged=true record={"time":"2026-11-30T20:54:51Z","instance":"86cf3bc0191046ebbab8b16de3136fb7","verified":true,"ok":3,"mismatches":0,"userModified":0,"pinRemap |
| script | send muted: apply + idempotent rerun verified | PASS |  case=send muted apply_verified=true rerun_actions=0 rerun_verified=true |
| script | send muted: verification NOT verified, nothing changed | PASS |  case=send muted verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:54:54Z","instance":"82c2d7cd0c0644a7ad818cf5c8e44409","verified":false,"ok":2,"mismatches":0,"userModified":1," |
| script | MIDI sent: apply + idempotent rerun verified | PASS |  case=MIDI sent apply_verified=true rerun_actions=0 rerun_verified=true |
| script | MIDI sent: verification NOT verified, nothing changed | PASS |  case=MIDI sent verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:54:58Z","instance":"2ac7752a31b0447baaf128b1f29dd353","verified":false,"ok":2,"mismatches":0,"userModified":1,"p |
| script | send mode pre-fx: apply + idempotent rerun verified | PASS |  case=send mode pre-fx apply_verified=true rerun_actions=0 rerun_verified=true |
| script | send mode pre-fx: verification NOT verified, nothing changed | PASS |  case=send mode pre-fx verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:01Z","instance":"0c98103044fa4f07948126314abbe164","verified":false,"ok":2,"mismatches":0,"userModifie |
| script | instrument channels reduced: apply + idempotent rerun verified | PASS |  case=instrument channels reduced apply_verified=true rerun_actions=0 rerun_verified=true |
| script | instrument channels reduced: verification NOT verified, nothing changed | PASS |  case=instrument channels reduced verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:05Z","instance":"b7d6714938f04496936458dc131526d5","verified":false,"ok":3,"mismatches":0," |
| script | parent send all channels: apply + idempotent rerun verified | PASS |  case=parent send all channels apply_verified=true rerun_actions=0 rerun_verified=true |
| script | parent send all channels: verification NOT verified, nothing changed | PASS |  case=parent send all channels verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:09Z","instance":"7f8948982854426bae9520c408d16551","verified":false,"ok":3,"mismatches":0,"use |
| script | output track duplicated (REAPER action): apply + idempotent rerun verified | PASS |  case=output track duplicated (REAPER action) apply_verified=true rerun_actions=0 rerun_verified=true |
| script | output track duplicated (REAPER action): verification NOT verified, nothing changed | PASS |  case=output track duplicated (REAPER action) verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:12Z","instance":"ccdbb5f4458e4f1694e9462c6005b0eb","verified":false,"ok":3,"mis |
| script | send removed: apply + idempotent rerun verified | PASS |  case=send removed apply_verified=true rerun_actions=0 rerun_verified=true |
| script | send removed: verification NOT verified, nothing changed | PASS |  case=send removed verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:16Z","instance":"c54ea273679b488fb349fc1e4a018d4c","verified":false,"ok":2,"mismatches":1,"userModified":0 |
| script | pin remap (right pin of out 2 off): apply + idempotent rerun verified | PASS |  case=pin remap (right pin of out 2 off) apply_verified=true rerun_actions=0 rerun_verified=true |
| script | pin remap (right pin of out 2 off): verification NOT verified, nothing changed | PASS |  case=pin remap (right pin of out 2 off) verify_only_verified=false unchanged=true record={"time":"2026-11-30T20:55:20Z","instance":"f52b6db312e5415892560824bbc3cca1","verified":false,"ok":3,"mismatch |
| script | folder-parent instrument: verified | PASS |  folder_parent verified=true names=Folder parent kit /  / Dudu 2 kick / Dudu 3 hat_c / Dudu 4 Toms |
| tones | routing script built 16 outputs, verified | PASS |  applied verified=true created=16 failed=0 record={"time":"2026-11-30T21:00:51Z","instance":"9878b65e2540497caaa8a008b8c |
