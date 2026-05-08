add_library(audio_driver STATIC
    ${CMAKE_CURRENT_LIST_DIR}/audio.c
)

target_include_directories(audio_driver PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(audio_driver pico_stdlib hardware_dma hardware_pio hardware_irq)

# Generate PIO header into audio_driver's binary dir
pico_generate_pio_header(audio_driver
    ${CMAKE_CURRENT_LIST_DIR}/audio_i2s.pio
)
