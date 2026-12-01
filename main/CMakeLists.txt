file(GLOB HELIX_SRCS "helix_aac/*.c")

idf_component_register(SRCS "main.c" ${HELIX_SRCS}
                       INCLUDE_DIRS "." "helix_aac")

target_compile_options(${COMPONENT_LIB} PRIVATE
    -nostartfiles -nostdlib -fno-builtin -DNDEBUG -DARDUINO
    -Wno-error -Wno-unused-variable -Wno-format -Wno-unused-function)
