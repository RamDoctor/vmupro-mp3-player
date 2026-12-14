idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -nostartfiles -nostdlib -fno-builtin -DNDEBUG
    -DESP32 -DUSE_DEFAULT_STDLIB
    -Wno-error -Wno-unused-variable -Wno-format -Wno-unused-function)
