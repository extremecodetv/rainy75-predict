if(NOT CONFIG_RAINY_RGB_ANSI_LEDMAP)
  message(FATAL_ERROR "Rainy75 Predict requires the ANSI LED map")
endif()

# Waking from deep sleep cold-boots the board and reverts an unconfirmed trial.
if(CONFIG_RAINY75_MCUBOOT_MANUAL_CONFIRM AND (CONFIG_RAINY75_SLEEP OR CONFIG_ZMK_SLEEP))
  message(FATAL_ERROR "Manual-confirm images must disable deep sleep")
endif()

set(GEN "${CMAKE_CURRENT_LIST_DIR}/.work/generated")
zephyr_library_named(rainy75_predict)
zephyr_library_include_directories(
    "${APPLICATION_SOURCE_DIR}/include"
    "${RAINY_ROOT}/zmk/src/rainy_rgb"
    "${GEN}" src)
if(CONFIG_RAINY75_RF_24G)
  zephyr_library_include_directories("${RAINY_ROOT}/zmk/src")
endif()
zephyr_library_sources(src/predict.c src/lighting.c src/session.c src/adapter.c
                       src/complete.c src/ruwords.c src/tab.c src/ble.c "${GEN}/words.c"
                       "${GEN}/model.c" "${GEN}/assets.c")
zephyr_library_compile_options(-fstack-usage)
