# One binary holds every test. CONFIGURE_DEPENDS re-globs on build, so a new
# test file is picked up without re-running cmake by hand.
file(GLOB_RECURSE D1_TEST_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_executable(d1_tests ${D1_TEST_SOURCES})
target_link_libraries(d1_tests PRIVATE d1)

target_compile_options(d1_tests PRIVATE ${D1_WARNINGS})

# One exception to the shared set. CHECK_NEAR and its relatives take their tolerance as a double
# so that one macro serves both the float types and the large-world double ones,
# which means every float comparison in a test promotes on the way in. That is
# the macro doing its job, not a mistake, and there are a few hundred of them.
if(NOT MSVC)
    target_compile_options(d1_tests PRIVATE -Wno-double-promotion)
endif()

# Lets the runner print "tests/core/slot_map_test.cpp:42" instead of the
# absolute path the compiler puts in __FILE__.
target_compile_definitions(d1_tests PRIVATE "D1_SOURCE_ROOT=\"${CMAKE_SOURCE_DIR}/\"")
