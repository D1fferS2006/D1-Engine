// tests/main.cpp
//
// The entry point, kept apart so test.cpp is only the framework. Every test in
// the binary registered itself before this ran — see the Registration comment
// in test.h.

#include "tests/test.h"

int main(int argc, char** argv) {
    return d1::test::run_all(argc, argv);
}
