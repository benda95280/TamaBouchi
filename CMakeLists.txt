cmake_minimum_required(VERSION 3.16.0)

# 1. Bloquer le gestionnaire de paquets distants (RainMaker, Libsodium, etc.)
set(ENV{IDF_COMPONENT_MANAGER} "0")

# 2. LISTE BLANCHE : Ne compiler que le noyau système et Arduino
# (ESP-IDF résout automatiquement les dépendances vitales : nvs, wifi, lwip, freertos, etc.)
set(COMPONENTS
    main
    arduino
    espidf
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(TestGame)

# Flags du linker
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "-Wl,-u,_printf_float")