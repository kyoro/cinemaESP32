idf_component_register(SRCS main.cpp shows.cpp koi.cpp INCLUDE_DIRS . REQUIRES cinema)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -ffast-math -fno-math-errno -Wno-misleading-indentation -Wno-parentheses)
