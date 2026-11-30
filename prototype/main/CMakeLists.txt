idf_component_register(SRCS "display_test.c"
                       PRIV_REQUIRES hichi_display)
target_compile_definitions(${COMPONENT_LIB}
                           PRIVATE HICHI_REGION_BENCHMARK=$<BOOL:${HICHI_REGION_BENCHMARK}>)
