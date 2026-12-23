# Hum or bass: measuring programs (not part of the build or the tests)

They print how much bass is lost and how much hum is left, in dB, for many made-up songs, basses and hums.

- `live.cpp`: the live Hum Null plugin's engine. 4 songs x 8 basses and 5 hums. About 80 s.
- `render.cpp`: Render's De-Hum. `render 12` = 12 s songs (about 7 min), `render 12 b` = basses only, `render 12 h` = hums only.
  h = left alone and said so, - = nothing found.
- `jumps.cpp`: what the guard sees in the songs of test_render_keeps_music (hum, bass, where the phase jumps). About 40 s.

Build from this folder, with LIB = the built libcw_engines.a:

    g++ -std=c++23 -O2 -I../../../engine_kit -I../../../plugins/humnull/source -I. live.cpp ../../../plugins/humnull/source/HumCore.cpp $LIB -lpthread -o live
    g++ -std=c++23 -O2 -I../../../engine_kit -I. render.cpp $LIB -lpthread -o render
    g++ -std=c++23 -O2 -I../../../engine_kit -I. jumps.cpp $LIB -lpthread -o jumps
