// ============================================================================
// main.cpp - RTI 3D Volumetric Simulator
// ============================================================================

#include "cli.h"

#include <iostream>

int main(int argc, char** argv) {
    return run_cli(std::vector<std::string>(argv + 1, argv + argc), std::cout, std::cerr);
}
