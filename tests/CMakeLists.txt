add_executable(test_smoke test_smoke.c)
add_test(NAME smoke COMMAND test_smoke)

add_executable(test_history test_history.c)
target_link_libraries(test_history PRIVATE thc_core)
add_test(NAME history COMMAND test_history WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_settings test_settings.c)
target_link_libraries(test_settings PRIVATE thc_core)
add_test(NAME settings COMMAND test_settings WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_history_compat test_history_compat.c)
target_link_libraries(test_history_compat PRIVATE thc_core)
add_test(NAME history_compat COMMAND test_history_compat WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_queue test_queue.c)
target_link_libraries(test_queue PRIVATE thc_core)
add_test(NAME queue COMMAND test_queue WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_search test_search.c)
target_link_libraries(test_search PRIVATE thc_core)
add_test(NAME search COMMAND test_search)

add_executable(test_mediakeys test_mediakeys.c)
target_link_libraries(test_mediakeys PRIVATE thc_core)
add_test(NAME mediakeys COMMAND test_mediakeys)

add_executable(test_backup test_backup.c)
target_link_libraries(test_backup PRIVATE thc_core)
add_test(NAME backup COMMAND test_backup WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_screenshots test_screenshots.c)
target_link_libraries(test_screenshots PRIVATE thc_core)
add_test(NAME screenshots COMMAND test_screenshots WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_nsfw test_nsfw.c)
target_link_libraries(test_nsfw PRIVATE thc_core)
add_test(NAME nsfw COMMAND test_nsfw WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_youtube test_youtube.c)
target_link_libraries(test_youtube PRIVATE thc_core)
add_test(NAME youtube COMMAND test_youtube)

add_executable(test_tablayout test_tablayout.c)
target_link_libraries(test_tablayout PRIVATE thc_core)
add_test(NAME tablayout COMMAND test_tablayout)

add_executable(test_pin test_pin.c)
target_link_libraries(test_pin PRIVATE thc_core)
add_test(NAME pin COMMAND test_pin)

add_executable(test_ontop test_ontop.c)
target_link_libraries(test_ontop PRIVATE thc_core)
add_test(NAME ontop COMMAND test_ontop)

add_executable(test_mpvconf test_mpvconf.c)
target_link_libraries(test_mpvconf PRIVATE thc_core)
add_test(NAME mpvconf COMMAND test_mpvconf)

add_executable(test_parser test_parser.c)
target_link_libraries(test_parser PRIVATE thc_core)
add_test(NAME parser COMMAND test_parser)

if(THC_HAVE_PEEP)
  add_executable(test_audio_decode test_audio_decode.c ../src/peep_codecs.c)
  target_include_directories(test_audio_decode PRIVATE ../third_party/lib-Peep ../third_party/dr_libs
                             ../third_party/stb)
  target_compile_definitions(test_audio_decode PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  set_source_files_properties(../src/peep_codecs.c PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W0,-w>")
  target_link_libraries(test_audio_decode PRIVATE peep)
  if(UNIX)
    target_link_libraries(test_audio_decode PRIVATE m)
  endif()
  add_test(NAME audio_decode COMMAND test_audio_decode)
endif()

add_executable(test_tags test_tags.c)
target_link_libraries(test_tags PRIVATE thc_core)
add_test(NAME tags COMMAND test_tags WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

if(THC_BUILD_APP)
  add_executable(test_scan_nsfw test_scan_nsfw.c ../src/scantree.c)
  target_link_libraries(test_scan_nsfw PRIVATE thc_core SDL3::SDL3)
  add_test(NAME scan_nsfw COMMAND test_scan_nsfw WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

  add_executable(test_ytsearch test_ytsearch.c ../src/ytsearch.c ../src/mpv_dyn.c)
  target_include_directories(test_ytsearch PRIVATE ../include)
  target_compile_definitions(test_ytsearch PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  target_link_libraries(test_ytsearch PRIVATE thc_core SDL3::SDL3)
  add_test(NAME ytsearch COMMAND test_ytsearch WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(ytsearch PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  add_executable(test_youtube_play test_youtube_play.c ../src/video.c ../src/mpv_dyn.c ../src/youtube.c)
  target_include_directories(test_youtube_play PRIVATE ../include)
  target_compile_definitions(test_youtube_play PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  target_link_libraries(test_youtube_play PRIVATE SDL3::SDL3)
  add_test(NAME youtube_play COMMAND test_youtube_play WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(youtube_play PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  add_executable(test_mpv_resume test_mpv_resume.c ../src/video.c ../src/mpv_dyn.c ../src/youtube.c)
  target_include_directories(test_mpv_resume PRIVATE ../include)
  target_compile_definitions(test_mpv_resume PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  target_link_libraries(test_mpv_resume PRIVATE SDL3::SDL3)
  add_test(NAME mpv_resume COMMAND test_mpv_resume WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

  add_executable(test_mpv_config test_mpv_config.c ../src/video.c ../src/mpv_dyn.c ../src/mpvconf.c ../src/youtube.c)
  target_include_directories(test_mpv_config PRIVATE ../include)
  target_compile_definitions(test_mpv_config PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  target_link_libraries(test_mpv_config PRIVATE SDL3::SDL3)
  add_test(NAME mpv_config COMMAND test_mpv_config WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

if(THC_BUILD_APP)
  add_executable(test_imgload test_imgload.c ../src/third_party.c)
  target_include_directories(test_imgload PRIVATE ../include ../third_party/stb)
  target_compile_definitions(test_imgload PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  set_source_files_properties(../src/third_party.c PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W0,-w>")
  if(UNIX)
    target_link_libraries(test_imgload PRIVATE m)
  endif()
  add_test(NAME imgload COMMAND test_imgload WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

add_executable(test_thumbs_core test_thumbs.c)
target_link_libraries(test_thumbs_core PRIVATE thc_core)
if(THC_BUILD_APP)
  # the generator and the stb decoder come from the app's sources
  target_sources(test_thumbs_core PRIVATE ../src/thumbgen.c ../src/mpv_dyn.c ../src/third_party.c)
  target_include_directories(test_thumbs_core PRIVATE ../src ../third_party/stb)
  target_compile_definitions(test_thumbs_core PRIVATE THC_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
  set_source_files_properties(../src/third_party.c PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W0,-w>")
  target_link_libraries(test_thumbs_core PRIVATE SDL3::SDL3)
  add_test(NAME thumbs COMMAND test_thumbs_core WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

# thc-inspect: reports, exit codes, the imports check on a bad program, the media fingerprint.
if(UNIX AND THC_BUILD_INSPECT)
  add_executable(inspect_netuser inspect_netuser.c)
  add_executable(inspect_clean inspect_clean.c)
  add_executable(test_inspect test_inspect.c)
  target_link_libraries(test_inspect PRIVATE thc_core)
  target_compile_definitions(test_inspect PRIVATE INSPECT_BIN="$<TARGET_FILE:thc-inspect>"
                             INSPECT_NETUSER="$<TARGET_FILE:inspect_netuser>" INSPECT_CLEAN="$<TARGET_FILE:inspect_clean>")
  add_dependencies(test_inspect thc-inspect inspect_netuser inspect_clean)
  add_test(NAME inspect COMMAND test_inspect WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

# THC's core (history, queue, search) works with no network at all (skipped where unshare is not allowed).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  foreach(t history_compat queue search youtube)
    add_test(NAME no_network_${t}
             COMMAND sh -c "unshare -n true 2>/dev/null || exit 77; exec unshare -n $<TARGET_FILE:test_${t}>"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(no_network_${t} PROPERTIES SKIP_RETURN_CODE 77)
  endforeach()
endif()

# End-to-end NSFW hide/show and panic keys against the real app, in a headless X server (skipped without xvfb-run).
if(THC_BUILD_APP AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_program(THC_XVFB xvfb-run)
  find_program(THC_PYTHON python3)
  if(THC_XVFB AND THC_PYTHON)
    add_test(NAME ui_nsfw COMMAND ${THC_PYTHON} -I ${CMAKE_CURRENT_SOURCE_DIR}/ui_nsfw_test.py $<TARGET_FILE:thc>)
    set_tests_properties(ui_nsfw PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME ui_mpv_lazy COMMAND ${THC_PYTHON} -I ${CMAKE_CURRENT_SOURCE_DIR}/ui_mpv_lazy_test.py $<TARGET_FILE:thc>)
    set_tests_properties(ui_mpv_lazy PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    add_test(NAME ui_youtube COMMAND ${THC_PYTHON} -I ${CMAKE_CURRENT_SOURCE_DIR}/ui_youtube_test.py $<TARGET_FILE:thc>)
    set_tests_properties(ui_youtube PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  endif()
endif()
