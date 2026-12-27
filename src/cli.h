// ============================================================================
// cli.h - Command Line Interface
// ============================================================================
// kept apart from main() so the tests can call it like any other function.
// ============================================================================

#ifndef CLI_H
#define CLI_H

#include <iosfwd>
#include <string>
#include <vector>

// returns the process exit code: 0 for success, 1 if something went wrong,
// 2 if the arguments didn't make sense
int run_cli(const std::vector<std::string>& arguments, std::ostream& out, std::ostream& err);

#endif // CLI_H
