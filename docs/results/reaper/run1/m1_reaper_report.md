# M1 REAPER run – analysis
Jobs: m1_scan 2026-11-29 19:25:29–2026-11-29 19:25:31, m1_tid 2026-11-29 19:25:32–2026-11-29 19:25:35, m1_recall 2026-11-29 19:25:36–2026-11-29 19:25:40, m1_disc 2026-11-29 19:25:41–2026-11-29 19:26:09, m1_perf 2026-11-29 19:26:09–2026-11-29 19:27:12, m1_fade 2026-11-29 19:27:13–2026-11-29 19:28:39, m1_rand 2026-11-29 19:28:40–2026-11-29 19:28:53, m1_x14 2026-11-29 19:28:53–2026-11-29 19:28:54

## Scan / identity
    ADDFX scan VST3:Sampler Dudu (Dudu) -> 0 numParams=325
    PARAM 0 Master
    PARAM 1 Pad 1 Level
    PARAM 2 Pad 1 Pan
    PARAM 3 Pad 1 Tune
    PARAM 4 Pad 1 Mute
    PARAM 5 Pad 1 Solo
    PARAM 321 Bypass
    PARAM 322 Bypass
    PARAM 323 Wet
    PARAM 324 Delta
    IOSIZE VST3:Sampler Dudu (Dudu) in=0 out=34
    IDENT VST3:Sampler Dudu (Dudu) C:\Users\JPMSC\Documents\SamplerDudu-M0\plugins\m1\Sampler Dudu.vst3\Contents\x86_64-win\Sampler Dudu.vst3<1838914347{ABCDEF019182FAEB4475647553447564
    ADDFX scan VST3:Sampler Dudu Test (DuduTest) -> 0 numParams=325
    PARAM 0 Master
    PARAM 1 Pad 1 Level
    PARAM 2 Pad 1 Pan
    PARAM 3 Pad 1 Tune
    PARAM 4 Pad 1 Mute
    PARAM 5 Pad 1 Solo
    PARAM 321 Bypass
    PARAM 322 Bypass
    PARAM 323 Wet
    PARAM 324 Delta
    IOSIZE VST3:Sampler Dudu Test (DuduTest) in=0 out=34
    IDENT VST3:Sampler Dudu Test (DuduTest) C:\Users\JPMSC\Documents\SamplerDudu-M0\plugins\m1\Sampler Dudu Test.vst3\Contents\x86_64-win\Sampler Dudu Test.vst3<1068942477{ABCDEF019182FAEB4475747453447474
    ADDFX tid VST3:Sampler Dudu Test (DuduTest) -> 0 numParams=325
    ADDFX recall VST3:Sampler Dudu Test (DuduTest) -> 0 numParams=325
    ADDFX disc VST3:Sampler Dudu Test (DuduTest) -> 0 numParams=325
    ADDFX perf_kitP VST3:Sampler Dudu Test (DuduTest) -> 0 numParams=325

## T-ID-1 (automation follows parameter IDs)
    INDEX Pad5Level=21 Pad7Tune=33 Pad3Pan=12
    RPP       <PARMENV 21:1947286842 0 1 0.5 "Pad 5 Level / Sampler Dudu Test"
    RPP       <PARMENV 33:1090158784 0 1 0.5 "Pad 7 Tune / Sampler Dudu Test"
    ENVELOPE Pad 5 Level / Sampler Dudu Test paramIndex=21 paramNameNow=Pad 5 Level points=2
    ENVELOPE Pad 7 Tune / Sampler Dudu Test paramIndex=33 paramNameNow=Pad 7 Tune points=2
    VALUE Pad 3 Pan 0.250

## Recall (render before save vs after reopen with a different autoload kit)
    A peak 0.7023, B peak 0.7023, max |A-B| = 0.000e+00  -> IDENTICAL (24-bit renders)
    2026-11-29T19:25:36.806Z EVENT autoload C:\Users\JPMSC\Documents\SamplerDudu-M0\m1\autoload.dudukit ok=1
    2026-11-29T19:25:38.833Z EVENT setState kit="kitA" layersOk=16 layersBad=0
    2026-11-29T19:25:38.809Z EVENT autoload C:\Users\JPMSC\Documents\SamplerDudu-M0\m1\autoload.dudukit ok=1
    2026-11-29T19:25:41.640Z EVENT autoload C:\Users\JPMSC\Documents\SamplerDudu-M0\m1\autoload.dudukit ok=1

## T-DISC (REAPER)
    ACTION play
    ACTION ordinary_end
    ACTION seek1
    ACTION seek2
    ACTION seek3_into_loop
    ACTION loop_end
    ACTION stop1
    ACTION start2
    ACTION stop2
    ACTION start3
    ACTION bypass_playing
    ACTION unbypass_playing
    ACTION stop3
    ACTION armed_vkb
    ACTION live_note_on
    ACTION live_note_on_gate
    ACTION bypass_stopped
    ACTION unbypass_stopped
    ACTION live_note_after
    ACTION rendered
    ACTION realtime_play editor=false
    ACTION realtime_stop
    ACTION realtime_play editor=true
    ACTION realtime_stop
    ACTION idle_play
    instance m1_test_2ceb8668.log: seeks=0 loopWraps=1 starts=0 stops=3 staleFades=1 lifecycleClears=16 bypassFades=0 trackers=34 chokes=34 shortened=0 hardCuts=0 noteOns=547 calls=5549 misses=0 p99=3.12 block=512
      early: seeks=0 trackers=0 chokes=0 noteOns=0
      early: seeks=0 trackers=0 chokes=0 noteOns=4
      early: seeks=0 trackers=1 chokes=1 noteOns=18
    instance m1_test_4e50cebd.log: seeks=0 loopWraps=0 starts=0 stops=0 staleFades=0 lifecycleClears=8 bypassFades=0 trackers=2496 chokes=0 shortened=0 hardCuts=0 noteOns=2560 calls=1999 misses=0 p99=3.12 block=512
      early: seeks=0 trackers=0 chokes=0 noteOns=0
      early: seeks=0 trackers=0 chokes=0 noteOns=0
      early: seeks=0 trackers=0 chokes=0 noteOns=16

## CPU per 64-sample piece (test identity, offline render) and real-time playback
    m1_perf m1_test_4e50cebd.log: sub=64 subCalls=15992 subMeanUs=54.94 subP99=9.38% subP999=12.50% subMaxUs=263.4 subMisses=0 | rt calls=1999 offline=1888 meanUs=16.16 p99=3.12% maxUs=115.9 misses=0 block=512 | voicesStarted=2560 steals=2496 trackers=2496 shortened=0 overflowed=0 hardCuts=0 maxTrackers=6
    m1_perf m1_test_b34810be.log: sub=64 subCalls=16000 subMeanUs=23.57 subP99=6.25% subP999=9.38% subMaxUs=253.2 subMisses=0 | rt calls=2000 offline=1889 meanUs=15.14 p99=3.12% maxUs=74.4 misses=0 block=512 | voicesStarted=2560 steals=2496 trackers=2496 shortened=0 overflowed=0 hardCuts=0 maxTrackers=6
    m1_perf m1_test_b1f5ea8b.log: sub=0 subCalls=0 subMeanUs=0.00 subP99=0.00% subP999=0.00% subMaxUs=0.0 subMisses=0 | rt calls=652 offline=0 meanUs=429.27 p99=9.38% maxUs=844.0 misses=0 block=512 | voicesStarted=768 steals=704 trackers=704 shortened=0 overflowed=0 hardCuts=0 maxTrackers=6
    m1_perf m1_test_5df3a173.log: sub=0 subCalls=0 subMeanUs=0.00 subP99=0.00% subP999=0.00% subMaxUs=0.0 subMisses=0 | rt calls=664 offline=0 meanUs=423.67 p99=9.38% maxUs=797.2 misses=0 block=512 | voicesStarted=752 steals=688 trackers=688 shortened=0 overflowed=0 hardCuts=0 maxTrackers=6
    m1_perf m1_test_0e76ec07.log: sub=0 subCalls=0 subMeanUs=0.00 subP99=0.00% subP999=0.00% subMaxUs=0.0 subMisses=0 | rt calls=418 offline=0 meanUs=6.86 p99=3.12% maxUs=89.1 misses=0 block=512 | voicesStarted=0 steals=0 trackers=0 shortened=0 overflowed=0 hardCuts=0 maxTrackers=0
    m1_perf m1_test_23238165.log: sub=0 subCalls=0 subMeanUs=0.00 subP99=0.00% subP999=0.00% subMaxUs=0.0 subMisses=0 | rt calls=2004 offline=1893 meanUs=6.18 p99=3.12% maxUs=39.1 misses=0 block=512 | voicesStarted=2560 steals=2496 trackers=2496 shortened=0 overflowed=0 hardCuts=0 maxTrackers=6
    m1_perf m1_test_d2f53ee9.log: sub=64 subCalls=11600 subMeanUs=41.31 subP99=12.50% subP999=15.62% subMaxUs=280.0 subMisses=0 | rt calls=1450 offline=943 meanUs=16.76 p99=3.12% maxUs=58.7 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_d2f53ee9.log: sub=64 subCalls=11600 subMeanUs=41.31 subP99=12.50% subP999=15.62% subMaxUs=280.0 subMisses=0 | rt calls=1450 offline=943 meanUs=16.76 p99=3.12% maxUs=58.7 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_33cb987a.log: sub=64 subCalls=22328 subMeanUs=23.11 subP99=9.38% subP999=12.50% subMaxUs=309.6 subMisses=0 | rt calls=2791 offline=948 meanUs=17.31 p99=3.12% maxUs=105.0 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_13cdb77f.log: sub=64 subCalls=18808 subMeanUs=27.16 subP99=9.38% subP999=15.62% subMaxUs=251.3 subMisses=0 | rt calls=2351 offline=948 meanUs=17.32 p99=3.12% maxUs=188.5 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_c8d04fa1.log: sub=64 subCalls=15320 subMeanUs=33.13 subP99=9.38% subP999=12.50% subMaxUs=477.8 subMisses=0 | rt calls=1915 offline=948 meanUs=17.76 p99=3.12% maxUs=117.8 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_c2487154.log: sub=64 subCalls=11760 subMeanUs=42.26 subP99=12.50% subP999=15.62% subMaxUs=220.7 subMisses=0 | rt calls=1470 offline=947 meanUs=17.57 p99=3.12% maxUs=72.0 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_267605df.log: sub=128 subCalls=11348 subMeanUs=45.91 subP99=9.38% subP999=12.50% subMaxUs=385.3 subMisses=0 | rt calls=2837 offline=954 meanUs=12.10 p99=3.12% maxUs=105.0 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_3b4a65e3.log: sub=128 subCalls=9596 subMeanUs=53.75 subP99=9.38% subP999=12.50% subMaxUs=381.6 subMisses=0 | rt calls=2399 offline=956 meanUs=12.57 p99=3.12% maxUs=257.1 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_620d06a3.log: sub=128 subCalls=7828 subMeanUs=64.86 subP99=9.38% subP999=12.50% subMaxUs=390.2 subMisses=0 | rt calls=1957 offline=954 meanUs=12.71 p99=3.12% maxUs=79.7 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_9483df76.log: sub=128 subCalls=5976 subMeanUs=84.85 subP99=9.38% subP999=15.62% subMaxUs=382.2 subMisses=0 | rt calls=1494 offline=955 meanUs=13.81 p99=3.12% maxUs=76.9 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_9fc6cfdb.log: sub=64 subCalls=11272 subMeanUs=9.83 subP99=3.12% subP999=6.25% subMaxUs=123.5 subMisses=0 | rt calls=1409 offline=880 meanUs=19.33 p99=3.12% maxUs=93.6 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_4aec2760.log: sub=64 subCalls=19832 subMeanUs=48.10 subP99=21.88% subP999=31.25% subMaxUs=287.8 subMisses=0 | rt calls=2479 offline=1883 meanUs=18.04 p99=3.12% maxUs=87.3 misses=0 block=512 | voicesStarted=12800 steals=12736 trackers=12736 shortened=0 overflowed=0 hardCuts=0 maxTrackers=64
    m1_fade m1_test_65b118f2.log: sub=0 subCalls=0 subMeanUs=0.00 subP99=0.00% subP999=0.00% subMaxUs=0.0 subMisses=0 | rt calls=2728 offline=2600 meanUs=5.70 p99=3.12% maxUs=41.8 misses=0 block=512 | voicesStarted=192 steals=0 trackers=0 shortened=0 overflowed=0 hardCuts=0 maxTrackers=0
    AUTOLOAD kitA
    BENCH sub=0
    AUTOLOAD kitA
    BENCH sub=0
    RENDER m1_recall_A srate=48000 seconds=0.362
    AUTOLOAD kitB
    RENDER m1_recall_B srate=48000 seconds=0.577
    AUTOLOAD kitA
    AUTOLOAD kitA
    BENCH sub=0
    RENDER m1_disc_render srate=48000 seconds=0.623
    BENCH sub=64
    AUTOLOAD kitP
    RENDER m1_perf_kitP srate=48000 seconds=1.271
    AUTOLOAD kitPdraft
    RENDER m1_perf_kitPdraft srate=48000 seconds=0.770
    BENCH sub=0
    AUTOLOAD kitP
    ACTION realtime_play editor=false
    ACTION realtime_stop
    ACTION realtime_play editor=true
    ACTION realtime_stop
    AUTOLOAD kitF
    ACTION idle_play
    AUTOLOAD kitP
    RENDER m1_b02_dudu srate=48000 seconds=1.256
    B02 RESULT dudu render_s=1.256 realtime_factor=15.9
    RS5K instances=32
    RENDER m1_b02_rs5k srate=48000 seconds=22.418
    B02 RESULT rs5k render_s=22.418 realtime_factor=0.9
    AUTOLOAD kitF
    BENCH sub=64
    RENDER m1_fade_sub64_x1_48000 srate=48000 seconds=0.827
    BENCH sub=64
    RENDER m1_fade_sub64_x4_48000 srate=48000 seconds=0.882
    BENCH sub=128
    RENDER m1_fade_sub128_x4_48000 srate=48000 seconds=0.914
    BENCH sub=64
    RENDER m1_fade_sub64_x1_44100 srate=44100 seconds=0.466
    BENCH sub=64
    RENDER m1_fade_sub64_x1_96000 srate=96000 seconds=1.503
    BENCH sub=0
    AUTOLOAD kitA
    AUTOLOAD kitR
    BENCH sub=0
    RENDER m1_rand_48000_192840 srate=48000 seconds=0.468
    RENDER m1_rand_48000_192844 srate=48000 seconds=0.477
    RENDER m1_rand_44100_192847 srate=44100 seconds=0.472
    RENDER m1_rand_96000_192850 srate=96000 seconds=0.610
    AUTOLOAD kitA

## T-RAND-1 (REAPER renders)
    m1_rand_44100_192847.wav: random layer choices 3010123101322131231101321211120010131331...  decodable=True  histogram=[19, 33, 20, 24]
    m1_rand_48000_192840.wav: random layer choices 3010123101322131231101321211120010131331...  decodable=True  histogram=[19, 33, 20, 24]
    m1_rand_48000_192844.wav: random layer choices 3010123101322131231101321211120010131331...  decodable=True  histogram=[19, 33, 20, 24]
    m1_rand_96000_192850.wav: random layer choices 3010123101322131231101321211120010131331...  decodable=True  histogram=[19, 33, 20, 24]
    m1_rand_48000_192840.wav vs m1_rand_44100_192847.wav: 96/96 identical
    m1_rand_48000_192844.wav vs m1_rand_44100_192847.wav: 96/96 identical
    m1_rand_96000_192850.wav vs m1_rand_44100_192847.wav: 96/96 identical
