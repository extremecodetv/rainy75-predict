if(NOT CONFIG_RAINY_RGB_ANSI_LEDMAP OR NOT CONFIG_RAINY75_MCUBOOT_MANUAL_CONFIRM)
  message(FATAL_ERROR "Rainy75 Predict requires ANSI LEDs and a manual-confirm test build")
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
