idf_component_register(
    SRCS "main.c" "system/memory.c"
    INCLUDE_DIRS "." "system"
    PRIV_REQUIRES heap spi_flash
)
